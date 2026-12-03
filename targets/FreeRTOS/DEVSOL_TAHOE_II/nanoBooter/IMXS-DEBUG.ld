/* NetMicro, MIT licence. Tahoe-II nanoCLR linker script, SDRAM-resident for JTAG loading.
 * Vector table at 0x08700000, which CPU address 0 maps to under the stock MMU. */
MEMORY {
  VEC (rx)  : ORIGIN = 0x08700000, LENGTH = 0x00000100
  RAM (rwx) : ORIGIN = 0x08000000, LENGTH = 0x00700000
  BOOTCLPBRD (rwx) : ORIGIN = 0x087FF000, LENGTH = 0x100
}
ENTRY(_start)
SECTIONS {
  .boot_clipboard_section (NOLOAD) : { KEEP(*(.boot_clipboard*)) } > BOOTCLPBRD
  .vectors : { KEEP(*(.vectors)) } > VEC
  .text : { *(.text.start) *(.text*) *(.rodata*) *(.glue_7*) *(.vfp11_veneer) . = ALIGN(4); } > RAM
  .ARM.exidx : { *(.ARM.exidx*) } > RAM
  _sidata = .;
  .data : { _sdata = .; *(.data*) *(.ramfunc*) . = ALIGN(4); _edata = .; } > RAM
  .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end = .; end = .;
  __nanoConfig_start__ = 0x103F0000; __nanoConfig_end__ = 0x10400000; } > RAM
  .stacks (NOLOAD) : { . = ALIGN(8); . += 0x1000; _irq_stack_top = .; . += 0x1000; _svc_stack_top = .; . += 0x4000; _stack_top = .; } > RAM
  .clrheap (NOLOAD) : { . = ALIGN(8); __clr_heap_start__ = .; . = ORIGIN(RAM) + LENGTH(RAM); __clr_heap_end__ = .; } > RAM
  _end = .; end = .;
  __nanoConfig_start__ = 0x103F0000; __nanoConfig_end__ = 0x10400000;
}
