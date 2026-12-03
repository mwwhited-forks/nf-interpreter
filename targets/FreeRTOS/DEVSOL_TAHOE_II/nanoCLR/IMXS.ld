/* NetMicro, MIT licence. Tahoe-II nanoCLR linker script, flash-resident (placeholder layout, see docs). */
MEMORY {
  FLASH (rx)  : ORIGIN = 0x10020000, LENGTH = 0x000C0000
  RAM   (rwx) : ORIGIN = 0x08000000, LENGTH = 0x00700000
  BOOTCLPBRD (rwx) : ORIGIN = 0x087FF000, LENGTH = 0x100
}
ENTRY(_start)
SECTIONS {
  .boot_clipboard_section (NOLOAD) : { KEEP(*(.boot_clipboard*)) } > BOOTCLPBRD
  .text : { KEEP(*(.vectors)) *(.text.start) *(.text*) *(.rodata*) *(.glue_7*) *(.vfp11_veneer) . = ALIGN(4); } > FLASH
  .ARM.exidx : { *(.ARM.exidx*) } > FLASH
  _sidata = LOADADDR(.data);
  .data : { _sdata = .; *(.data*) *(.ramfunc*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end = .; end = .;
  __nanoConfig_start__ = 0x103F0000; __nanoConfig_end__ = 0x10400000; } > RAM
  .stacks (NOLOAD) : { . = ALIGN(8); . += 0x1000; _irq_stack_top = .; . += 0x1000; _svc_stack_top = .; . += 0x4000; _stack_top = .; } > RAM
  .mmutable (NOLOAD) : { . = ALIGN(16384); __mmu_table = .; . += 16384; } > RAM
  .clrheap (NOLOAD) : { . = ALIGN(8); __clr_heap_start__ = .; . = ORIGIN(RAM) + LENGTH(RAM); __clr_heap_end__ = .; } > RAM
  _end = .; end = .;
  __nanoConfig_start__ = 0x103F0000; __nanoConfig_end__ = 0x10400000;
}
