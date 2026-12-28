// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>

/* PCI configuration mechanism 1. Serialize callers in the kernel. */
static inline void PciSelect(uint16_t bdf, uint8_t reg) {
    uint32_t addr = 0x80000000u | ((uint32_t)bdf << 8) | (reg & 0xfc);
    __asm__ volatile("outl %0, %1" :: "a"(addr), "Nd"((uint16_t)0xcf8));
}

static inline uint32_t PciReadConfig(uint16_t bdf, uint8_t reg) {
    uint32_t value;
    PciSelect(bdf, reg);
    __asm__ volatile("inl %1, %0" : "=a"(value) : "Nd"((uint16_t)0xcfc));
    return value;
}

/* Write only command, leaving write-one-to-clear status bits untouched. */
static inline void PciSetCommand(uint16_t bdf, uint16_t command) {
    PciSelect(bdf, 4);
    __asm__ volatile("outw %0, %1" :: "a"(command), "Nd"((uint16_t)0xcfc) : "memory");
}
