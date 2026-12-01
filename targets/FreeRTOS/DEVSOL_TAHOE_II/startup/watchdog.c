// NetMicro, MIT licence. Hardware watchdog for nanoCLR, fed from the FreeRTOS tick.
#include "FreeRTOS.h"
#include "task.h"
#include <stdint.h>

/* Hardware watchdog (i.MXS WDOG 0x00201000), enabled on the first tick and fed from the tick interrupt. The tick stops
 * when the core is parked in an abort/fault loop or interrupts stay off, so those states reset the board by themselves.
 * WDBG keeps it suspended while a JTAG probe has the core halted. Timeout 8 s ((WT+1) * 0.5 s). */
#define WDOG_WCR (*(volatile uint16_t *)0x00201000)
#define WDOG_WSR (*(volatile uint16_t *)0x00201004)
void vApplicationTickHook(void)
{
    static uint32_t ticks;
    static uint32_t armed;
    ticks++;
    if (!armed)
    {
        armed = 1;
        WDOG_WCR = (0x0Fu << 8) | 0x0003u; /* WT=15, WDBG, WDE */
        WDOG_WSR = 0x5555;
        WDOG_WSR = 0xAAAA;
    }
    if ((ticks & 0x3F) == 0) /* every 64 ticks */
    {
        WDOG_WSR = 0x5555;
        WDOG_WSR = 0xAAAA;
    }
    if (ticks == 60000u) /* a clean minute: forget earlier crashes (crash record, see hooks.c) */
    {
        volatile uint32_t *rec = (volatile uint32_t *)0x087FF040UL;
        if (rec[0] == 0x43524153u)
        {
            rec[2] = 0;
        }
    }
}

