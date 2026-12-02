// NetMicro, MIT licence (original work, from the ENC28J60 datasheet DS39662 and the bench image
// devices/tahoe-ii/enet-net). SPI1 via tahoe_spi1.c at 3 MHz mode 0. Chip select PD7, interrupt PD8.
#include "FreeRTOS.h"
#include "task.h"
#include "tahoe_spi1.h"
#include "tahoe_enc28j60.h"

#define R32(a) (*(volatile uint32_t *)(a))
#define PORTD 0x0021C300u
#define DR(p)  R32((p) + 0x1C)
#define PSR(p) R32((p) + 0x24)
#define CS_LOW()  (DR(PORTD) &= ~(1u << 7))
#define CS_HIGH() (DR(PORTD) |= (1u << 7))

volatile Enc28j60_Stats g_enc28j60;

enum { EIE = 0x1B, EIR = 0x1C, ESTAT = 0x1D, ECON2 = 0x1E, ECON1 = 0x1F };
// Register encoding: MAC_REG flag (reads carry a dummy byte) | bank << 8 | address
#define MAC_REG 0x1000u
#define ERDPTL   0x000
#define EWRPTL   0x002
#define ETXSTL   0x004
#define ETXNDL   0x006
#define ERXSTL   0x008
#define ERXNDL   0x00A
#define ERXRDPTL 0x00C
#define ERXFCON  0x118
#define EPKTCNT  0x119
#define MACON1   (0x200 | 0x00 | MAC_REG)
#define MACON3   (0x200 | 0x02 | MAC_REG)
#define MACON4   (0x200 | 0x03 | MAC_REG)
#define MABBIPG  (0x200 | 0x04 | MAC_REG)
#define MAIPGL   (0x200 | 0x06 | MAC_REG)
#define MAIPGH   (0x200 | 0x07 | MAC_REG)
#define MAMXFLL  (0x200 | 0x0A | MAC_REG)
#define MICMD    (0x200 | 0x12 | MAC_REG)
#define MIREGADR (0x200 | 0x14 | MAC_REG)
#define MIWRL    (0x200 | 0x16 | MAC_REG)
#define MIWRH    (0x200 | 0x17 | MAC_REG)
#define MIRDL    (0x200 | 0x18 | MAC_REG)
#define MIRDH    (0x200 | 0x19 | MAC_REG)
#define MAADR5   (0x300 | 0x00 | MAC_REG)
#define MAADR6   (0x300 | 0x01 | MAC_REG)
#define MAADR3   (0x300 | 0x02 | MAC_REG)
#define MAADR4   (0x300 | 0x03 | MAC_REG)
#define MAADR1   (0x300 | 0x04 | MAC_REG)
#define MAADR2   (0x300 | 0x05 | MAC_REG)
#define MISTAT   (0x300 | 0x0A | MAC_REG)
#define EREVID   (0x300 | 0x12)

// 8 KB buffer: receive 0x0000-0x19FF, transmit from 0x1A00 (as proven on the bench).
#define RXST 0x0000
#define RXND 0x19FF
#define TXST 0x1A00

static int s_bank = -1;
static uint16_t s_next;

