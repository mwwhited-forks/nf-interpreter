// NetMicro, MIT licence. Polled i.MXS UART1 (PC11 TXD, PC12 RXD).
#ifndef BOARD_UART_H
#define BOARD_UART_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void BoardUart_Init(uint32_t baud);
void BoardUart_EnableRxIrq(void);    // after the RTOS port is up; RX then fills a 1 KB ring
int BoardUart_TryGetByte(void);      // -1 when no byte is waiting
void BoardUart_PutByte(uint8_t b);   // blocks until the transmitter has room

/* UART1 ownership. The debugger claims it when a wire protocol marker arrives on it before the application has opened
 * COM1; the application (System.IO.Ports COM1) claims it by opening the port. Whoever claims first keeps it until reset
 * (debugger) or until the port is closed (application). */
#define BOARD_UART_FREE     0
#define BOARD_UART_DEBUGGER 1
#define BOARD_UART_APP      2
int BoardUart_Owner(void);
int BoardUart_AppClaim(void);        // 1 = claimed, 0 = the debugger owns UART1
void BoardUart_AppRelease(void);     // gives the port back and restores the 115200 receive ring
#ifdef __cplusplus
}
#endif
#endif
