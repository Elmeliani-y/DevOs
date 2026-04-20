#ifndef RTL8139_H
#define RTL8139_H

#include "../include/types.h"

/*
 * RTL8139 NIC driver
 * Hardware: Realtek 8139  PCI vendor=0x10EC  device=0x8139
 * QEMU: use  -net nic,model=rtl8139 -net user
 */

/* Callback invoked from IRQ context when a complete frame arrives */
typedef void (*rtl_rx_cb_t)(const uint8_t *frame, uint16_t len);

/* Init the card. Returns true on success. */
bool rtl8139_init(rtl_rx_cb_t rx_cb);

/* Send an Ethernet frame (called from any context AFTER init). */
void rtl8139_send(const uint8_t *data, uint16_t len);

/* Copy our 6-byte MAC into mac[6]. */
void rtl8139_get_mac(uint8_t mac[6]);

/* True once rtl8139_init() succeeded. */
bool rtl8139_ready(void);

#endif /* RTL8139_H */
