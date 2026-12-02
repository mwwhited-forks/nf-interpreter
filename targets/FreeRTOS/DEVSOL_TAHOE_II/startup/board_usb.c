/* NetMicro, MIT licence, except the controller sequences ported from the NETMF 4.3.1 porting kit
 * Meridian_usb/Meridian__USB.cpp (Copyright (c) Microsoft Corporation, Apache-2.0) and Meridian.h
 * (Device Solutions, Apache-2.0). Tahoe-II USB device: CDC ACM serial port serviced by a FreeRTOS task. */
#include "FreeRTOS.h"
#include "task.h"
#include "board_usb.h"
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#define R32(a) (*(volatile u32 *)(a))
#define R8(a)  (*(volatile u8 *)(a))
static struct { u32 setups, cfg_chg, susp, other_global, resets, configured, line_coding_sets, ctrl_line_state, ep0_eof, ep0_eot, ep0_fifo_err, setup_log_n; u8 last_setup[8]; u8 setup_log[16][8]; } S;
volatile u32 g_usbDbg[4];
/* ---- registers ---- */
#define USB      0x00212000u
#define U_STAT   R32(USB + 0x08)
#define U_CTRL   R32(USB + 0x0C)
#define U_DADR   R32(USB + 0x10)
#define U_DDAT   R32(USB + 0x14)
#define U_INTR   R32(USB + 0x18)
#define U_MASK   R32(USB + 0x1C)
#define U_ENAB   R32(USB + 0x24)
#define EPB(n)   (USB + 0x30u + (n) * 0x30u)
#define EP_STAT(n)  R32(EPB(n) + 0x00)
#define EP_INTR(n)  R32(EPB(n) + 0x04)
#define EP_MASK(n)  R32(EPB(n) + 0x08)
#define EP_FDAT8(n) R8(EPB(n) + 0x0C)
#define EP_FSTAT(n) R32(EPB(n) + 0x10)
#define EP_FCTRL(n) R32(EPB(n) + 0x14)
#define EP_FALRM(n) R32(EPB(n) + 0x20)

#define CTRL_CMD_OVER 0x40u
#define CTRL_SPD      0x10u
#define CTRL_ENA      0x08u
#define CTRL_UDC_RST  0x04u
#define CTRL_AFE_ENA  0x02u
#define ENAB_RST      0x80000000u
#define ENAB_ENAB     0x40000000u
#define DADR_CFG      0x80000000u
#define DADR_BSY      0x40000000u
#define UI_RESET_STOP  0x20u
#define UI_RESET_START 0x10u
#define UI_SUSP        0x04u
#define UI_RES         0x08u
#define UI_WAKEUP      0x80000000u
#define MASK_NORMAL    (~(UI_RESET_STOP | UI_RESET_START | UI_SUSP | UI_CFG_CHG))
#define MASK_SUSPENDED (~(UI_WAKEUP | UI_RESET_STOP | UI_RESET_START | UI_RES | UI_CFG_CHG))
#define UI_CFG_CHG     0x01u
#define UI_ALL         0x800000FFu
#define EI_ALL         0x1FFu
#define EI_FIFO_ERROR  0x40u
#define EI_EOT         0x04u
#define EI_DEVREQ      0x02u
#define EI_EOF         0x01u
#define ES_BYTE_CNT_SH 16
#define ES_DIR_IN      0x80u
#define ES_ZLPS        0x04u
#define ES_FLUSH       0x02u
#define EF_WFR         0x20000000u
#define EF_FRAME       0x08000000u

/* No timer is running after a JTAG reset: count loop iterations instead (uncalibrated, ~10 cycles each at 96 MHz). */
static u32 tick;
#define TMR_TCN (++tick)
static void delay_us(u32 us) { for (volatile u32 i = 0; i < us * 10; i++) {} }

/* ---- GPIO port B: PB20..PB27 to their primary (USB) function ---- */
#define PORTB 0x0021C100u
#define GIUS_B R32(PORTB + 0x20)
#define GPR_B  R32(PORTB + 0x38)
#define DDIR_B R32(PORTB + 0x00)

