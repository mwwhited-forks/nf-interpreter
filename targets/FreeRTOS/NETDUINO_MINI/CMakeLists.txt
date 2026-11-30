#
# Copyright (c) .NET Foundation and Contributors
# See LICENSE file in the project root for full license information.
#

include(binutils.common)
include(binutils.FreeRTOS)

# board HAL layer: must be added before nf_setup_target_build consumes its source lists
add_subdirectory(_nanoCLR)

# -DNETMICRO_MINI_FLASH_WRITE=ON compiles the EFC page-programming code (Target_BlockStorage_AT91.c). Off by default: nothing
# is flashed from a stock build (hardware-safety rules). Only for the emulator, which has no hardware to protect.
if(NETMICRO_MINI_FLASH_WRITE)
    set(MINI_FLASH_WRITE_DEFINE NETMICRO_MINI_FLASH_WRITE)
endif()

# no nanoBooter: the nanoCLR image is linked at the flash base and started directly from reset
nf_setup_target_build(
    CLR_LINKER_FILE
        AT91SAM7X

    CLR_EXTRA_COMPILE_DEFINITIONS
        CPU_AT91SAM7X512
        ${MINI_FLASH_WRITE_DEFINE}
)
