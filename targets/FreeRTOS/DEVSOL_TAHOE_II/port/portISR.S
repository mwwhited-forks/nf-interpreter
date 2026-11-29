/*
 * FreeRTOS ARM920T port: context switch and IRQ/SWI entry (ARM state).
 * Context frame layout and save/restore sequence adapted from the FreeRTOS ARM7 GCC port
 * (MIT licence, Copyright (C) Amazon.com, Inc. or its affiliates / Real Time Engineers Ltd).
 * Modifications MIT, NetMicro contributors.
 *
 * Frame on the task stack (top first): ulCriticalNesting, SPSR, R0-R14, return address (+4).
 */
    .arm
    .text

    .macro PORT_SAVE_CONTEXT
    stmdb   sp!, {r0}
    stmdb   sp, {sp}^                   /* user/system SP */
    nop
    sub     sp, sp, #4
    ldmia   sp!, {r0}                   /* r0 = task stack pointer */
    stmdb   r0!, {lr}                   /* push return address */
    mov     lr, r0
    ldmia   sp!, {r0}                   /* restore r0 */
    stmdb   lr, {r0-lr}^                /* push user/system r0-r14 */
    nop
    sub     lr, lr, #60
    mrs     r0, spsr
    stmdb   lr!, {r0}
    ldr     r0, =ulCriticalNesting
    ldr     r0, [r0]
    stmdb   lr!, {r0}
    ldr     r0, =pxCurrentTCB
    ldr     r0, [r0]
    str     lr, [r0]                    /* save new top of stack in the TCB */
    .endm

    .macro PORT_RESTORE_CONTEXT
    ldr     r0, =pxCurrentTCB
    ldr     r0, [r0]
    ldr     lr, [r0]
    ldr     r0, =ulCriticalNesting
    ldmfd   lr!, {r1}
    str     r1, [r0]
    ldmfd   lr!, {r0}
    msr     spsr_cxsf, r0
    ldmfd   lr, {r0-r14}^
    nop
    ldr     lr, [lr, #60]
    subs    pc, lr, #4
    .endm

    .global vPortISRStartFirstTask
vPortISRStartFirstTask:
    msr     cpsr_c, #0xD3               /* SVC mode, IRQ/FIQ masked: LDM ^ is not valid in System mode */
    PORT_RESTORE_CONTEXT

    .global vPortYieldProcessor
vPortYieldProcessor:                    /* SWI 0 */
    add     lr, lr, #4                  /* make LR look like an IRQ return address */
    PORT_SAVE_CONTEXT
    bl      vTaskSwitchContext
    PORT_RESTORE_CONTEXT

    .global vPortIrqEntry
vPortIrqEntry:                          /* IRQ vector target */
    PORT_SAVE_CONTEXT
    bl      vPortIrqDispatch            /* returns non-zero when a switch is wanted */
    cmp     r0, #0
    blne    vTaskSwitchContext
    PORT_RESTORE_CONTEXT

    .ltorg
