// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
/* Kernel drivers only. DMA assumes physically contiguous, identity-mapped
 * allocations and no IOMMU translation. Serialize PCI configuration cycles. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include "pci.h"

/* x86-64, little endian and coherent DMA. */
typedef uint64_t physaddr_t;
#define cpu_to_le16(x) ((uint16_t)(x))
#define cpu_to_le32(x) ((uint32_t)(x))
#define cpu_to_le64(x) ((uint64_t)(x))
#define le16_to_cpu cpu_to_le16
#define le32_to_cpu cpu_to_le32
static inline void rmb(void) { __asm__ volatile("lfence" ::: "memory"); }
static inline void wmb(void) { __asm__ volatile("sfence" ::: "memory"); }
static inline void mdelay(unsigned ms) { usleep(ms * 1000); }
static inline void udelay(unsigned us) { usleep(us); }

#define EFI64DOS_MMIO(suffix, type) \
    static inline type read##suffix(const volatile void *p) { return *(const volatile type *)p; } \
    static inline void write##suffix(type v, volatile void *p) { *(volatile type *)p = v; }
EFI64DOS_MMIO(b, uint8_t)
EFI64DOS_MMIO(w, uint16_t)
EFI64DOS_MMIO(l, uint32_t)
#undef EFI64DOS_MMIO

struct dma_device { uint64_t mask; };
struct dma_mapping { void *raw; };
static inline void dma_set_mask_64bit(struct dma_device *dev) { dev->mask = UINT64_MAX; }
static inline int dma_range(struct dma_device *dev, uintptr_t start, size_t len) {
    return start <= dev->mask && len && len - 1 <= dev->mask - start;
}

static inline void *dma_alloc(struct dma_device *dev, struct dma_mapping *map, size_t len, size_t align) {
    if (!len || !align || (align & (align - 1)) || len > SIZE_MAX - align)
        return NULL;
    void *raw = malloc(len + align - 1);
    if (!raw) return NULL;
    uintptr_t base = ((uintptr_t)raw + align - 1) & ~(align - 1);
    if (!dma_range(dev, base, len)) {
        free(raw);
        return NULL;
    }
    map->raw = raw;
    return (void *)base;
}
static inline void dma_free(struct dma_mapping *m, void *p, size_t len) {
    (void)p;
    (void)len;
    free(m->raw);
    m->raw = NULL;
}
static inline physaddr_t dma(struct dma_mapping *m, void *ptr) {
    (void)m;
    return (uintptr_t)ptr;
}

struct pci_device_id {
    uint16_t vendor, device;
    const char *name;
    unsigned driver_data;
};
struct pci_device {
    unsigned busdevfn;
    uint16_t command;
    uintptr_t membase;
    struct dma_device dma;
    struct pci_device_id *id;
    void *device;
    const struct pci_driver *driver;
};
struct pci_driver {
    struct pci_device_id *ids;
    unsigned id_count;
    int (*probe)(struct pci_device *);
    void (*remove)(struct pci_device *);
};
#define PCI_FUNC(bdf) ((bdf) & 7)
#define PCI_ROM(v,d,n,desc,f) { v, d, n, f }
#define pci_get_drvdata(p) ((p)->device)
#define pci_set_drvdata(p,d) ((p)->device = (d))
static inline void *pci_ioremap(struct pci_device *pci, uintptr_t base, size_t len) {
    /* The boot identity map guarantees only the low 4 GiB. */
    if (!base || base != pci->membase || !len || base > UINT32_MAX || len - 1 > UINT32_MAX - base) return NULL;
    return (void *)base;
}
