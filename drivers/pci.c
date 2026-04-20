#include "pci.h"
#include "../kernel/port.h"

#define PCI_ADDR 0xCF8
#define PCI_DATA 0xCFC

static uint32_t pci_addr(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off)
{
    return (1u << 31)
         | ((uint32_t)bus  << 16)
         | ((uint32_t)slot << 11)
         | ((uint32_t)func <<  8)
         | (off & 0xFC);
}

uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off)
{
    outl(PCI_ADDR, pci_addr(bus, slot, func, off));
    return inl(PCI_DATA);
}

uint16_t pci_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off)
{
    outl(PCI_ADDR, pci_addr(bus, slot, func, off));
    return (uint16_t)(inl(PCI_DATA) >> ((off & 2) * 8));
}

uint8_t pci_read8(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off)
{
    outl(PCI_ADDR, pci_addr(bus, slot, func, off));
    return (uint8_t)(inl(PCI_DATA) >> ((off & 3) * 8));
}

void pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off, uint32_t val)
{
    outl(PCI_ADDR, pci_addr(bus, slot, func, off));
    outl(PCI_DATA, val);
}

bool pci_find_device(uint16_t vendor_id, uint16_t device_id,
                     uint8_t *bus_out, uint8_t *slot_out)
{
    for (uint16_t bus = 0; bus < 256; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            uint32_t id = pci_read32((uint8_t)bus, slot, 0, 0);
            if (id == 0xFFFFFFFF) continue;
            uint16_t vid = (uint16_t)(id & 0xFFFF);
            uint16_t did = (uint16_t)(id >> 16);
            if (vid == vendor_id && did == device_id) {
                *bus_out  = (uint8_t)bus;
                *slot_out = slot;
                return true;
            }
        }
    }
    return false;
}

uint16_t pci_bar0_io(uint8_t bus, uint8_t slot)
{
    uint32_t bar0 = pci_read32(bus, slot, 0, 0x10);
    /* BAR0 bit0=1 → I/O space; strip flag bits */
    return (uint16_t)(bar0 & 0xFFFC);
}

uint8_t pci_irq_line(uint8_t bus, uint8_t slot)
{
    return pci_read8(bus, slot, 0, 0x3C);
}

void pci_enable_busmaster(uint8_t bus, uint8_t slot)
{
    uint16_t cmd = pci_read16(bus, slot, 0, 0x04);
    cmd |= (1 << 2) | (1 << 0); /* Bus Master + I/O Space */
    uint32_t val = pci_read32(bus, slot, 0, 0x04);
    val = (val & 0xFFFF0000) | cmd;
    pci_write32(bus, slot, 0, 0x04, val);
}
