//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
#include <nanoHAL_v2.h>

void CPU_Reset()
{
    // Same sequence as the NETMF 4.3 MC9328 HAL (MC9328MXL_WATCHDOG_Driver::ResetCpu, Apache-2.0): interrupts off
    // first, enable the watchdog, service it with the reload key pair, wait for the reset. Without the IRQ mask the
    // FreeRTOS tick kept running and the core was later found parked in abort mode instead of restarting.
    uint32_t tmp;

    __asm volatile("mrs %0, cpsr \n\t"
                   "orr %0, %0, #0xC0 \n\t"
                   "msr cpsr_c, %0 \n\t"
                   : "=r"(tmp));

    *(volatile uint16_t *)0x00201000 = 0x0001; // WCR: WDE
    *(volatile uint16_t *)0x00201004 = 0x5555; // WSR reload key 1
    *(volatile uint16_t *)0x00201004 = 0xAAAA; // WSR reload key 2
    for (;;)
    {
    }
}

void CPU_Sleep(SLEEP_LEVEL_type level, uint64_t wakeEvents)
{
    (void)level;
    (void)wakeEvents;
}

bool CPU_IsSoftRebootSupported()
{
    return true;
}

void CPU_SetPowerMode(PowerLevel_type powerLevel)
{
    (void)powerLevel;
}