static uint8_t rd_common(uint8_t a)
{
    CS_LOW();
    Tahoe_Spi1_Xfer(a & 0x1F);
    uint8_t v = Tahoe_Spi1_Xfer(0);
    CS_HIGH();
    return v;
}
static void wr_common(uint8_t a, uint8_t v)
{
    CS_LOW();
    Tahoe_Spi1_Xfer(0x40 | (a & 0x1F));
    Tahoe_Spi1_Xfer(v);
    CS_HIGH();
}
static void bfs(uint8_t a, uint8_t m)
{
    CS_LOW();
    Tahoe_Spi1_Xfer(0x80 | (a & 0x1F));
    Tahoe_Spi1_Xfer(m);
    CS_HIGH();
}
static void bfc(uint8_t a, uint8_t m)
{
    CS_LOW();
    Tahoe_Spi1_Xfer(0xA0 | (a & 0x1F));
    Tahoe_Spi1_Xfer(m);
    CS_HIGH();
}
static void bank(uint32_t r)
{
    int b = (r >> 8) & 3;
    if (b != s_bank)
    {
        bfc(ECON1, 3);
        if (b)
        {
            bfs(ECON1, b);
        }
        s_bank = b;
    }
}
static uint8_t rcr(uint32_t r)
{
    uint8_t a = r & 0x1F;
    if (a >= 0x1B)
    {
        return rd_common(a);
    }
    bank(r);
    CS_LOW();
    Tahoe_Spi1_Xfer(a);
    if (r & MAC_REG)
    {
        Tahoe_Spi1_Xfer(0);
    }
    uint8_t v = Tahoe_Spi1_Xfer(0);
    CS_HIGH();
    return v;
}
static void wcr(uint32_t r, uint8_t v)
{
    uint8_t a = r & 0x1F;
    if (a >= 0x1B)
    {
        wr_common(a, v);
        return;
    }
    bank(r);
    CS_LOW();
    Tahoe_Spi1_Xfer(0x40 | a);
    Tahoe_Spi1_Xfer(v);
    CS_HIGH();
}
static void wr16(uint32_t r, uint16_t v)
{
    wcr(r, v & 0xFF);
    wcr(r + 1, v >> 8);
}
static void mii_wait(void)
{
    // MISTAT.BUSY clears about 10.24 us after a MII operation; each SPI read already takes longer.
    for (int i = 0; i < 1000 && (rcr(MISTAT) & 1); i++)
    {
    }
}
static uint16_t phy_read(uint8_t reg)
{
    wcr(MIREGADR, reg);
    wcr(MICMD, 1);
    mii_wait();
    wcr(MICMD, 0);
    return rcr(MIRDL) | (rcr(MIRDH) << 8);
}
static void phy_write(uint8_t reg, uint16_t v)
{
    wcr(MIREGADR, reg);
    wcr(MIWRL, v & 0xFF);
    wcr(MIWRH, v >> 8);
    mii_wait();
}

