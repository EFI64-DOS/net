// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-or-later
#pragma once
#include "net.h"
#include <errno.h>
#include <efi64dos/hal.h>
#include <string.h>

#define ETH_ALEN 6
#define ETH_FRAME_LEN 1514
#define DBGC(...) ((void)0)
#define DBGC2(...) ((void)0)
#define DBGC_HDA(...) ((void)0)
#define assert(x) do { if (!(x)) __builtin_trap(); } while (0)

struct io_buffer {
    struct io_buffer *next;
    size_t len, capacity;
    uint8_t data[];
};
struct io_buffer *alloc_rx_iob(size_t size, struct dma_device *dev);
#define alloc_iob(n) alloc_rx_iob(n, NULL)
#define free_rx_iob free
#define iob_len(b) ((b)->len)
#define iob_dma(b) ((uintptr_t)(b)->data)

struct net_device;
struct net_device_operations {
    int (*open)(struct net_device *);
    void (*close)(struct net_device *);
    int (*transmit)(struct net_device *, struct io_buffer *);
    void (*poll)(struct net_device *);
    void (*irq)(struct net_device *, int);
};
struct queue {
    struct io_buffer *head, *tail;
    unsigned count;
};
struct net_device {
    struct net_device_operations *ops;
    struct dma_device *dma;
    void *priv;
    uint8_t hw_addr[6], ll_addr[6];
    int opened;
    NetInfo info;
    struct queue rx, tx;
};
struct net_device *alloc_etherdev(size_t);
#define netdev_init(d,o) ((d)->ops = (o))
#define netdev_put free
#define netdev_link_up(d) ((d)->info.link = 1)
#define netdev_link_down(d) ((d)->info.link = 0)
int is_valid_ether_addr(const uint8_t *);
int register_netdev(struct net_device *);
void unregister_netdev(struct net_device *);
void netdev_rx(struct net_device *, struct io_buffer *);
void netdev_rx_err(struct net_device *, struct io_buffer *, int);
void netdev_tx_complete_next(struct net_device *);
void netdev_tx_err(struct net_device *, struct io_buffer *, int);

extern struct pci_driver intel_driver, realtek_driver, forcedeth_driver;
