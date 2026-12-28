// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-or-later
#include "net_hal.h"

#define NET_MAX_DEVICES 8
#define RX_QUEUE_LIMIT 32

static struct pci_device adapters[NET_MAX_DEVICES];
static unsigned count;

struct io_buffer *alloc_rx_iob(size_t size, struct dma_device *dev) {
    if (size > SIZE_MAX - sizeof(struct io_buffer)) return NULL;
    struct io_buffer *buf = malloc(sizeof(*buf) + size);
    if (!buf) return NULL;
    if (dev && !dma_range(dev, iob_dma(buf), size)) {
        free(buf);
        return NULL;
    }
    buf->next = NULL;
    buf->len = 0;
    buf->capacity = size;
    return buf;
}

static void push(struct queue *q, struct io_buffer *buf) {
    if (q->tail) q->tail->next = buf;
    else q->head = buf;
    q->tail = buf;
    q->count++;
}

static struct io_buffer *pop(struct queue *q) {
    struct io_buffer *buf = q->head;
    if (buf) {
        q->head = buf->next;
        if (!q->head) q->tail = NULL;
        q->count--;
    }
    return buf;
}

struct net_device *alloc_etherdev(size_t size) {
    struct net_device *dev = calloc(1, sizeof(*dev) + size);
    if (dev) dev->priv = dev + 1;
    return dev;
}

int is_valid_ether_addr(const uint8_t *mac) {
    static const uint8_t zero[6];
    return !(mac[0] & 1) && memcmp(mac, zero, 6);
}

int register_netdev(struct net_device *dev) {
    if (!is_valid_ether_addr(dev->hw_addr)) return -EINVAL;
    memcpy(dev->ll_addr, dev->hw_addr, 6);
    memcpy(dev->info.mac, dev->hw_addr, 6);
    return 0;
}

void unregister_netdev(struct net_device *dev) {
    if (dev->opened) dev->ops->close(dev);
    while (dev->tx.head) free(pop(&dev->tx));
    while (dev->rx.head) free(pop(&dev->rx));
}

void netdev_rx_err(struct net_device *dev, struct io_buffer *buf, int error) {
    (void)error;
    dev->info.errors++;
    free(buf);
}

void netdev_rx(struct net_device *dev, struct io_buffer *buf) {
    if (buf->len < 14 || buf->len > NET_FRAME_MAX || dev->rx.count >= RX_QUEUE_LIMIT) {
        netdev_rx_err(dev, buf, -ENOBUFS);
        return;
    }
    push(&dev->rx, buf);
    dev->info.rx++;
    dev->info.received+=buf->len;
}

void netdev_tx_complete_next(struct net_device *dev) {
    if (dev->tx.head) {
        dev->info.sent+=dev->tx.head->len;
        free(pop(&dev->tx));
        dev->info.tx++;
    }
}

void netdev_tx_err(struct net_device *dev, struct io_buffer *buf, int error) {
    (void)error;
    (void)buf;
    dev->info.errors++;
}

static uintptr_t memory_bar(unsigned bdf) {
    for (unsigned reg = 0x10; reg <= 0x24; reg += 4) {
        uint32_t bar = PciReadConfig(bdf, reg);
        if (!bar || (bar & 1)) continue;
        if ((bar & 6) == 4) {
            if (reg == 0x24 || PciReadConfig(bdf, reg + 4)) return 0;
        } else if (bar & 6) return 0;
        return bar & ~15u;
    }
    return 0;
}

static void attach(unsigned bdf, const struct pci_driver *driver, struct pci_device_id *id) {
    struct pci_device *pci = &adapters[count];
    *pci = (struct pci_device){
        .busdevfn = bdf, .id = id, .driver = driver, .dma.mask = UINT32_MAX,
        .command = PciReadConfig(bdf, 4), .membase = memory_bar(bdf)
    };
    if (!pci->membase) return;
    /* Enable memory decoding and bus mastering, disable INTx. */
    PciSetCommand(bdf, pci->command | 0x406);
    if (!driver->probe(pci)) {
        struct net_device *dev = pci->device;
        dev->ops->irq(dev, 0);
        if (!dev->ops->open(dev)) {
            dev->opened = 1;
            dev->info.name = id->name;
            dev->info.bdf = bdf;
            count++;
            return;
        }
        driver->remove(pci);
    }
    PciSetCommand(bdf, pci->command);
}

unsigned NetInit(void) {
    if (count) return count;
    const struct pci_driver *drivers[] = { &intel_driver, &realtek_driver, &forcedeth_driver };
    for (unsigned bdf = 0; bdf < 65536 && count < NET_MAX_DEVICES; bdf++) {
        uint32_t id = PciReadConfig(bdf, 0);
        if ((uint16_t)id == 0xffff) {
            if (!PCI_FUNC(bdf)) bdf += 7;
            continue;
        }
        if ((PciReadConfig(bdf, 8) >> 16) != 0x0200) continue;
        for (unsigned d = 0; d < sizeof(drivers)/sizeof(*drivers); d++) {
            const struct pci_driver *driver = drivers[d];
            for (unsigned n = 0; n < driver->id_count; n++) {
                struct pci_device_id *entry = &driver->ids[n];
                if (entry->vendor == (uint16_t)id && entry->device == (id >> 16)) {
                    attach(bdf, driver, entry);
                    goto next_device;
                }
            }
        }
    next_device: ;
    }
    return count;
}

void NetShutdown(void) {
    while (count) {
        struct pci_device *pci = &adapters[--count];
        pci->driver->remove(pci);
        PciSetCommand(pci->busdevfn, pci->command);
    }
}

void NetPoll(void) {
    for (unsigned i = 0; i < count; i++) {
        struct net_device *dev = adapters[i].device;
        dev->ops->poll(dev);
    }
}

const NetInfo *NetGetInfo(unsigned index) {
    if (index >= count) return NULL;
    struct net_device *dev = adapters[index].device;
    return &dev->info;
}

int NetSend(unsigned index, const void *frame, size_t len) {
    if (index >= count) return -ENODEV;
    if (!frame || len < 14 || len > NET_FRAME_MAX) return -EINVAL;
    struct net_device *dev = adapters[index].device;
    size_t padded = len < 60 ? 60 : len;
    struct io_buffer *buf = alloc_rx_iob(padded, dev->dma);
    if (!buf) return -ENOMEM;
    memcpy(buf->data, frame, len);
    memset(buf->data + len, 0, padded - len);
    buf->len = padded;
    int rc = dev->ops->transmit(dev, buf);
    if (rc) free(buf);
    else push(&dev->tx, buf); /* Hold until descriptor completion. */
    return rc;
}

int NetReceive(unsigned index, void *frame, size_t capacity) {
    if (index >= count) return -ENODEV;
    if (!frame) return -EINVAL;
    struct net_device *dev = adapters[index].device;
    struct queue *rx = &dev->rx;
    if (!rx->head) return 0;
    if (rx->head->len > capacity) return -EMSGSIZE;
    struct io_buffer *buf = pop(rx);
    int len = buf->len;
    memcpy(frame, buf->data, len);
    free(buf);
    return len;
}
