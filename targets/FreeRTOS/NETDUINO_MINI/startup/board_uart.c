// NetMicro, MIT licence. AT91SAM7X DBGU, polled, 8N1. MCK is 48.05 MHz (see board_init.c).
#include "board_uart.h"

#define R32(a) (*(volatile uint32_t *)(a))
#define DBGU 0xFFFFF200u
#define DBGU_CR R32(DBGU + 0x00)
#define DBGU_MR R32(DBGU + 0x04)
#define DBGU_IDR R32(DBGU + 0x0C)
#define DBGU_SR R32(DBGU + 0x14)
#define DBGU_RHR R32(DBGU + 0x18)
#define DBGU_THR R32(DBGU + 0x1C)
#define DBGU_BRGR R32(DBGU + 0x20)
#define PIOA 0xFFFFF400u
#define PIOA_PDR R32(PIOA + 0x04)
#define PIOA_ASR R32(PIOA + 0x70)

#define BOARD_MCK_HZ 48054857u

void BoardUart_Init(uint32_t baud)
{
    PIOA_ASR = (1u << 27) | (1u << 28); // peripheral A: DRXD, DTXD
    PIOA_PDR = (1u << 27) | (1u << 28);
    DBGU_CR = (1u << 2) | (1u << 3);    // reset RX and TX
    DBGU_IDR = 0xFFFFFFFFu;             // polled: no UART interrupts
    DBGU_MR = (4u << 9);                // no parity, normal mode
    DBGU_BRGR = BOARD_MCK_HZ / (16u * baud);
    DBGU_CR = (1u << 4) | (1u << 6);    // RXEN, TXEN
}

int BoardUart_TryGetByte(void)
{
    if (DBGU_SR & 1u) // RXRDY
    {
        return (int)(DBGU_RHR & 0xFF);
    }
    return -1;
}

void BoardUart_PutByte(uint8_t b)
{
    while (!(DBGU_SR & 2u)) // TXRDY
    {
    }
    DBGU_THR = b;
}
