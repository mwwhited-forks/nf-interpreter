/*
 * Tahoe-II (i.MXS MC9328MXS, ARM920T) cold-start code: vector table, clocks, EIM chip selects, SDRAM
 * controller, stacks, .data/.bss, then main().
 *
 * NetMicro, MIT licence. Original work written from the MC9328MXS Reference Manual (Rev. 1.1) and the
 * register values recorded in docs/devices/tahoe-ii.md ("Startup values"). No Device Solutions BSP
 * source is used. See docs/designs/tahoe-ii/bootloader-init.md for every step and its verification state.
 *
 * Drop-in replacement for start.S in a flash-resident image linked at 0x10000000 (nanoBooter): same
 * entry symbol (_start), same linker symbols, same stack symbols. Selected by the CMake option
 * TAHOE_COLD_START; it is NOT linked into the SDRAM-resident bench images (the stock bootloader has
 * already done all of this there).
 *
 * Constraints before SDRAM is up: no stack, no RAM, no function calls. Everything up to the label
 * 'sdram_ready' is register-only code that runs from flash (CS0, 62 wait states at reset, so slow).
 *
 * MMU and caches stay off. With the MMU off the boot flash is also visible at address 0 (the CPU
 * fetches the exception vectors from the flash mirror), so the vector table is the flash-resident
 * table below and is NOT copied to VA 0 (writing to address 0 would write to the flash).
 */

/* ---- register map (MC9328MXS RM) ---- */
    .equ  CRM_BASE,      0x0021B000
    .equ  CRM_CSCR,      0x00             /* Clock Source Control */
    .equ  CRM_MPCTL0,    0x04
    .equ  CRM_MPCTL1,    0x08
    .equ  CRM_SPCTL0,    0x0C
    .equ  CRM_SPCTL1,    0x10             /* bit 15 = LF, System PLL lock flag */
    .equ  CRM_PCDR,      0x20
    .equ  SYS_FMCR,      0x0021B808       /* Function Multiplexing Control */
    .equ  SYS_GPCR,      0x0021B80C       /* Global Peripheral Control */
    .equ  EIM_CS0U,      0x00220000
    .equ  EIM_CS0L,      0x00220004       /* Chip Select 0 Lower (CS0U left at reset value 0x3E00) */
    .equ  SDRAMC_SDCTL0, 0x00221000
    .equ  SDRAM_BASE,    0x08000000
    .equ  SDRAM_MODE_ADDR, 0x08119800     /* address bus carries the SDRAM mode register value */
    .equ  SDRAM_TEST_TOP,  0x087FFFFC     /* last word of 8 MB */
    .equ  GPT1_TCTL,     0x00202000
    .equ  GPT1_TSTAT,    0x00202014
    .equ  AITC_INTENABLEH, 0x00223010
    .equ  AITC_INTENABLEL, 0x00223014

/* ---- values (see the design note for provenance) ---- */
    .equ  VAL_GPCR,      0x00000FFF       /* max pad drive strength, gating bits */
    .equ  VAL_CSCR,      0x47000003       /* USB_DIV=1, SD_CNT=3, PRESC=0, BCLK_DIV=0, MPEN=SPEN=1 */
    .equ  VAL_PLL0,      0x0BB02227       /* PD=2 MFD=944 MFI=8 MFN=551 -> 96.0 MHz (MPCTL0 and SPCTL0) */
    .equ  VAL_PCDR,      0x00000015       /* PERCLK1 /6 (16 MHz), PERCLK2 /2 (48 MHz), PERCLK3 /1 */
    .equ  CSCR_SPLL_RESTART, (1 << 22)
    .equ  CSCR_MPLL_RESTART, (1 << 21)
    .equ  VAL_FMCR,      0x00000001       /* SDCS1_SEL=0 (pin is CS3), SDCS0_SEL=1 */
    .equ  VAL_CS0U,      0x00000700       /* stock bootloader's value; the reset value 0x3E00 is 62 wait states */
    .equ  VAL_CS0L_RW,   0x00000C01       /* EBC=1 DSZ=100 (16 bit on D[31:16]) WP=0 CSEN=1 */
    .equ  VAL_CS0L_WP,   0x00000C11       /* same with WP=1: what the stock bootloader leaves */
    .equ  VAL_SD_PRE,    0x91090300
    .equ  VAL_SD_REF,    0xA1090300
    .equ  VAL_SD_MODE,   0xB1090300
    .equ  VAL_SD_NORMAL, 0x81098300

