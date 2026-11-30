// NetMicro, MIT licence. Netduino Mini (ARM7TDMI) target header.
// The shared FreeRTOS hardfault.c includes this NXP header and calls NVIC_SystemReset();
// map that to the board reset.
#ifndef MIMXRT1062_H
#define MIMXRT1062_H
#ifdef __cplusplus
extern "C" {
#endif
void CPU_Reset(void);
#define NVIC_SystemReset() CPU_Reset()
#ifdef __cplusplus
}
#endif
#endif
