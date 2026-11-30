/* NetMicro, MIT licence. Netduino Mini (AT91SAM7X512) nanoCLR linker script.
 *
 * Flash (512 KB) is at 0x00100000 and is aliased to 0x00000000 after a reset. The image is linked at 0x00100000
 * and runs in place. After the startup code remaps SRAM to 0x00000000 (MC_RCR), the exception vectors are the
 * first 0x40 bytes of SRAM.
 *
 * SRAM (128 KB) is at 0x00200000:
 *   0x200000  vector copy (0x40, NOLOAD, filled by start.S)
 *   .data     initialised data (load address in flash), then .bss, then the stacks
 *   remainder is the managed (CLR) heap.
 *
 * Flash map (byte offsets from 0x00100000), see Target_BlockStorage_AT91.c:
 *   0x000000-0x03FFFF  CODE (nanoCLR image)
 *   0x040000-0x07DFFF  DEPLOYMENT
 *   0x07E000-0x07FFFF  CONFIG (8 KB)
 */
MEMORY {
  FLASH (rx)  : ORIGIN = 0x00100000, LENGTH = 0x00040000
  RAM   (rwx) : ORIGIN = 0x00200000, LENGTH = 0x00020000
}
ENTRY(_start)

__irq_stack_size = 0x100;
__svc_stack_size = 0x100;
__sys_stack_size = 0x100;

SECTIONS {
  .text : {
    KEEP(*(.vectors))
    *(.text.start)
    *(.text .text.*)
    *(.rodata .rodata.*)
    *(.glue_7t) *(.glue_7)
    . = ALIGN(4);
  } > FLASH
  .ARM.exidx : { *(.ARM.exidx*) } > FLASH
  .ARM.extab : { *(.ARM.extab*) } > FLASH

  .vectors_ram (NOLOAD) : { . = ORIGIN(RAM) + 0x40; } > RAM

  _sidata = LOADADDR(.data);
  .data : {
    . = ALIGN(4);
    _sdata = .;
    *(.data .data.*)
    *(.ramfunc .ramfunc.*)
    . = ALIGN(4);
    _edata = .;
  } > RAM AT > FLASH

  .bss (NOLOAD) : {
    . = ALIGN(4);
    __bss_start = .;
    *(.bss .bss.*)
    *(COMMON)
    . = ALIGN(8);
    __bss_end = .;
  } > RAM

  .stacks (NOLOAD) : {
    . = ALIGN(8);
    __stacks_start = .;
    . += __irq_stack_size; _irq_stack_top = .;
    . += __svc_stack_size; _svc_stack_top = .;
    . += __sys_stack_size; _stack_top = .;
    __stacks_end = .;
  } > RAM

  .clrheap (NOLOAD) : {
    . = ALIGN(8);
    __clr_heap_start__ = .;
    . = ORIGIN(RAM) + LENGTH(RAM);
    __clr_heap_end__ = .;
  } > RAM

  end = __bss_end;
  _end = __bss_end;
  __nanoConfig_start__ = 0x0017E000;
  __nanoConfig_end__   = 0x00180000;
  /DISCARD/ : { *(.note*) *(.comment) }
}
