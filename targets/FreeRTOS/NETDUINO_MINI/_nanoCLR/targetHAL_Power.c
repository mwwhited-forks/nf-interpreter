//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
#include <nanoHAL_v2.h>

void CPU_Reset()
{
    // AT91SAM7X reset controller: RSTC_CR with key 0xA5, PROCRST | PERRST | EXTRST
    *(volatile uint32_t *)0xFFFFFD00u = 0xA500000Du;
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
