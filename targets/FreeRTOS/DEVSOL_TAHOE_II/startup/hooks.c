// NetMicro, MIT licence. FreeRTOS diagnostic hooks: park in a recognisable loop so a JTAG halt shows why.
#include "FreeRTOS.h"
#include "task.h"
#include <stdint.h>

volatile const char *g_overflowTaskName;

/* Same sequence as CPU_Reset (targetHAL_Power.c), kept local so nanoBooter links too. */
static void wdog_reset(void)
{
    *(volatile uint16_t *)0x00201000 = 0x0001;
    *(volatile uint16_t *)0x00201004 = 0x5555;
    *(volatile uint16_t *)0x00201004 = 0xAAAA;
    for (;;)
    {
    }
}

/* Crash record in SDRAM above the linker's RAM (0x08700000+), so it survives the watchdog reset and can be read over JTAG
 * or reported on the next boot. Ideas from the NETMF/nanoFramework bootloader notes: record why, then reset instead of
 * spinning forever; give up and park after repeated crashes so a JTAG halt still finds the cause. */
#define CRASH_ADDR   0x087FF040UL
#define CRASH_MAGIC  0x43524153u /* 'CRAS' */
#define CRASH_PARK_AFTER 3u
typedef struct
{
    uint32_t magic;
    uint32_t reason;      /* 1 stack overflow, 2 malloc failed, 3 task hung (watchdog) */
    uint32_t count;       /* consecutive crashes without a clean 60 s run */
    char task[16];
} CrashRecord;
#define CRASH ((volatile CrashRecord *)CRASH_ADDR)

static void crash_and_reset(uint32_t reason, const char *task)
{
    portDISABLE_INTERRUPTS();
    if (CRASH->magic != CRASH_MAGIC)
    {
        CRASH->magic = CRASH_MAGIC;
        CRASH->count = 0;
    }
    CRASH->reason = reason;
    CRASH->count++;
    for (int i = 0; i < 15; i++)
    {
        CRASH->task[i] = (task && task[i]) ? task[i] : 0;
        if (!task || !task[i])
        {
            break;
        }
    }
    CRASH->task[15] = 0;
    if (CRASH->count > CRASH_PARK_AFTER)
    {
        for (;;) /* repeated crash: stay put for a JTAG halt */
        {
        }
    }
    wdog_reset();
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    g_overflowTaskName = pcTaskName;
    crash_and_reset(1, pcTaskName);
}

void vApplicationMallocFailedHook(void)
{
    crash_and_reset(2, "malloc");
}

/* Weak no-op so nanoBooter links; nanoCLR overrides it in watchdog.c. */
__attribute__((weak)) void vApplicationTickHook(void)
{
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
