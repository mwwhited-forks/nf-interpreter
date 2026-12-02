// NetMicro, MIT licence. Microchip ENC28J60 MAC/PHY driver over Tahoe-II SPI1 (CS PD7, INT PD8).
// Original work from the datasheet DS39662 and the proven bench image devices/tahoe-ii/enet-net.
#ifndef TAHOE_ENC28J60_H
#define TAHOE_ENC28J60_H
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
    // Reset and configure the chip, set the MAC, enable receive. Returns the EREVID (non-zero) or 0 on failure.
    int Enc28j60_Init(const uint8_t mac[6]);
    uint32_t Enc28j60_DebugRegs(void);
    int Enc28j60_LinkUp(void);              // PHSTAT2.LSTAT
    int Enc28j60_IntAsserted(void);         // PD8 low
    int Enc28j60_PacketsPending(void);      // EPKTCNT
    // Receive: returns the frame length without CRC (0 if none), leaving the frame open for reads.
    // A non-zero return holds the SPI1 lock until Enc28j60_RxEnd.
    int Enc28j60_RxBegin(void);
    void Enc28j60_RxRead(uint8_t *dst, int n); // dst may be NULL to skip bytes
    void Enc28j60_RxEnd(void);                 // release the buffer space, PKTDEC, unlock
    // Transmit: Begin (takes the SPI1 lock), Write (any number of times), Commit(total frame length, unlocks).
    int Enc28j60_TxBegin(void);
    void Enc28j60_TxWrite(const uint8_t *src, int n);
    int Enc28j60_TxCommit(int total); // 0 sent, -1 abort or timeout
    void Enc28j60_SetFilter(uint8_t erxfcon);

    // Counters for bench readback.
    typedef struct
    {
        uint32_t erevid, link, rxFrames, rxBytes, rxErrors, txFrames, txAbort, txTimeout, resets;
    } Enc28j60_Stats;
    extern volatile Enc28j60_Stats g_enc28j60;
#ifdef __cplusplus
}
#endif
#endif