/* Set to 1 to leave CS0 write-protected after init (the flash driver then has to clear WP, see
 * Target_BlockStorage_Intel28F.c). 1 matches the stock bootloader (WP set) and makes stray writes to VA 0 (flash mirror) harmless. */
#ifndef COLD_CS0_WRITE_PROTECT
#define COLD_CS0_WRITE_PROTECT 1
#endif
/* 1 (default) runs the SDRAM init before the clock change, the order of the original Meridian_prestackinit.s and
 * BootstrapCode_Clocks. Set 0 for clocks first (SDRAM never sees a clock change; unproven deviation). */
#ifndef COLD_SDRAM_BEFORE_CLOCKS
#define COLD_SDRAM_BEFORE_CLOCKS 1
#endif
/* Set to 1 to skip the SDRAM command sequence (RAM bench test: the code and the stack live in the SDRAM
 * that the stock bootloader already set up, so re-running the init would destroy them). */
#ifndef COLD_SKIP_SDRAM
#define COLD_SKIP_SDRAM 0
#endif
/* Set to 1 to program the PLL registers but skip the PLL restart and lock wait (RAM bench test: restarting the
 * PLLs stops HCLK for a moment, which corrupts the SDRAM that the test code is running from). */
#ifndef COLD_SKIP_PLL_RESTART
#define COLD_SKIP_PLL_RESTART 0
#endif
/* Set to 1 to branch to the nanoCLR reset entry (0x10020000) instead of calling main(). */
#ifndef COLD_JUMP_TO_CLR
#define COLD_JUMP_TO_CLR 0
#endif

    /* original delay_200, as a macro: no stack exists yet, so no nested calls. Clobbers r3. */
    .macro DELAY200
    ldr   r3, =200
    1:  subs  r3, r3, #1
    bne   1b
    .endm

    .arm
    .section .vectors, "ax"
    .global _vectors
_vectors:
    b     _start                    /* reset */
    ldr   pc, =vUndef               /* undefined instruction */
    ldr   pc, =vSwiVia              /* SWI (FreeRTOS yield), through the RAM pointer table */
    ldr   pc, =vPrefetch            /* prefetch abort */
    ldr   pc, =vData                /* data abort */
    nop                             /* reserved */
    ldr   pc, =vIrqVia              /* IRQ, through the RAM pointer table */
    ldr   pc, =vFiq                 /* FIQ */

/* The flash vector table cannot be rewritten by a later image (VA 0 is the flash mirror with the MMU off), so IRQ and SWI
 * go through pointers in SDRAM at VEC_TABLE + vector offset. The bootloader fills them with its own handlers; nanoCLR's
 * start.S overwrites them. Register-neutral: only the stack is used (sp_irq and sp_svc are set before interrupts run).
 * Abort and undefined vectors stay direct (no stack guaranteed). */
    .equ  VEC_TABLE, 0x08700100
    .macro VIA name, off
