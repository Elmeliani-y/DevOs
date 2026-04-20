/*
 * RTL8139 NIC driver for DevOS
 *
 * Reference: OSDev wiki RTL8139, Realtek RTL8139D datasheet
 * QEMU flags: -netdev user,id=n0 -device rtl8139,netdev=n0
 *             (or legacy: -net nic,model=rtl8139 -net user)
 *
 * Memory layout (static, identity-mapped):
 *   RX ring  : RTL_RX_BUF_PHYS  (8KB + 16 wrap)
 *   TX bufs  : RTL_TX_BUF_PHYS  (4 × 2KB)
 */

#include "rtl8139.h"
#include "pci.h"
#include "../kernel/port.h"
#include "../kernel/isr.h"
#include "../libc/string.h"
#include "../libc/stdio.h"

/* ── RTL8139 register offsets ── */
#define RTL_MAC0        0x00   /* MAC bytes 0-5 (6 bytes) */
#define RTL_MAR0        0x08   /* Multicast filter */
#define RTL_TSD0        0x10   /* TX Status Descriptor 0-3 (+4 each) */
#define RTL_TSAD0       0x20   /* TX Start Address 0-3  (+4 each) */
#define RTL_RBSTART     0x30   /* RX Buffer Start Addr */
#define RTL_ERBCR       0x34   /* Early RX Byte Count */
#define RTL_ERSR        0x36
#define RTL_CR          0x37   /* Command Register */
#define RTL_CAPR        0x38   /* Current Address of Packet Read */
#define RTL_CBR         0x3A   /* Current Buffer Address */
#define RTL_IMR         0x3C   /* Interrupt Mask Register */
#define RTL_ISR         0x3E   /* Interrupt Status Register */
#define RTL_TCR         0x40   /* TX Configuration */
#define RTL_RCR         0x44   /* RX Configuration */
#define RTL_TCTR        0x48   /* Timer Count */
#define RTL_MPC         0x4C
#define RTL_9346CR      0x50   /* 93C46 Command */
#define RTL_CONFIG0     0x51
#define RTL_CONFIG1     0x52
#define RTL_MSR         0x58
#define RTL_CSCR        0x74

/* CR bits */
#define CR_RST  0x10
#define CR_RE   0x08
#define CR_TE   0x04
#define CR_BUFE 0x01

/* ISR/IMR bits */
#define ISR_ROK  0x0001   /* RX OK */
#define ISR_RER  0x0002   /* RX Error */
#define ISR_TOK  0x0004   /* TX OK */
#define ISR_TER  0x0008   /* TX Error */
#define ISR_SERR 0x8000

/* RCR bits */
#define RCR_AAP  (1<<0)  /* Accept All Packets */
#define RCR_APM  (1<<1)  /* Accept Physical Match */
#define RCR_AM   (1<<2)  /* Accept Multicast */
#define RCR_AB   (1<<3)  /* Accept Broadcast */
#define RCR_WRAP (1<<7)  /* Wrap at end of buffer */
#define RCR_MXDMA_UNLIM (7<<8)
#define RCR_RBLEN_8K  (0<<11)
#define RCR_RXFTH_NONE (7<<13)

/* TSD bits */
#define TSD_OWN  (1<<13)  /* card owns the descriptor */

/* ── Static DMA buffers ──
 * Place after the kernel & framebuffer.
 * kernel ends ~1MB, fb backbuf at 0x180000 (~1.5MB),
 * fb size max 4MB → put NIC bufs at 6MB.
 */
#define RTL_RX_BUF_PHYS  0x00600000u   /* 8KB+16 receive ring */
#define RTL_RX_BUF_SIZE  (8192 + 16)
#define RTL_TX_BUF_PHYS  0x00602000u   /* 4 × 2KB TX buffers */
#define RTL_TX_BUF_SIZE  2048

static uint8_t  *rx_buf;                        /* mapped to RTL_RX_BUF_PHYS */
static uint8_t  *tx_buf[4];                     /* mapped to RTL_TX_BUF_PHYS */
static uint16_t  rx_offset = 0;
static int       tx_cur    = 0;

static uint16_t  io_base   = 0;
static uint8_t   my_mac[6] = {0};
static bool      _ready    = false;
static rtl_rx_cb_t rx_callback = NULL;

/* ── Port helpers ── */
static ALWAYS_INLINE uint8_t  nic_rb(uint16_t r) { return inb((uint16_t)(io_base+r)); }
static ALWAYS_INLINE uint16_t nic_rw(uint16_t r) { return inw((uint16_t)(io_base+r)); }
static ALWAYS_INLINE uint32_t nic_rl(uint16_t r) { return inl((uint16_t)(io_base+r)); }
static ALWAYS_INLINE void nic_wb(uint16_t r,uint8_t  v){ outb((uint16_t)(io_base+r),v); }
static ALWAYS_INLINE void nic_ww(uint16_t r,uint16_t v){ outw((uint16_t)(io_base+r),v); }
static ALWAYS_INLINE void nic_wl(uint16_t r,uint32_t v){ outl((uint16_t)(io_base+r),v); }