/* ---- endpoint configuration RAM entries (Meridian_USB::EndpointConfiguration) ---- */
#define NLOG 11
static u32 ep_init[NLOG][2];
static void cfg_ep(int i, u32 fifo, u32 maxpkt, u32 dir, u32 type, u32 alt, u32 itf, u32 cfg, u32 epnum, u32 trx)
{
    ep_init[i][0] = (fifo & 7) | ((trx & 3) << 14) | ((maxpkt & 0x3FF) << 16) | ((dir & 1) << 26) | ((type & 3) << 27) | ((alt & 7) << 29);
    ep_init[i][1] = (itf & 3) | ((cfg & 3) << 2) | ((epnum & 0xF) << 4);
}
static int ep_of(int i) { return (ep_init[i][1] >> 4) & 0xF; }
static int alt_of(int i) { return (ep_init[i][0] >> 29) & 7; }
static void set_epbuf(int i)
{
    while (U_DADR & DADR_BSY) {}
    U_DDAT = ep_init[i][1] & 0xFF;
    for (int sh = 24; sh >= 0; sh -= 8) {
        while (U_DADR & DADR_BSY) {}
        U_DDAT = (ep_init[i][0] >> sh) & 0xFF;
    }
}

/* Endpoints: 1 = bulk OUT (data), 2 = bulk IN (data), 3 = interrupt IN (CDC notification). */
#define EP_OUT 1
#define EP_IN  2
#define EP_NOTIFY 3

static int usb_start(void)
{
    for (int i = 0; i < NLOG; i++) { ep_init[i][0] = 0; ep_init[i][1] = 0; }
    cfg_ep(0, 0, 8, 0, 0, 0, 0, 0, 0, 0);                 /* control endpoint: only the size */
    cfg_ep(1, EP_OUT, 64, 0, 2, 0, 1, 1, EP_OUT, 3);      /* bulk OUT, interface 1 */
    cfg_ep(2, EP_IN, 64, 1, 2, 0, 1, 1, EP_IN, 3);        /* bulk IN, interface 1 */
    cfg_ep(3, EP_NOTIFY, 32, 1, 3, 0, 0, 1, EP_NOTIFY, 3); /* interrupt IN, interface 0, always the maximum size */
    int en = 1, alt = 1;                                  /* the rest get bogus alternate numbers, the core misbehaves otherwise */
    for (int i = 4; i < NLOG; i++) {
        u32 mx = en <= 2 ? 64 : 32;
        cfg_ep(i, en, mx, 0, 0, alt, 0, 1, en, 3);
        if (++en >= 6) { en = 1; alt++; }
    }

    GIUS_B &= ~0x0FF00000u;                               /* PB20..PB27: peripheral function */
    GPR_B  &= ~0x0FF00000u;
    R32(PORTB + 0x40) &= ~0x0FF00000u;                    /* PUEN: pull-ups off (tri-state) */
    DDIR_B = (DDIR_B & ~0x0FF00000u) | (1u<<20) | (1u<<21) | (1u<<23) | (1u<<26) | (1u<<27);   /* AFE, ROE, SUSPND, VPO, VMO out; RCV, VP, VM in */

    U_ENAB = ENAB_ENAB;
    U_CTRL &= ~(CTRL_ENA | CTRL_AFE_ENA);
    U_ENAB = 0;
    delay_us(10);
    U_CTRL |= CTRL_UDC_RST;
    delay_us(10);
    U_ENAB |= ENAB_RST;
    u32 t = TMR_TCN;
    while (U_ENAB & ENAB_RST) { if ((u32)(TMR_TCN - t) > 1000000) return 0xE1; }
    t = TMR_TCN;
    while (!(U_DADR & DADR_CFG)) { if ((u32)(TMR_TCN - t) > 1000000) return 0xE2; }
    for (int i = 0; i < NLOG; i++) set_epbuf(i);
    t = TMR_TCN;
    while (U_DADR & DADR_CFG) { U_DDAT = 0; if ((u32)(TMR_TCN - t) > 1000000) return 0xE3; }

    U_INTR = UI_ALL;
    U_MASK = ~(UI_RESET_STOP | UI_RESET_START | UI_SUSP | UI_CFG_CHG);
    for (int e = 0; e < 6; e++) EP_INTR(e) = EI_ALL;

    EP_MASK(0) = ~(EI_FIFO_ERROR | 0x08u | EI_EOT | EI_DEVREQ | EI_EOF);
    EP_STAT(0) = (0u << 5) | (0u << 7) | (0u << 3) | ES_FLUSH;     /* 8 byte, OUT, control */
    for (int e = 1; e < 6; e++) {
        int found = -1;
        for (int i = 0; i < NLOG; i++) if (ep_of(i) == e && alt_of(i) == 0) { found = i; break; }
        u32 st = ES_FLUSH;
        if (found >= 0) {
            EP_MASK(e) = ~(EI_FIFO_ERROR | EI_EOT | EI_EOF);
            u32 mx = (ep_init[found][0] >> 16) & 0x3FF;
            st |= (mx == 64 ? 3u : mx == 32 ? 2u : mx == 16 ? 1u : 0u) << 5;
            if ((ep_init[found][0] >> 26) & 1) st |= ES_DIR_IN;
            st |= ((ep_init[found][0] >> 27) & 3u) << 3;
        } else {
            EP_MASK(e) = 0x1FF;
            st |= 2u << 3;
        }
        EP_STAT(e) = st;
    }
    for (int e = 0; e < 6; e++) { EP_FCTRL(e) = EF_FRAME | 0; EP_FALRM(e) = 0; }
    t = TMR_TCN;
    while (U_INTR & UI_RESET_START) { if ((u32)(TMR_TCN - t) > 1000000) return 0xE4; }

    U_CTRL = CTRL_SPD | CTRL_ENA | CTRL_AFE_ENA;           /* the host can see the device from now */
    return 0;
}

