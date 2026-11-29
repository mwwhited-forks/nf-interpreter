#
# Copyright (c) .NET Foundation and Contributors
# See LICENSE file in the project root for full license information.
#

include(binutils.common)
include(binutils.FreeRTOS)

# board HAL layer: must be added before nf_setup_target_build consumes its source lists
add_subdirectory(_nanoCLR)

nf_setup_target_build(
    HAS_NANOBOOTER

    BOOTER_LINKER_FILE
        IMXS

    CLR_LINKER_FILE
        IMXS

    BOOTER_EXTRA_COMPILE_DEFINITIONS
        CPU_MC9328MXS

    CLR_EXTRA_COMPILE_DEFINITIONS
        CPU_MC9328MXS
        NETMICRO_RAM_DEPLOY # bench build: SDRAM-resident image with RAM-backed deployment storage
)

