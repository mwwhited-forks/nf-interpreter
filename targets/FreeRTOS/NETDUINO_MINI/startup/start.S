/* Netduino Mini (AT91SAM7X512, ARM7TDMI) reset entry and exception vectors. MIT licence (original work).
 *
 * The vector table is linked at the flash base (0x00100000, aliased at 0 after reset). start.S copies it to the
 * first 0x40 bytes of SRAM and then sets MC_RCR.RCB, so address 0 is SRAM and the vectors stay valid when the
 * flash alias goes away. The IRQ vector reads the AIC vector register (AIC_IVR), as in the Atmel crt.
 * The image is built as Thumb with interwork; this file is ARM state. */
    .arm
    .section .vectors, "ax"
    .global _vectors
_vectors:
    ldr   pc, [pc, #24]             /* 0x00 reset */
    ldr   pc, [pc, #24]             /* 0x04 undefined */
    ldr   pc, [pc, #24]             /* 0x08 SWI (FreeRTOS yield) */
    ldr   pc, [pc, #24]             /* 0x0C prefetch abort */
    ldr   pc, [pc, #24]             /* 0x10 data abort */
    nop                             /* 0x14 reserved */
    ldr   pc, [pc, #-0xF20]         /* 0x18 IRQ: AIC_IVR (0xFFFFF100) */
    ldr   pc, [pc, #-0xF20]         /* 0x1C FIQ: AIC_FVR (0xFFFFF104) */
    .word _start                    /* 0x20 */
    .word vFault                    /* 0x24 */
    .word vPortYieldProcessor       /* 0x28 */
    .word vFault                    /* 0x2C */
    .word vFault                    /* 0x30 */
    .word 0                         /* 0x34 */
    .word 0                         /* 0x38 */
    .word 0                         /* 0x3C */

    .section .text.start, "ax"
    .global _start
_start:
    msr   cpsr_c, #0xD2             /* IRQ mode, IRQ+FIQ masked */
    ldr   sp, =_irq_stack_top
    msr   cpsr_c, #0xDF             /* System mode (tasks) */
    ldr   sp, =_stack_top
    msr   cpsr_c, #0xD3             /* SVC mode: last, the scheduler start (vPortISRStartFirstTask) must run in SVC */
    ldr   sp, =_svc_stack_top

    /* watchdog off, flash wait states, main oscillator, PLL, master clock, AIC defaults */
    ldr   r0, =BoardInit
    mov   lr, pc
    bx    r0

    /* .data: copy from load address when it differs from the run address */
    ldr   r0, =_sidata
    ldr   r1, =_sdata
    ldr   r2, =_edata
    cmp   r0, r1
    beq   2f
1:  cmp   r1, r2
    ldrcc r3, [r0], #4
    strcc r3, [r1], #4
    bcc   1b
2:
    /* .bss */
    ldr   r0, =__bss_start
    ldr   r1, =__bss_end
    mov   r2, #0
3:  cmp   r0, r1
    strcc r2, [r0], #4
    bcc   3b

    /* vectors: copy from flash to the first 0x40 bytes of SRAM, then remap SRAM to address 0 */
    ldr   r0, =_vectors
    ldr   r1, =0x00200000
    mov   r2, #0x40
4:  ldr   r3, [r0], #4
    str   r3, [r1], #4
    subs  r2, r2, #4
    bne   4b
    ldr   r0, =0xFFFFFF00           /* MC_RCR */
    mov   r1, #1                    /* RCB: toggle remap */
    str   r1, [r0]

    ldr   r0, =main
    mov   lr, pc
    bx    r0
vFault:
    b     vFault

/* AIC default and spurious handler: end of interrupt, return. */
    .global vDefaultIrq
vDefaultIrq:
    stmfd sp!, {r0}
    ldr   r0, =0xFFFFF130           /* AIC_EOICR */
    str   r0, [r0]
    ldmfd sp!, {r0}
    subs  pc, lr, #4
    .ltorg

/* long xPortIsInsideInterrupt(void): 1 when CPSR mode is IRQ or FIQ. Tasks run in SYS mode. */
    .arm
    .global xPortIsInsideInterrupt
    .type xPortIsInsideInterrupt, %function
xPortIsInsideInterrupt:
    mrs   r0, cpsr
    and   r0, r0, #0x1F
    cmp   r0, #0x12
    cmpne r0, #0x11
    moveq r0, #1
    movne r0, #0
    bx    lr
