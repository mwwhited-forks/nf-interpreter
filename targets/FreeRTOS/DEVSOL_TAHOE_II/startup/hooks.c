// NetMicro, MIT licence. FreeRTOS diagnostic hooks: park in a recognisable loop so a JTAG halt shows why.
#include "FreeRTOS.h"
#include "task.h"

volatile const char *g_overflowTaskName;

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    g_overflowTaskName = pcTaskName;
    portDISABLE_INTERRUPTS();
    for (;;)
    {
    }
}

void vApplicationMallocFailedHook(void)
{
    portDISABLE_INTERRUPTS();
    for (;;)
    {
    }
}

/* Bench diagnostics: CLR_Debug::Printf text lands in a RAM log readable over JTAG (symbol g_dbgLog).
 * Overrides the weak no-op in src/PAL/COM/COM_stubs.c. */
#include <stddef.h>
#include <stdint.h>

volatile char g_dbgLog[32768];
volatile uint32_t g_dbgLogLen;

int DebuggerPort_Write(int comPortNum, const char *data, size_t size, int maxRetries)
{
    (void)comPortNum;
    (void)maxRetries;
    for (size_t i = 0; i < size; i++)
    {
        if (g_dbgLogLen < sizeof(g_dbgLog) - 1)
        {
            g_dbgLog[g_dbgLogLen++] = data[i];
            g_dbgLog[g_dbgLogLen] = 0;
        }
    }
    return (int)size;
}