/* ---- descriptors ---- */
static const u8 dev_desc[18] = {
    18, 1, 0x00, 0x02, 0x02, 0x00, 0x00, 8,   /* USB 2.00, class 2 (CDC), ep0 size 8 */
    0x09, 0x12, 0x01, 0x00,                   /* VID 0x1209, PID 0x0001 (pid.codes test) */
    0x00, 0x01, 1, 2, 0, 1
};
static const u8 cfg_desc[67] = {
    9, 2, 67, 0, 2, 1, 0, 0xC0, 50,                                   /* config, 2 interfaces, self powered, 100 mA */
    9, 4, 0, 0, 1, 0x02, 0x02, 0x01, 0,                               /* interface 0: CDC comm, ACM, AT commands */
    5, 0x24, 0x00, 0x10, 0x01,                                        /* header */
    5, 0x24, 0x01, 0x00, 1,                                           /* call management, data interface 1 */
    4, 0x24, 0x02, 0x02,                                              /* ACM: line coding and control line state */
    5, 0x24, 0x06, 0, 1,                                              /* union: master 0, slave 1 */
    7, 5, 0x80 | EP_NOTIFY, 0x03, 32, 0, 255,                         /* notification endpoint, interrupt IN */
    9, 4, 1, 0, 2, 0x0A, 0x00, 0x00, 0,                               /* interface 1: CDC data */
    7, 5, EP_OUT, 0x02, 64, 0, 0,                                     /* bulk OUT */
    7, 5, 0x80 | EP_IN, 0x02, 64, 0, 0                                /* bulk IN */
};
static const u8 str0[4] = { 4, 3, 0x09, 0x04 };
static const u8 str1[34] = { 34, 3, 'D',0,'e',0,'v',0,'i',0,'c',0,'e',0,' ',0,'S',0,'o',0,'l',0,'u',0,'t',0,'i',0,'o',0,'n',0,'s',0 };   /* manufacturer string: "Device Solutions" */
static const u8 str2[26] = { 26, 3, 'T',0,'a',0,'h',0,'o',0,'e',0,'-',0,'I',0,'I',0,' ',0,'C',0,'D',0,'C',0 };
static const u8 line_coding[7] = { 0x00, 0xC2, 0x01, 0x00, 0, 0, 8 };   /* 115200 8N1 */

static volatile int tx_busy, tx_zlp, tx_last_full, rx_masked;
static volatile u32 txh, txt;                          /* defined with the other ring indices below */
static volatile int dev_suspended;
static u8 stat_buf[2], cfg_buf[1], iface_buf[1];

/* ---- control endpoint ---- */
static const u8 *ctl_ptr; static u32 ctl_remaining, ctl_total, ctl_wlength;
static int first_descriptor_packet;