\name:
    sub   sp, sp, #4
    stmfd sp!, {r0}
    ldr   r0, =VEC_TABLE + \off
    ldr   r0, [r0]
    str   r0, [sp, #4]
    ldmfd sp!, {r0, pc}
    .endm
    VIA vSwiVia, 0x08
    VIA vIrqVia, 0x18
    .ltorg

    .section .text.start, "ax"
    .global _start
_start:
    msr   cpsr_c, #0xD3             /* SVC mode, IRQ and FIQ masked */

    /* CP15: MMU, alignment check, D-cache, I-cache and high vectors off; flush caches and TLB.
     * (Reset state already is "off"; this makes a warm start from a debugger or WDOG reset equal.) */
    mrc   p15, 0, r0, c1, c0, 0
    ldr   r1, =0x3007               /* V, I, C, A, M */
    bic   r0, r0, r1
    mcr   p15, 0, r0, c1, c0, 0
    mov   r0, #0
    mcr   p15, 0, r0, c7, c7, 0     /* invalidate I and D cache */
    mcr   p15, 0, r0, c7, c10, 4    /* drain write buffer */
    mcr   p15, 0, r0, c8, c7, 0     /* invalidate TLBs */

    /* Quiesce what a previous image may have left running (same as start.S). */
    mov   r0, #0
    ldr   r1, =GPT1_TCTL
    str   r0, [r1]
    ldr   r1, =GPT1_TSTAT
    str   r0, [r1]
    ldr   r1, =AITC_INTENABLEH
    str   r0, [r1]
    ldr   r1, =AITC_INTENABLEL
    str   r0, [r1]

#if COLD_SDRAM_BEFORE_CLOCKS
    bl    cold_sdram                /* leaf, uses only r0-r5 and lr */
#endif

    /* ---------------- clocks: both PLLs 96 MHz ---------------- */
    ldr   r4, =CRM_BASE
    ldr   r0, =SYS_GPCR
    ldr   r1, =VAL_GPCR
    str   r1, [r0]
    DELAY200                        /* original: delay after GPCR, before CSCR */

    /* Warm start (debugger run, WDOG reset): when both PLLs already hold the target values and the System PLL is
     * locked, leave the clocks alone. A restart stops HCLK for a moment, which is only wanted after a power-on reset. */
    ldr   r2, =VAL_PLL0
    ldr   r1, [r4, #CRM_MPCTL0]
    cmp   r1, r2
    ldreq r1, [r4, #CRM_SPCTL0]
    cmpeq r1, r2
    ldreq r1, [r4, #CRM_CSCR]
    biceq r1, r1, #(CSCR_SPLL_RESTART | CSCR_MPLL_RESTART)
    ldreq r2, =VAL_CSCR
    cmpeq r1, r2
    ldreq r1, [r4, #CRM_SPCTL1]
    andeq r1, r1, #0x8000
    cmpeq r1, #0x8000
    beq   clocks_done

    ldr   r1, =VAL_CSCR             /* restart bits clear while the dividers are programmed */
    str   r1, [r4, #CRM_CSCR]
    ldr   r1, =VAL_PLL0
    str   r1, [r4, #CRM_MPCTL0]
    mov   r1, #0
    str   r1, [r4, #CRM_MPCTL1]     /* BRMO=0: first-order BRM (MFN/MFD is between 1/10 and 9/10) */
    ldr   r1, =VAL_PLL0
    str   r1, [r4, #CRM_SPCTL0]
    ldr   r1, =VAL_PCDR
    str   r1, [r4, #CRM_PCDR]

#if !COLD_SKIP_PLL_RESTART
    ldr   r1, =VAL_CSCR | CSCR_SPLL_RESTART | CSCR_MPLL_RESTART
    str   r1, [r4, #CRM_CSCR]       /* restart bits self-clear after 1-2 CLK32 cycles */

    /* wait for both restart bits to clear (bounded; ~60 us expected) */
    ldr   r2, =0x00100000
1:  ldr   r1, [r4, #CRM_CSCR]
    tst   r1, #(CSCR_SPLL_RESTART | CSCR_MPLL_RESTART)
    beq   2f
    subs  r2, r2, #1
    bne   1b
    b     boot_fail                 /* PLL restart never completed */
2:  /* wait for the System PLL lock flag */
    ldr   r2, =0x00100000
3:  ldr   r1, [r4, #CRM_SPCTL1]
    tst   r1, #0x8000
    bne   4f
    subs  r2, r2, #1
    bne   3b
    b     boot_fail                 /* System PLL did not lock */
4:  ldr   r2, =0x1000               /* settle: let the dividers and HCLK stabilise */
5:  subs  r2, r2, #1
    bne   5b
#endif
clocks_done:

    /* ---------------- EIM: chip select 0 (boot flash) and CS3 pin mux ---------------- */
    ldr   r0, =SYS_FMCR
    ldr   r1, =VAL_FMCR
    str   r1, [r0]
    ldr   r0, =EIM_CS0U
    ldr   r1, =VAL_CS0U
    str   r1, [r0]
    ldr   r0, =EIM_CS0L
#if COLD_CS0_WRITE_PROTECT
    ldr   r1, =VAL_CS0L_WP
#else
    ldr   r1, =VAL_CS0L_RW
#endif
    str   r1, [r0]

#if !COLD_SDRAM_BEFORE_CLOCKS
    bl    cold_sdram
#endif

    /* ---------------- SDRAM sanity: two words, one at each end ---------------- */
    ldr   r0, =SDRAM_BASE
    ldr   r1, =SDRAM_TEST_TOP
    ldr   r2, =0xA5C3965A
    ldr   r3, =0x5A3C69A5
    str   r2, [r0]
    str   r3, [r1]
    ldr   r4, [r0]
    ldr   r5, [r1]
    cmp   r4, r2
    bne   boot_fail
    cmp   r5, r3
    bne   boot_fail

    /* ---------------- interrupt pointer table: default to this image's own handlers ---------------- */
    ldr   r0, =VEC_TABLE
    ldr   r1, =vPortYieldProcessor
    str   r1, [r0, #0x08]
    ldr   r1, =vPortIrqEntry
    str   r1, [r0, #0x18]

    /* ---------------- stacks (SDRAM, from the linker script) ---------------- */
    msr   cpsr_c, #0xD2             /* IRQ mode */
    ldr   sp, =_irq_stack_top
    msr   cpsr_c, #0xD3             /* SVC mode (FreeRTOS starts the first task from here) */
    ldr   sp, =_svc_stack_top
    msr   cpsr_c, #0xDF             /* System mode, stays here */
    ldr   sp, =_stack_top

    /* ---------------- .data: flash -> SDRAM ---------------- */
    ldr   r0, =_sidata
    ldr   r1, =_sdata
    ldr   r2, =_edata
    cmp   r0, r1
    beq   7f
6:  cmp   r1, r2
    ldrcc r3, [r0], #4
    strcc r3, [r1], #4
    bcc   6b
7:
    /* ---------------- .bss ---------------- */
    ldr   r0, =__bss_start
    ldr   r1, =__bss_end
    mov   r2, #0
8:  cmp   r0, r1
    strcc r2, [r0], #4
    bcc   8b

    /* ---------------- hand over ---------------- */
#if COLD_JUMP_TO_CLR
    ldr   pc, =0x10020000           /* nanoCLR vector 0; see the design note about its vector copy */
#else
    bl    main
#endif
boot_fail:
    b     boot_fail                 /* park: inspect PC and r0-r5 over JTAG */

/* SDRAM controller bring-up (RM 19.5, 19.7). Leaf routine, register only. Clobbers r0-r5. */
cold_sdram:
#if COLD_SKIP_SDRAM
    bx    lr
#endif
    /* Sequence copied from the original Meridian_prestackinit.s (NETMF 4.3.1 PK), command for command:
     * controller reset, precharge, 8 auto-refresh, mode register set (value on the address bus), normal mode,
     * with delay_200 (200 loops) after each step. */
    ldr   r4, =SDRAMC_SDCTL0
    ldr   r5, =SDRAM_BASE
    ldr   r0, =0x80000000           /* SDRST: reset the SDRAM controller (SDCTL0 + 0x18) */
    str   r0, [r4, #0x18]
    DELAY200
    ldr   r0, =VAL_SD_PRE           /* precharge all, then one read to issue it */
    str   r0, [r4]
    ldr   r0, [r5]
    DELAY200
    ldr   r0, =VAL_SD_REF           /* eight auto-refresh cycles, one read each */
    str   r0, [r4]
    mov   r1, #8
10: ldr   r0, [r5]
    subs  r1, r1, #1
    bne   10b
    DELAY200
    ldr   r0, =VAL_SD_MODE          /* load mode register: value is carried on the address bus, data ignored */
    str   r0, [r4]
    ldr   r1, =SDRAM_MODE_ADDR
    mvn   r0, #0                    /* the original writes 0xFFFFFFFF */
    str   r0, [r1]
    DELAY200
    ldr   r0, =VAL_SD_NORMAL        /* normal operation, refresh enabled */
    str   r0, [r4]
    ldr   r0, [r5]
    DELAY200
    ldr   r2, =0x400                /* extra settle (not in the original) before the first real access */
11: subs  r2, r2, #1
    bne   11b
    bx    lr

/* Exception stubs. A real RTOS image provides vPortYieldProcessor and vPortIrqEntry (port/portISR.S),
 * the strong definitions override the weak aliases below. */
    .weak vPortYieldProcessor
    .weak vPortIrqEntry
    .set  vPortYieldProcessor, vFault
    .set  vPortIrqEntry, vFault
    .set  vUndef, vFault
    .set  vPrefetch, vFault
    .set  vData, vFault
    .set  vFiq, vFault
vFault:
    b     vFault
    .ltorg
