// NetMicro, MIT licence. Register values verified on hardware in phase 1 (see devices/tahoe-ii/phase1).
#include "board_uart.h"

#define R32(a) (*(volatile uint32_t *)(a))
#define UART1  0x00206000u
#define URXD   R32(UART1 + 0x00)
#define UTXD   R32(UART1 + 0x40)
#define UCR1   R32(UART1 + 0x80)
#define UCR2   R32(UART1 + 0x84)
#define UFCR   R32(UART1 + 0x90)
#define USR2   R32(UART1 + 0x98)
#define UBIR   R32(UART1 + 0xA4)
#define UBMR   R32(UART1 + 0xA8)
#define PORTC  0x0021C200u
#define OCR1_C R32(PORTC + 0x04)
#define GIUS_C R32(PORTC + 0x20)
#define GPR_C  R32(PORTC + 0x38)

void BoardUart_Init(uint32_t baud)
{
    GIUS_C &= ~((1u << 11) | (1u << 12));
    GPR_C &= ~((1u << 11) | (1u << 12));
    OCR1_C &= ~((3u << 22) | (3u << 24));
    UCR1 = 4;
    UCR2 = 0;
    UFCR = (5u << 7); // RFDIV=1: reference clock 16 MHz
    UCR2 = (1u << 14) | (1u << 5) | (1u << 2) | (1u << 1) | 1u;
    // baud = 16 MHz * (UBIR+1) / (16 * (UBMR+1)) -> UBIR=15 gives 16 MHz / (UBMR+1) / 16 * 16
    UBIR = 15;
    UBMR = (16000000u / baud) - 1;
    UCR1 = 5; // UARTCLKEN + UARTEN
}

// Interrupt-driven receive (NetMicro, MIT; settings from the NETMF 4.3.1 Meridian USART driver, Apache-2.0):
// UART1 RX is AITC 30, RXTL=1, UCR1.RRDYEN (bit 9). The ISR drains the FIFO into a ring buffer.
#define RX_IRQ     30u
#define RX_RING    1024u
static volatile uint8_t s_ring[RX_RING];
static volatile uint32_t s_head, s_tail;
static volatile uint8_t s_irq;
volatile uint32_t g_uartRxOverflow;

extern void vPortRegisterIrq(uint32_t ulNumber, void (*pxHandler)(void));

static void RxIsr(void)
{
    uint32_t v;
    while ((v = URXD) & (1u << 15))
    {
        uint32_t n = (s_head + 1) & (RX_RING - 1);
        if (n == s_tail)
        {
            g_uartRxOverflow++;
        }
        else
        {
            s_ring[s_head] = (uint8_t)v;
            s_head = n;
        }
    }
}

void BoardUart_EnableRxIrq(void)
{
    UFCR = (UFCR & ~0x3Fu) | 1u;
    s_irq = 1;
    vPortRegisterIrq(RX_IRQ, RxIsr);
    UCR1 |= (1u << 9);
}

static int TryGetRaw(void);
static volatile uint8_t s_owner;   // BOARD_UART_*
static uint8_t s_mk[2];            // bytes of each wire protocol marker matched so far
static const char s_marker[2][8] = {"NFPKTV1", "NFDBGV1"}; // packet start, debugger-at-boot

int BoardUart_Owner(void) { return s_owner; }

// The debugger latches UART1 when the wire protocol marker arrives while the application has not claimed it.
static void MarkerScan(uint8_t b)
{
    if (s_owner != BOARD_UART_FREE)
    {
        return;
    }
    for (int m = 0; m < 2; m++)
    {
        if (b == (uint8_t)s_marker[m][s_mk[m]])
        {
            if (++s_mk[m] == 7)
            {
                s_owner = BOARD_UART_DEBUGGER;
            }
        }
        else
        {
            s_mk[m] = (b == (uint8_t)s_marker[m][0]) ? 1 : 0;
        }
    }
}

int BoardUart_AppClaim(void)
{
    if (s_owner == BOARD_UART_DEBUGGER)
    {
        return 0;
    }
    s_owner = BOARD_UART_APP;
    return 1;
}

void BoardUart_AppRelease(void)
{
    if (s_owner != BOARD_UART_APP)
    {
        return;
    }
    BoardUart_Init(115200);
    s_head = s_tail = 0;
    s_mk[0] = s_mk[1] = 0;
    BoardUart_EnableRxIrq();
    s_owner = BOARD_UART_FREE;
}

int BoardUart_TryGetByte(void)
{
    if (s_owner == BOARD_UART_APP)
    {
        return -1;
    }
    int c = TryGetRaw();
    if (c >= 0)
    {
        MarkerScan((uint8_t)c);
    }
    return c;
}

static int TryGetRaw(void)
{
    if (s_irq)
    {
        if (s_tail == s_head)
        {
            return -1;
        }
        uint8_t b = s_ring[s_tail];
        s_tail = (s_tail + 1) & (RX_RING - 1);
        return b;
    }
    uint32_t v = URXD;
    if (v & (1u << 15))
    {
        return (int)(v & 0xFF);
    }
    return -1;
}

void BoardUart_PutByte(uint8_t b)
{
    while (!(USR2 & (1u << 14)))
    {
    }
    UTXD = b;
}
