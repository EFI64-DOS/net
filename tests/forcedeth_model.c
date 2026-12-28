// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-or-later
// Standalone EDOS test. Replace PCI, MMIO and delays before including driver
// code.
#include "forcedeth.h"
#include <stdio.h>
static u32 regs[1024], phy[32];
static void test_write(u32 val, void *ptr) {
    unsigned reg = (uintptr_t)ptr - (uintptr_t)regs;
    if (reg >= sizeof(regs) || reg % 4)
        abort();
    if (reg == NvRegMIIControl) {
        if (val & NVREG_MIICTL_WRITE)
            phy[val & 31] = regs[NvRegMIIData / 4] & ~BMCR_RESET;
        else
            regs[NvRegMIIData / 4] = phy[val & 31];
        val = 0;
    }
    if (reg == NvRegMIIStatus || reg == NvRegIrqStatus)
        val = 0;
    regs[reg / 4] = val;
}
#define pci_ioremap(...) ((void *)regs)
#define PciSetCommand(...) ((void)0)
#define mdelay(...) ((void)0)
#define udelay(...) ((void)0)
#define readl(p) (*(u32 *)(p))
#define writel(v, p) test_write(v, p)
#include "hal.c"
#include "forcedeth.c"
struct pci_driver intel_driver, realtek_driver;
#define CHECK(x)                                                               \
    if (!(x)) {                                                                \
        printf("failure %d\n", __LINE__);                                      \
        return 1;                                                              \
    }
int main(void) {
    unsigned char frame[60] = {1, 2, 3}, buf[1518];
    regs[NvRegMacAddrA / 4] = 0x00123456;
    regs[NvRegMacAddrB / 4] = 0x5254;
    regs[NvRegUnknownSetupReg5 / 4] = NVREG_UNKSETUP5_BIT31;
    phy[MII_PHYSID1] = 0x1234;
    phy[MII_PHYSID2] = 0x5678;
    phy[MII_BMSR] = BMSR_LSTATUS | BMSR_ANEGCOMPLETE;
    phy[MII_LPA] = ADVERTISE_100FULL;
    for (int n = 0; n < 2; n++) {
        struct pci_device *pci = &adapters[0];
        // Model an nForce2 with reversed station address registers.
        for (unsigned i = 0; i < forcedeth_driver.id_count; i++)
            if (forcedeth_driver.ids[i].device == 0x0066)
                pci->id = &forcedeth_driver.ids[i];
        CHECK(pci->id)
        // No hardware dereferences the simulated DMA addresses in this process.
        pci->driver = &forcedeth_driver;
        pci->dma.mask = UINT64_MAX;
        CHECK(!forcedeth_probe(pci))
        struct net_device *dev = pci->device;
        CHECK(!dev->ops->open(dev))
        dev->opened = count = 1;
        struct forcedeth_private *p = dev->priv;
        CHECK(dev->info.link && dev->info.mac[0] == 0x52 &&
              dev->info.mac[5] == 0x56)
        for (int j = 0; j < 3; j++) {
            for (int i = 0; i < TX_RING_SIZE; i++) {
                CHECK(!NetSend(0, frame, 60))
            }
            CHECK(NetSend(0, frame, 60) < 0)
            for (int i = 0; i < TX_RING_SIZE; i++) {
                CHECK(p->tx_ring[i].flaglen ==
                      (NV_TX_VALID | NV_TX_LASTPACKET | 59))
                p->tx_ring[i].flaglen = 0;
            }
            NetPoll();
            CHECK(!p->tx_fill_ctr)
        }
        memcpy(p->rx_iobuf[0]->data, frame, 60);
        p->rx_ring[0].flaglen = NV_RX_DESCRIPTORVALID | 60;
        p->rx_ring[1].flaglen = NV_RX_DESCRIPTORVALID | 1700;
        NetPoll();
        CHECK(NetReceive(0, buf, sizeof buf) == 60 && !memcmp(buf, frame, 60))
        CHECK(dev->info.errors == 1 && dev->info.tx == 3 * TX_RING_SIZE)
        NetShutdown();
    }
    puts("forcedeth model passed");
    return 0;
}
