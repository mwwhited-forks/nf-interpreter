#
# Copyright (c) .NET Foundation and Contributors
# See LICENSE file in the project root for full license information.
#

include(binutils.common)
include(binutils.FreeRTOS)

# board HAL layer: must be added before nf_setup_target_build consumes its source lists
add_subdirectory(_nanoCLR)

# no nanoBooter: the nanoCLR image is linked at the flash base and started directly from reset
nf_setup_target_build(
    CLR_LINKER_FILE
        AT91SAM7X

    CLR_EXTRA_COMPILE_DEFINITIONS
        CPU_AT91SAM7X512
)
