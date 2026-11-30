//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//

#include "board.h"

#include "FreeRTOS.h"
#include "task.h"

#include <nanoCLR_Application.h>
#include <nanoHAL_v2.h>

void CLRStartupThread(void *argument)
{
    (void)argument;

    CLR_SETTINGS clrSettings;
    (void)memset(&clrSettings, 0, sizeof(CLR_SETTINGS));

    clrSettings.MaxContextSwitches = 50;
    clrSettings.WaitForDebugger = false;
#if defined(NETMICRO_HARD_CLR_REBOOT)
    // A debugger-requested restart (full reset on this board) leaves a marker in SDRAM; honour it once.
    if (*(volatile unsigned int *)0x087FF000 == 0x57414954)
    {
        *(volatile unsigned int *)0x087FF000 = 0;
        clrSettings.WaitForDebugger = true;
    }
#endif
    clrSettings.EnterDebuggerLoopAfterExit = true;

    // initialize nanoHAL
    nanoHAL_Initialize_C();

    ClrStartup(clrSettings);

    vTaskDelete(NULL);

    // this function never returns
}