static void ctl_next(void)
{
    if (ctl_ptr) {
        u32 n = ctl_remaining > 8 ? 8 : ctl_remaining;
        if (n == 0) {
            if (ctl_total < ctl_wlength && (ctl_total % 8) == 0 && ctl_total) EP_STAT(0) |= ES_ZLPS;
            else U_CTRL |= CTRL_CMD_OVER;
            ctl_ptr = 0;
            return;
        }
        for (u32 i = 0; i + 1 < n; i++) EP_FDAT8(0) = *ctl_ptr++;
        EP_FCTRL(0) |= EF_WFR;
        EP_FDAT8(0) = *ctl_ptr++;
        ctl_remaining -= n;
        if (first_descriptor_packet) { U_CTRL |= CTRL_CMD_OVER; ctl_ptr = 0; }
    } else {
        U_CTRL |= CTRL_CMD_OVER;
    }
}

/* Returns 1 when the request is unsupported (the original driver then skips the status stage, USB_STATE_STALL). */
static int handle_setup(const u8 *s)
{
    int stall = 0;
    u8 type = s[0], req = s[1]; u16 value = s[2] | (s[3] << 8), len = s[6] | (s[7] << 8);
    const u8 *data = 0; u32 dlen = 0;
    ctl_ptr = 0; first_descriptor_packet = 0;
    if (type == 0x80 && req == 6) {                        /* GET_DESCRIPTOR */
        u8 t = value >> 8, idx = value & 0xFF;
        if (t == 1) { data = dev_desc; dlen = 18; }
        else if (t == 2) { data = cfg_desc; dlen = 67; }
        else if (t == 3) {
            if (idx == 0) { data = str0; dlen = str0[0]; }
            else if (idx == 1) { data = str1; dlen = str1[0]; }
            else if (idx == 2) { data = str2; dlen = str2[0]; }
        }
        if (!data) stall = 1;                                  /* device qualifier, other speed, ...: not supported */
        if (t == 1 && len != 0x12) first_descriptor_packet = 1;   /* first request asks for 8 bytes only */
    } else if (type == 0x80 && req == 0) {                 /* GET_STATUS device: self powered */
        stat_buf[0] = 1; stat_buf[1] = 0; data = stat_buf; dlen = 2;
    } else if ((type == 0x81 || type == 0x82) && req == 0) { /* GET_STATUS interface / endpoint: not halted */
        stat_buf[0] = 0; stat_buf[1] = 0; data = stat_buf; dlen = 2;
    } else if (type == 0x80 && req == 8) {                 /* GET_CONFIGURATION */
        cfg_buf[0] = (u8)S.configured; data = cfg_buf; dlen = 1;
    } else if (type == 0x81 && req == 10) {                /* GET_INTERFACE */
        iface_buf[0] = 0; data = iface_buf; dlen = 1;
    } else if (type == 0x02 && req == 1 && value == 0) {   /* CLEAR_FEATURE(ENDPOINT_HALT): flush the endpoint, restart it */
        int e = s[4] & 0x0F;
        if (e >= 1 && e < 6) { EP_STAT(e) |= ES_FLUSH; if (e == EP_IN) { tx_busy = 0; tx_zlp = 0; } }
    } else if (type == 0xA1 && req == 0x21) {              /* CDC GET_LINE_CODING */
        data = line_coding; dlen = 7;
    } else if (type == 0x21 && req == 0x20) {              /* CDC SET_LINE_CODING (data stage follows) */
        S.line_coding_sets++;
    } else if (type == 0x21 && req == 0x22) {              /* CDC SET_CONTROL_LINE_STATE */
        S.ctrl_line_state = value;
        /* The host opened or closed the port: whatever the device queued for the previous session is stale, and a
           leftover partial frame in front of the first reply desynchronises the host's parser. Drop it. */
        txt = txh; tx_busy = 0; tx_zlp = 0; EP_STAT(EP_IN) |= ES_FLUSH; g_usbDbg[3] += 0x10000;
    }
    if (data) {
        ctl_total = dlen > len ? len : dlen;
        ctl_remaining = ctl_total; ctl_wlength = len; ctl_ptr = data;
    }
    return stall;
}

