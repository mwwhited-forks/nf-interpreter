// NetMicro, MIT licence. FreeRTOS diagnostic hooks: park in a recognisable loop so a debugger halt shows why.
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
