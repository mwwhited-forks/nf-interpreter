/*
 * FreeRTOS port for ARM920T (i.MXS MC9328MXS), ARM state only.
 * Adapted from the FreeRTOS ARM7 GCC port (MIT licence, Copyright (C) Amazon.com, Inc.
 * or its affiliates / Real Time Engineers Ltd). Changes (NetMicro contributors, MIT):
 * context save/restore moved to portISR.S, no Thumb interworking, ARM920T timer/AITC in port.c.
 */
#ifndef PORTMACRO_H
#define PORTMACRO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define portCHAR        char
#define portFLOAT       float
#define portDOUBLE      double
#define portLONG        long
#define portSHORT       short
#define portSTACK_TYPE  uint32_t
#define portBASE_TYPE   long

typedef portSTACK_TYPE StackType_t;
typedef long BaseType_t;
typedef unsigned long UBaseType_t;

#if (configUSE_16_BIT_TICKS == 1)
typedef uint16_t TickType_t;
#define portMAX_DELAY ((TickType_t)0xffff)
#else
typedef uint32_t TickType_t;
#define portMAX_DELAY ((TickType_t)0xffffffffUL)
#endif

#define portSTACK_GROWTH    (-1)
#define portTICK_PERIOD_MS  ((TickType_t)1000 / configTICK_RATE_HZ)
#define portBYTE_ALIGNMENT  8
#define portNOP()           __asm volatile("nop")

extern volatile uint32_t ulPortYieldRequired;

/* Voluntary yield: SWI handled by vPortYieldProcessor (portISR.S). */
#define portYIELD()                 __asm volatile("swi 0" ::: "memory")
#define portYIELD_WITHIN_API()      portYIELD()
#define portEND_SWITCHING_ISR(x)    do { if (x) { ulPortYieldRequired = 1; } } while (0)
#define portYIELD_FROM_ISR(x)       portEND_SWITCHING_ISR(x)

BaseType_t xPortIsInsideInterrupt(void);
void vPortEnterCritical(void);
void vPortExitCritical(void);
uint32_t ulPortSetInterruptMask(void);
void vPortClearInterruptMask(uint32_t ulOldMask);

#define portDISABLE_INTERRUPTS()    ((void)ulPortSetInterruptMask())
#define portENABLE_INTERRUPTS()     vPortClearInterruptMask(0)
#define portENTER_CRITICAL()        vPortEnterCritical()
#define portEXIT_CRITICAL()         vPortExitCritical()
#define portSET_INTERRUPT_MASK_FROM_ISR()       ulPortSetInterruptMask()
#define portCLEAR_INTERRUPT_MASK_FROM_ISR(x)    vPortClearInterruptMask(x)

#define portTASK_FUNCTION_PROTO(vFunction, pvParameters) void vFunction(void *pvParameters)
#define portTASK_FUNCTION(vFunction, pvParameters)       void vFunction(void *pvParameters)

/* Peripheral interrupts: handler runs from the IRQ dispatcher in port.c. */
typedef void (*vPortIrqHandler_t)(void);
void vPortRegisterIrq(uint32_t ulNumber, vPortIrqHandler_t pxHandler);

#ifdef __cplusplus
}
#endif

#endif /* PORTMACRO_H */