static void ep0_poll(void)
{
    u32 ei = EP_INTR(0) & ~EP_MASK(0);
    if (ei & 0x08u) {                                      /* multiple setup: discard */
        EP_INTR(0) = 0x08u;
        u32 n = (EP_STAT(0) >> ES_BYTE_CNT_SH) & 0x7F;
        while (n--) (void)EP_FDAT8(0);
    }
    if (ei & EI_EOT) { EP_INTR(0) = EI_EOT; U_CTRL |= CTRL_CMD_OVER; S.ep0_eot++; }
    if ((ei & EI_DEVREQ) && (ei & EI_EOF)) {
        u8 buf[8] = {0}; u32 n = (EP_STAT(0) >> ES_BYTE_CNT_SH) & 0x7F;
        for (u32 i = 0; i < n; i++) { u8 b = EP_FDAT8(0); if (i < 8) buf[i] = b; }
        EP_INTR(0) = EI_DEVREQ | EI_EOF;
        for (int i = 0; i < 8; i++) { S.last_setup[i] = buf[i]; S.setup_log[S.setup_log_n & 15][i] = buf[i]; }
        S.setup_log_n++; S.setups++;
        if (!handle_setup(buf)) ctl_next();
    } else if (ei & EI_DEVREQ) {
        EP_INTR(0) = EI_DEVREQ;
    } else if (ei & EI_EOF) {
        EP_INTR(0) = EI_EOF; S.ep0_eof++;
        if (!ctl_ptr) {                                    /* an OUT data stage, e.g. SET_LINE_CODING: drain it */
            u32 n = (EP_STAT(0) >> ES_BYTE_CNT_SH) & 0x7F;
            while (n--) (void)EP_FDAT8(0);
        }
        ctl_next();
    }
    if (ei & EI_FIFO_ERROR) { EP_INTR(0) = EI_FIFO_ERROR; S.ep0_fifo_err++; }
}

/* Same order as Meridian_USB_Driver::Global_ISR: config change, resume, reset, suspend, wakeup. */
static void usb_reset_event(void)
{
    S.resets++; S.configured = 0;
    for (int e = 0; e < 6; e++) EP_STAT(e) |= ES_FLUSH;
    ctl_ptr = 0;
    tx_busy = 0; tx_zlp = 0;                              /* original ResetEvent clears TxRunning and TxNeedZLPS */
    if (rx_masked) { EP_MASK(EP_OUT) = ~(EI_FIFO_ERROR | EI_EOT | EI_EOF); rx_masked = 0; }
    dev_suspended = 0;
    U_MASK = MASK_NORMAL;
}

static void global_poll(void)
{
    u32 gi = U_INTR & ~U_MASK;
    if (gi & UI_CFG_CHG) { U_INTR = UI_CFG_CHG; S.cfg_chg++; S.configured = (U_STAT >> 5) & 3; }
    if (gi & UI_RES) { U_INTR = UI_RES; dev_suspended = 0; U_MASK = MASK_NORMAL; }
    if (gi & UI_RESET_START) { U_INTR = UI_RESET_START; }
    if (gi & UI_RESET_STOP) { U_INTR = UI_RESET_STOP; usb_reset_event(); }
    if (gi & UI_SUSP) { U_INTR = UI_SUSP; S.susp++; dev_suspended = 1; U_MASK = MASK_SUSPENDED; }
    if (gi & UI_WAKEUP) { U_INTR = UI_WAKEUP; dev_suspended = 0; U_MASK = MASK_NORMAL; }
    u32 rest = gi & ~(UI_CFG_CHG | UI_RES | UI_RESET_START | UI_RESET_STOP | UI_SUSP | UI_WAKEUP);
    if (rest) { U_INTR = rest; S.other_global++; }
}


#define RXN 2048
#define TXN 4096
static u8 rxr[RXN], txr[TXN];
static volatile u32 rxh, rxt, txh, txt;
volatile int g_usbSeen;

