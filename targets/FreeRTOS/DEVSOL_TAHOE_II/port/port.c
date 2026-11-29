/*
 * FreeRTOS port for ARM920T (i.MXS MC9328MXS): task stack setup, scheduler start, tick timer.
 * Stack initialisation adapted from the FreeRTOS ARM7 GCC port (MIT licence, Copyright (C)
 * Amazon.com, Inc. or its affiliates / Real Time Engineers Ltd). Modifications MIT, NetMicro
 * contributors. Tick: GPT1 on PERCLK1 via AITC (values verified on hardware in phase 1).
 */
#include <stdlib.h>
#include "FreeRTOS.h"
#include "task.h"

#define portINITIAL_SPSR            ((StackType_t)0x1f)   /* System mode, ARM state, IRQ/FIQ enabled */
#define portINSTRUCTION_SIZE        ((StackType_t)4)
#define portNO_CRITICAL_NESTING     ((uint32_t)0)

/* i.MXS GPT1 */
#define GPT1_BASE       0x00202000UL
#define GPT1_TCTL       (*(volatile uint32_t *)(GPT1_BASE + 0x00))
#define GPT1_TPRER      (*(volatile uint32_t *)(GPT1_BASE + 0x04))
#define GPT1_TCMP       (*(volatile uint32_t *)(GPT1_BASE + 0x08))
#define GPT1_TSTAT      (*(volatile uint32_t *)(GPT1_BASE + 0x14))
#define GPT_TCTL_TEN         (1u << 0)
#define GPT_TCTL_SRC_PERCLK1 (1u << 1)
#define GPT_TCTL_IRQEN       (1u << 4)

/* i.MXS AITC */
#define AITC_BASE       0x00223000UL
#define AITC_NIMASK     (*(volatile uint32_t *)(AITC_BASE + 0x04))
#define AITC_INTENNUM   (*(volatile uint32_t *)(AITC_BASE + 0x08))
#define AITC_INTDISNUM  (*(volatile uint32_t *)(AITC_BASE + 0x0C))
#define AITC_NIVECSR    (*(volatile uint32_t *)(AITC_BASE + 0x40))
#define IRQ_GPT1        59u
#define IRQ_COUNT       64u

#define PORT_PERCLK1_HZ     16000000UL
#define PORT_GPT_PRESCALER  16UL

volatile uint32_t ulCriticalNesting = 9999UL;
volatile uint32_t ulPortYieldRequired = 0;

static vPortIrqHandler_t xIrqTable[IRQ_COUNT];

extern void vPortISRStartFirstTask(void);

StackType_t *pxPortInitialiseStack(StackType_t *pxTopOfStack, TaskFunction_t pxCode, void *pvParameters)
{
    StackType_t *pxOriginalTOS = pxTopOfStack;
    int i;

    pxTopOfStack--;
    *pxTopOfStack = (StackType_t)pxCode + portINSTRUCTION_SIZE; /* return address, IRQ style */
    pxTopOfStack--;
    *pxTopOfStack = 0;                                  /* R14 */
    pxTopOfStack--;
    *pxTopOfStack = (StackType_t)pxOriginalTOS;         /* R13 */
    for (i = 12; i >= 1; i--)
    {
        pxTopOfStack--;
        *pxTopOfStack = (StackType_t)(i * 0x01010101u); /* R12..R1 */
    }
    pxTopOfStack--;
    *pxTopOfStack = (StackType_t)pvParameters;          /* R0 */
    pxTopOfStack--;
    *pxTopOfStack = portINITIAL_SPSR;
    pxTopOfStack--;
    *pxTopOfStack = portNO_CRITICAL_NESTING;
    return pxTopOfStack;
}

void vPortRegisterIrq(uint32_t ulNumber, vPortIrqHandler_t pxHandler)
{
    if (ulNumber < IRQ_COUNT)
    {
        xIrqTable[ulNumber] = pxHandler;
        if (pxHandler != NULL)
        {
            AITC_INTENNUM = ulNumber;
        }
        else
        {
            AITC_INTDISNUM = ulNumber;
        }
    }
}

/* Called from vPortIrqEntry (portISR.S) with the task context saved. Returns non-zero when a
 * context switch should follow. */
uint32_t vPortIrqDispatch(void)
{
    uint32_t ulSwitch = 0;
    uint32_t ulNumber = AITC_NIVECSR >> 16;

    if (ulNumber == IRQ_GPT1)
    {
        (void)GPT1_TSTAT;       /* read, then clear COMP */
        GPT1_TSTAT = 0;
        if (xTaskIncrementTick() != pdFALSE)
        {
            ulSwitch = 1;
        }
    }
    else if (ulNumber < IRQ_COUNT && xIrqTable[ulNumber] != NULL)
    {
        xIrqTable[ulNumber]();
    }

    if (ulPortYieldRequired)
    {
        ulPortYieldRequired = 0;
        ulSwitch = 1;
    }
    return ulSwitch;
}

static void prvSetupTimerInterrupt(void)
{
    AITC_NIMASK = 0x1F;                                 /* allow all priorities */
    GPT1_TCTL = 0;
    GPT1_TPRER = PORT_GPT_PRESCALER - 1;
    GPT1_TCMP = (PORT_PERCLK1_HZ / PORT_GPT_PRESCALER) / configTICK_RATE_HZ;
    GPT1_TSTAT = 0;
    GPT1_TCTL = GPT_TCTL_IRQEN | GPT_TCTL_SRC_PERCLK1 | GPT_TCTL_TEN;
    AITC_INTENNUM = IRQ_GPT1;
}

BaseType_t xPortStartScheduler(void)
{
    prvSetupTimerInterrupt();
    vPortISRStartFirstTask();
    return 0;   /* not reached */
}

void vPortEndScheduler(void)
{
}

uint32_t ulPortSetInterruptMask(void)
{
    uint32_t ulOld, ulNew;
    __asm volatile("mrs %0, cpsr\n\torr %1, %0, #0xC0\n\tmsr cpsr_c, %1"
                   : "=r"(ulOld), "=r"(ulNew) :: "memory");
    return ulOld & 0xC0;
}

void vPortClearInterruptMask(uint32_t ulOldMask)
{
    uint32_t ulCpsr;
    __asm volatile("mrs %0, cpsr" : "=r"(ulCpsr));
    ulCpsr = (ulCpsr & ~0xC0u) | (ulOldMask & 0xC0u);
    __asm volatile("msr cpsr_c, %0" :: "r"(ulCpsr) : "memory");
}

void vPortEnterCritical(void)
{
    (void)ulPortSetInterruptMask();
    ulCriticalNesting++;
}

void vPortExitCritical(void)
{
    if (ulCriticalNesting > portNO_CRITICAL_NESTING)
    {
        ulCriticalNesting--;
        if (ulCriticalNesting == portNO_CRITICAL_NESTING)
        {
            vPortClearInterruptMask(0);
        }
    }
}

/* Non-zero when executing in IRQ mode (CPSR mode bits 0x12). */
BaseType_t xPortIsInsideInterrupt(void)
{
    uint32_t ulCpsr;
    __asm volatile("mrs %0, cpsr" : "=r"(ulCpsr));
    return ((ulCpsr & 0x1F) == 0x12) ? 1 : 0;
}