int Enc28j60_Init(const uint8_t mac[6])
{
    Tahoe_Spi1_Init();
    Tahoe_Spi1_Lock();
    g_tahoeSpi1Errors = 0;
    vTaskDelay(pdMS_TO_TICKS(10));
    CS_LOW();
    Tahoe_Spi1_Xfer(0xFF); // system reset command
    CS_HIGH();
    s_bank = -1;
    g_enc28j60.resets++;
    vTaskDelay(pdMS_TO_TICKS(5));
    for (int i = 0; i < 100 && !(rd_common(ESTAT) & 1); i++) // CLKRDY
    {
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    uint8_t rev = rcr(EREVID);
    g_enc28j60.erevid = rev;
    if (rev == 0x00 || rev == 0xFF || rev == 0xEE || g_tahoeSpi1Errors)
    {
        Tahoe_Spi1_Unlock();
        return 0;
    }
    wr16(ERXSTL, RXST);
    wr16(ERXNDL, RXND);
    wr16(ERXRDPTL, RXND);
    s_next = RXST;
    wr16(ETXSTL, TXST);
    wcr(ERXFCON, 0xA1); // unicast to us, broadcast, CRC checked
    wcr(MACON1, 0x01);  // MARXEN
    wcr(MACON3, 0x32);  // pad to 60, TX CRC, frame length check, half duplex
    wcr(MACON4, 0x40);  // DEFER
    wcr(MABBIPG, 0x12);
    wcr(MAIPGL, 0x12);
    wcr(MAIPGH, 0x0C);
    wr16(MAMXFLL, 1518);
    wcr(MAADR1, mac[0]);
    wcr(MAADR2, mac[1]);
    wcr(MAADR3, mac[2]);
    wcr(MAADR4, mac[3]);
    wcr(MAADR5, mac[4]);
    wcr(MAADR6, mac[5]);
    phy_write(0x00, 0x0000); // PHCON1: half duplex, no loopback
    phy_write(0x10, 0x0100); // PHCON2.HDLDIS: no half-duplex loopback
    wcr(EIE, 0xC0);          // INTIE | PKTIE: INT (PD8, active low) follows pending packets
    bfs(ECON1, 0x04);        // RXEN
    Tahoe_Spi1_Unlock();
    return rev;
}

void Enc28j60_SetFilter(uint8_t erxfcon)
{
    Tahoe_Spi1_Lock();
    wcr(ERXFCON, erxfcon);
    Tahoe_Spi1_Unlock();
}

uint32_t Enc28j60_DebugRegs(void)
{
    Tahoe_Spi1_Lock();
    uint32_t v = rcr(0x1B) | (rcr(0x1C) << 8) | (rcr(0x1D) << 16) | ((uint32_t)rcr(EPKTCNT) << 24);
    Tahoe_Spi1_Unlock();
    return v; // EIE | EIR<<8 | ESTAT<<16 | EPKTCNT<<24
}

int Enc28j60_LinkUp(void)
{
    Tahoe_Spi1_Lock();
    int up = (phy_read(0x11) >> 10) & 1; // PHSTAT2.LSTAT
    Tahoe_Spi1_Unlock();
    g_enc28j60.link = up;
    return up;
}

int Enc28j60_IntAsserted(void)
{
    return !(PSR(PORTD) & (1u << 8));
}

int Enc28j60_PacketsPending(void)
{
    Tahoe_Spi1_Lock();
    int n = rcr(EPKTCNT);
    Tahoe_Spi1_Unlock();
    return n;
}

// The bus lock is held between RxBegin and RxEnd (and TxBegin and TxCommit) so a frame is never
// interleaved with another SPI1 user.
int Enc28j60_RxBegin(void)
{
    Tahoe_Spi1_Lock();
    if (rcr(EPKTCNT) == 0)
    {
        Tahoe_Spi1_Unlock();
        return 0;
    }
    wr16(ERDPTL, s_next);
    uint8_t h[6];
    CS_LOW();
    Tahoe_Spi1_Xfer(0x3A); // RBM
    for (int i = 0; i < 6; i++)
    {
        h[i] = Tahoe_Spi1_Xfer(0);
    }
    // CS stays low: the frame bytes follow
    uint16_t nxt = h[0] | (h[1] << 8), len = h[2] | (h[3] << 8);
    uint16_t status = h[4] | (h[5] << 8);
    int n = len > 4 ? len - 4 : 0; // strip CRC
    if (!(status & 0x80) || n > 1518 || nxt > RXND)
    {
        // receive error or corrupt header: drop it; a bad chain pointer restarts the ring
        g_enc28j60.rxErrors++;
        CS_HIGH();
        if (nxt > RXND)
        {
            s_next = RXST;
            wr16(ERXRDPTL, RXND);
        }
        else
        {
            s_next = nxt;
            wr16(ERXRDPTL, nxt == RXST ? RXND : nxt - 1);
        }
        bfs(ECON2, 0x40); // PKTDEC
        Tahoe_Spi1_Unlock();
        return 0;
    }
    s_next = nxt;
    g_enc28j60.rxFrames++;
    g_enc28j60.rxBytes += n;
    return n ? n : -1;
}

void Enc28j60_RxRead(uint8_t *dst, int n)
{
    for (int i = 0; i < n; i++)
    {
        uint8_t v = Tahoe_Spi1_Xfer(0);
        if (dst)
        {
            dst[i] = v;
        }
    }
}

void Enc28j60_RxEnd(void)
{
    CS_HIGH();
    wr16(ERXRDPTL, s_next == RXST ? RXND : s_next - 1); // ERXRDPT must be odd
    bfs(ECON2, 0x40);                                   // PKTDEC
    Tahoe_Spi1_Unlock();
}

int Enc28j60_TxBegin(void)
{
    Tahoe_Spi1_Lock();
    bfs(ECON1, 0x80); // TXRST pulse (errata)
    bfc(ECON1, 0x80);
    bfc(EIR, 0x0A); // clear TXIF, TXERIF
    wr16(EWRPTL, TXST);
    CS_LOW();
    Tahoe_Spi1_Xfer(0x7A); // WBM
    Tahoe_Spi1_Xfer(0x00); // per-packet control byte
    return 0;
}

void Enc28j60_TxWrite(const uint8_t *src, int n)
{
    for (int i = 0; i < n; i++)
    {
        Tahoe_Spi1_Xfer(src[i]);
    }
}

int Enc28j60_TxCommit(int total)
{
    CS_HIGH();
    wr16(ETXNDL, TXST + total); // control byte at TXST, data TXST+1 .. TXST+total
    bfs(ECON1, 0x08);           // TXRTS
    int rc = 0;
    int i;
    for (i = 0; i < 200 && (rd_common(ECON1) & 0x08); i++)
    {
        vTaskDelay(1);
    }
    if (i >= 200)
    {
        g_enc28j60.txTimeout++;
        rc = -1;
    }
    else if (rd_common(EIR) & 0x02)
    {
        g_enc28j60.txAbort++;
        rc = -1;
    }
    else
    {
        g_enc28j60.txFrames++;
    }
    Tahoe_Spi1_Unlock();
    return rc;
}