static void bulk_poll(void)
{
    u32 ei = EP_INTR(EP_IN) & ~EP_MASK(EP_IN);
    if (ei & EI_EOF) { EP_INTR(EP_IN) = EI_EOF; tx_busy = 0; U_CTRL |= CTRL_CMD_OVER; }
    if (ei & EI_EOT) EP_INTR(EP_IN) = EI_EOT;
    if (ei & EI_FIFO_ERROR) EP_INTR(EP_IN) = EI_FIFO_ERROR;

    ei = EP_INTR(EP_OUT) & ~EP_MASK(EP_OUT);
    if (ei & EI_EOT) EP_INTR(EP_OUT) = EI_EOT;
    if (ei & EI_FIFO_ERROR) EP_INTR(EP_OUT) = EI_FIFO_ERROR;
    if (ei & EI_EOF) {
        u32 n = (EP_STAT(EP_OUT) >> ES_BYTE_CNT_SH) & 0x7F;
        if (n > 64) n = 64;
        if (((rxh - rxt) & (RXN - 1)) + n < RXN - 1) {      /* room: take the packet */
            EP_INTR(EP_OUT) = EI_EOF;
            for (u32 i = 0; i < n; i++) { rxr[rxh] = EP_FDAT8(EP_OUT); rxh = (rxh + 1) & (RXN - 1); }
            if (n) g_usbSeen = 1;
            U_CTRL |= CTRL_CMD_OVER;                         /* as EP_RxISR does */
        } else {
            EP_MASK(EP_OUT) = 0x1FF;                         /* full: mask until the task sees room */
            rx_masked = 1;
        }
    }
    u32 en = EP_INTR(EP_NOTIFY);
    if (en) EP_INTR(EP_NOTIFY) = en;

    if (!tx_busy && S.configured) {
        u32 avail = (txh - txt) & (TXN - 1);
        if (avail) {
            u32 n = avail > 64 ? 64 : avail;
            for (u32 i = 0; i + 1 < n; i++) { EP_FDAT8(EP_IN) = txr[txt]; txt = (txt + 1) & (TXN - 1); }
            EP_FCTRL(EP_IN) |= EF_WFR;
            EP_FDAT8(EP_IN) = txr[txt]; txt = (txt + 1) & (TXN - 1);
            tx_busy = 1; tx_zlp = (n == 64);
        } else if (tx_zlp) {
            EP_STAT(EP_IN) |= ES_ZLPS; tx_zlp = 0; tx_busy = 1;
        }
    }
}

/* USBD interrupts: AITC 47..52 = EP0..EP5, 53 = controller. All sources are serviced by the same non-blocking routines. */
static void usb_isr(void)
{
    global_poll();
    ep0_poll();
    bulk_poll();
}

static void usb_task(void *p)
{
    (void)p;
    if (usb_start()) { g_usbDbg[0] = 0xDEAD; vTaskDelete(NULL); }
    for (u32 n = 47; n <= 53; n++) vPortRegisterIrq(n, usb_isr);
    u32 dead = 0, txstuck = 0;
    for (;;) {
        /* Self-heal: the controller was seen with CTRL_ENA clear and every interrupt masked (the device vanished from
           the bus while the software state looked healthy). Re-run the whole init, which re-attaches to the host. */
        if (U_CTRL & CTRL_ENA) dead = 0;
        else if (++dead >= 200) {
            taskENTER_CRITICAL();
            g_usbDbg[1]++;
            g_usbDbg[2] = usb_start();
            rxh = rxt = txh = txt = 0; tx_busy = 0; tx_zlp = 0; rx_masked = 0; dev_suspended = 0; S.configured = 0;
            taskEXIT_CRITICAL();
            dead = 0;
        }
        taskENTER_CRITICAL();
        if (rx_masked && ((rxh - rxt) & (RXN - 1)) < RXN / 2) {
            EP_MASK(EP_OUT) = ~(EI_FIFO_ERROR | EI_EOT | EI_EOF);
            rx_masked = 0;
        }
        /* TX watchdog: a transfer whose IN EOF never arrives (host stopped reading, or the interrupt was lost) must not
           block transmit forever. After 250 ms flush the IN FIFO and let the next poll start fresh. */
        if (tx_busy) { if (++txstuck >= 250) { EP_STAT(EP_IN) |= ES_FLUSH; tx_busy = 0; tx_zlp = 0; txstuck = 0; g_usbDbg[3]++; } }
        else txstuck = 0;
        bulk_poll();                    /* starts transmission of queued bytes */
        taskEXIT_CRITICAL();
        vTaskDelay(1);
    }
}

void BoardUsb_Init(void) { xTaskCreate(usb_task, "usb", 512, NULL, configMAX_PRIORITIES - 1, NULL); }
int BoardUsb_Active(void) { return g_usbSeen && !dev_suspended; }
int BoardUsb_TryGetByte(void)
{
    if (rxh == rxt) return -1;
    u8 b = rxr[rxt]; rxt = (rxt + 1) & (RXN - 1); return b;
}
void BoardUsb_PutByte(u8 b)
{
    for (;;) {
        taskENTER_CRITICAL();                /* reserve + store atomically: a preempting producer must not rewind txh */
        u32 h = txh, nh = (h + 1) & (TXN - 1);
        if (nh != txt) { txr[h] = b; txh = nh; taskEXIT_CRITICAL(); return; }
        taskEXIT_CRITICAL();
        if (!S.configured) return;       /* nobody listening: drop */
        vTaskDelay(1);
    }
}
