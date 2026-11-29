//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
#include <nanoHAL_v2.h>

void CPU_Reset()
{
    // i.MXS watchdog: enable with the shortest timeout and wait for the reset
    *(volatile uint16_t *)0x00201000 = 0x0001; // WCR: WDE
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
