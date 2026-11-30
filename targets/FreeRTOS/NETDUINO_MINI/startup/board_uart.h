// NetMicro, MIT licence. Polled AT91SAM7X DBGU (PA27 DRXD, PA28 DTXD).
#ifndef BOARD_UART_H
#define BOARD_UART_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void BoardUart_Init(uint32_t baud);
int BoardUart_TryGetByte(void);      // -1 when no byte is waiting
void BoardUart_PutByte(uint8_t b);   // blocks until the transmitter is ready
#ifdef __cplusplus
}
#endif
#endif
