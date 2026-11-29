/* NetMicro, MIT licence. Tahoe-II nanoBooter linker script (placeholder layout, see docs). */
MEMORY {
  FLASH (rx)  : ORIGIN = 0x10000000, LENGTH = 0x00020000
  RAM   (rwx) : ORIGIN = 0x08000000, LENGTH = 0x00700000
}
ENTRY(_start)
SECTIONS {
  .text : { KEEP(*(.vectors)) *(.text.start) *(.text*) *(.rodata*) *(.glue_7*) *(.vfp11_veneer) . = ALIGN(4); } > FLASH
  .ARM.exidx : { *(.ARM.exidx*) } > FLASH
  _sidata = LOADADDR(.data);
  .data : { _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end = .; } > RAM
  .stacks (NOLOAD) : { . = ALIGN(8); . += 0x1000; _irq_stack_top = .; . += 0x1000; _svc_stack_top = .; . += 0x4000; _stack_top = .; } > RAM
  _end = .;
}
