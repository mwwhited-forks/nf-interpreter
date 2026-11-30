// NetMicro, MIT licence. Netduino Mini (AT91SAM7X512) early init: watchdog, flash, clocks, AIC defaults.
// Runs from start.S before .data/.bss are initialised, so it must not use any initialised or static state.
#include <stdint.h>

#define R32(a) (*(volatile uint32_t *)(a))

// Watchdog
#define WDT_MR 0xFFFFFD44u
// Memory controller / embedded flash controllers (two 256 KB banks)
#define EFC0_FMR 0xFFFFFF60u
#define EFC1_FMR 0xFFFFFF70u
// PMC
#define PMC_PCER 0xFFFFFC10u
#define CKGR_MOR 0xFFFFFC20u
#define CKGR_PLLR 0xFFFFFC2Cu
#define PMC_MCKR 0xFFFFFC30u
#define PMC_SR 0xFFFFFC68u
#define SR_MOSCS (1u << 0)
#define SR_LOCK (1u << 2)
#define SR_MCKRDY (1u << 3)
// AIC
#define AIC_SVR(i) (0xFFFFF080u + 4u * (i))
#define AIC_IDCR 0xFFFFF124u
#define AIC_ICCR 0xFFFFF128u
#define AIC_EOICR 0xFFFFF130u
#define AIC_SPU 0xFFFFF134u

extern void vDefaultIrq(void);

void BoardInit(void)
{
    R32(WDT_MR) = 0x8000u; // WDDIS

    // 1 flash wait state is required above 30 MHz; FMCN = MCK cycles per microsecond for programming
    R32(EFC0_FMR) = (1u << 8) | (48u << 16);
    R32(EFC1_FMR) = (1u << 8) | (48u << 16);

    // main oscillator (18.432 MHz crystal)
    R32(CKGR_MOR) = (0x40u << 8) | 1u;
    while (!(R32(PMC_SR) & SR_MOSCS))
    {
    }
    // PLL: 18.432 MHz * (72 + 1) / 14 = 96.1 MHz, USBDIV 1 (/2)
    R32(CKGR_PLLR) = (1u << 28) | (72u << 16) | (0x1Cu << 8) | 14u;
    while (!(R32(PMC_SR) & SR_LOCK))
    {
    }
    while (!(R32(PMC_SR) & SR_MCKRDY))
    {
    }
    // prescaler /2 first, then select the PLL: MCK = 48.05 MHz
    R32(PMC_MCKR) = (1u << 2);
    while (!(R32(PMC_SR) & SR_MCKRDY))
    {
    }
    R32(PMC_MCKR) = (1u << 2) | 3u;
    while (!(R32(PMC_SR) & SR_MCKRDY))
    {
    }

    // PIOA and PIOB clocks (PIO input registers need the peripheral clock)
    R32(PMC_PCER) = (1u << 2) | (1u << 3);

    // AIC: all sources disabled and cleared, default handler everywhere, 8 end-of-interrupt writes
    R32(AIC_IDCR) = 0xFFFFFFFFu;
    R32(AIC_ICCR) = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < 32; i++)
    {
        R32(AIC_SVR(i)) = (uint32_t)&vDefaultIrq;
    }
    R32(AIC_SPU) = (uint32_t)&vDefaultIrq;
    for (uint32_t i = 0; i < 8; i++)
    {
        R32(AIC_EOICR) = 0;
    }
}
