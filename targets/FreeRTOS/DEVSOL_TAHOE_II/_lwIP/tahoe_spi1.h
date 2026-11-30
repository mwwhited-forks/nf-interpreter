// NetMicro, MIT licence. Tahoe-II SPI1 (CSPI1) bus shared by the ENC28J60 (CS PD7), the SD slot
// (CS PA9) and the touch controller (CS PD9). Master, mode 0, 8 bit, 3 MHz (PERCLK2 48 MHz / 16).
// Callers take the bus lock around a whole chip-select transaction.
#ifndef TAHOE_SPI1_H
#define TAHOE_SPI1_H
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
    void Tahoe_Spi1_Init(void);          // idempotent: pins, CS parking, controller reset
    void Tahoe_Spi1_Lock(void);          // recursive mutex
    void Tahoe_Spi1_Unlock(void);
    uint8_t Tahoe_Spi1_Xfer(uint8_t b);  // one byte, returns 0xEE and bumps the error count on timeout
    extern volatile uint32_t g_tahoeSpi1Errors;
#ifdef __cplusplus
}
#endif
#endif
