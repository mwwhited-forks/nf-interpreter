/* Tahoe-II (ARM920T) reset entry and vector table. MIT licence (original work, derived from
 * devices/tahoe-ii/phase1/start.S). Vectors are copied to VA 0 (stock MMU maps VA 0 to physical
 * 0x08700000); the copy goes through the CPU, then D lines are cleaned and the I-cache invalidated. */
    .arm
    .section .vectors, "ax"
    .global _vectors
_vectors:
    ldr   pc, =_start
    ldr   pc, =vFault               /* undefined */
    ldr   pc, =vPortYieldProcessor  /* SWI */
    ldr   pc, =vFault               /* prefetch abort */
    ldr   pc, =vFault               /* data abort */
    nop
    ldr   pc, =vPortIrqEntry        /* IRQ */
    ldr   pc, =vFault               /* FIQ */
    .ltorg

    .section .text.start, "ax"
    .global _start
_start:
    msr   cpsr_c, #0xD2             /* IRQ mode, IRQ+FIQ masked */
    ldr   sp, =_irq_stack_top
    msr   cpsr_c, #0xD3             /* SVC mode (FreeRTOS starts the first task from here) */
    ldr   sp, =_svc_stack_top
    msr   cpsr_c, #0xDF             /* System mode */
    ldr   sp, =_stack_top

    /* Quiesce state left by a previous image (a WDOG reset does not reset GPT1 or the AITC): stop GPT1 and
     * mask every AITC source, otherwise a stale tick IRQ is taken before the scheduler exists. */
    mov   r0, #0
    ldr   r1, =0x00202000           /* GPT1 TCTL */
    str   r0, [r1]
    ldr   r1, =0x00202014           /* GPT1 TSTAT */
    str   r0, [r1]
    ldr   r1, =0x00223010           /* AITC INTENABLEH */
    str   r0, [r1]
    ldr   r1, =0x00223014           /* AITC INTENABLEL */
    str   r0, [r1]

    /* Flash-linked image: the cold-start bootloader leaves caches off, which makes flash code and the byte-wise libc
     * loops very slow (CLR startup took ~1 min). The ARM920T I-cache works with the MMU off, so enable it here. */
    ldr   r0, =_vectors
    ldr   r1, =0x10000000
    cmp   r0, r1
    bcc   5f
    mov   r0, #0
    mcr   p15, 0, r0, c7, c5, 0     /* invalidate I-cache */
    mrc   p15, 0, r0, c1, c0, 0
    orr   r0, r0, #0x1000           /* I bit */
    mcr   p15, 0, r0, c1, c0, 0
    nop
    nop
5:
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

    /* Flash-linked image behind the cold-start nanoBooter: VA 0 is the flash mirror (MMU off) and cannot be written,
     * so hand the SWI and IRQ handlers to the bootloader's pointer table instead (see coldstart.S, VEC_TABLE). */
    ldr   r0, =_vectors
    ldr   r1, =0x10000000
    cmp   r0, r1
    bcc   9f
    ldr   r1, =0x08700100
    ldr   r2, =vPortYieldProcessor
    str   r2, [r1, #0x08]
    ldr   r2, =vPortIrqEntry
    str   r2, [r1, #0x18]
    b     10f
9:
    /* vectors to VA 0 */
    ldr   r0, =_vectors
    mov   r1, #0
    mov   r2, #0x40
4:  ldr   r3, [r0], #4
    str   r3, [r1], #4
    subs  r2, r2, #4
    bne   4b
    mov   r0, #0
    mcr   p15, 0, r0, c7, c10, 1    /* clean D line at VA 0x00 */
    mov   r0, #0x20
    mcr   p15, 0, r0, c7, c10, 1    /* clean D line at VA 0x20 */
    mov   r0, #0
    mcr   p15, 0, r0, c7, c10, 4    /* drain write buffer */
    mcr   p15, 0, r0, c7, c5, 0     /* invalidate I-cache */
10:

    bl    main
vFault:
    b     vFault
    .ltorg
