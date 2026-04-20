#ifndef PCI_H
#define PCI_H

#include "../include/types.h"

/* ── PCI configuration space access (via I/O ports 0xCF8 / 0xCFC) ── */
uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
uint16_t pci_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
uint8_t  pci_read8 (uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
void     pci_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val);

/* Find a device by vendor:device ID.  Returns true and fills *bus_out / *slot_out. */
bool pci_find_device(uint16_t vendor_id, uint16_t device_id,
                     uint8_t *bus_out, uint8_t *slot_out);

/* Read BAR0 I/O base (strips the low flag bits) */
uint16_t pci_bar0_io(uint8_t bus, uint8_t slot);

/* Read IRQ line byte from config space */
uint8_t pci_irq_line(uint8_t bus, uint8_t slot);

/* Enable Bus-Master DMA + I/O space in Command register */
void pci_enable_busmaster(uint8_t bus, uint8_t slot);

#endif /* PCI_H */