/* ── IRQ handler ── */
static void rtl_irq(registers_t *regs)
{
    (void)regs;
    uint16_t isr = nic_rw(RTL_ISR);
    nic_ww(RTL_ISR, isr);   /* acknowledge all */

    if (isr & ISR_ROK) {
        /* Process received packets from ring buffer */
        while (!(nic_rb(RTL_CR) & CR_BUFE)) {
            /* Packet header: 2-byte status, 2-byte length (little-endian) */
            uint8_t  *pkt  = rx_buf + rx_offset;
            uint16_t  stat = (uint16_t)(pkt[0] | (pkt[1] << 8));
            uint16_t  plen = (uint16_t)(pkt[2] | (pkt[3] << 8));

            (void)stat;

            if (plen >= 4 && plen <= 1536 && rx_callback) {
                /* pkt+4 = Ethernet frame, plen-4 = frame without CRC */
                rx_callback(pkt + 4, (uint16_t)(plen - 4));
            }

            /* Advance CAPR – align to 4 bytes, wrap included in ring */
            rx_offset = (uint16_t)((rx_offset + 4 + plen + 3) & ~3);
            rx_offset %= RTL_RX_BUF_SIZE;
            nic_ww(RTL_CAPR, (uint16_t)(rx_offset - 16));
        }
    }
}

/* ── Public API ── */
bool rtl8139_init(rtl_rx_cb_t rx_cb)
{
    uint8_t bus, slot;
    if (!pci_find_device(0x10EC, 0x8139, &bus, &slot)) {
        kprintf("RTL8139: not found on PCI bus\n");
        return false;
    }

    pci_enable_busmaster(bus, slot);
    io_base = pci_bar0_io(bus, slot);
    kprintf("RTL8139: found at PCI %u:%u, IO base=0x%x\n", bus, slot, io_base);

    /* Map static DMA buffers */
    rx_buf   = (uint8_t *)RTL_RX_BUF_PHYS;
    tx_buf[0]= (uint8_t *)(RTL_TX_BUF_PHYS + 0*RTL_TX_BUF_SIZE);
    tx_buf[1]= (uint8_t *)(RTL_TX_BUF_PHYS + 1*RTL_TX_BUF_SIZE);
    tx_buf[2]= (uint8_t *)(RTL_TX_BUF_PHYS + 2*RTL_TX_BUF_SIZE);
    tx_buf[3]= (uint8_t *)(RTL_TX_BUF_PHYS + 3*RTL_TX_BUF_SIZE);

    rx_callback = rx_cb;

    /* Power on */
    nic_wb(RTL_CONFIG1, 0x00);

    /* Software reset */
    nic_wb(RTL_CR, CR_RST);
    uint32_t t = 0;
    while ((nic_rb(RTL_CR) & CR_RST) && t++ < 1000000) {}

    /* Read MAC */
    for (int i = 0; i < 6; i++) my_mac[i] = nic_rb((uint16_t)(RTL_MAC0 + i));
    kprintf("RTL8139: MAC %02x:%02x:%02x:%02x:%02x:%02x\n",
            my_mac[0],my_mac[1],my_mac[2],my_mac[3],my_mac[4],my_mac[5]);

    /* Set RX buffer */
    nic_wl(RTL_RBSTART, RTL_RX_BUF_PHYS);

    /* IMR: enable ROK + TOK */
    nic_ww(RTL_IMR, ISR_ROK | ISR_TOK | ISR_RER | ISR_TER);

    /* RCR: accept broadcast, physical, all, no wrap */
    nic_wl(RTL_RCR, RCR_AB | RCR_APM | RCR_AM | RCR_WRAP |
                    RCR_MXDMA_UNLIM | RCR_RBLEN_8K | RCR_RXFTH_NONE);

    /* TCR: max DMA burst */
    nic_wl(RTL_TCR, 0x03000700u);

    /* Enable RX + TX */
    nic_wb(RTL_CR, CR_RE | CR_TE);

    /* Install IRQ handler */
    uint8_t irq = pci_irq_line(bus, slot);
    if (irq == 0xFF) irq = 11;   /* QEMU default */
    irq_install_handler(irq, rtl_irq);
    kprintf("RTL8139: IRQ %u, ready\n", irq);

    _ready = true;
    return true;
}

void rtl8139_send(const uint8_t *data, uint16_t len)
{
    if (!_ready || len > 1500) return;

    int desc = tx_cur & 3;
    memcpy(tx_buf[desc], data, len);

    /* Pad to 60 bytes minimum */
    if (len < 60) {
        memset(tx_buf[desc] + len, 0, (size_t)(60 - len));
        len = 60;
    }

    /* Write TX start address */
    nic_wl((uint16_t)(RTL_TSAD0 + desc*4), (uint32_t)(RTL_TX_BUF_PHYS + (uint32_t)desc * RTL_TX_BUF_SIZE));

    /* Write TX status – clear OWN bit to start transmission */
    nic_wl((uint16_t)(RTL_TSD0 + desc*4), (uint32_t)len);

    tx_cur++;
}

void rtl8139_get_mac(uint8_t mac[6])
{
    memcpy(mac, my_mac, 6);
}

bool rtl8139_ready(void) { return _ready; }
