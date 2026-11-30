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
#ifdef __cplusplus
}
#endif
#endif
