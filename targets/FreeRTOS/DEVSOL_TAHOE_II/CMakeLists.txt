#
# Copyright (c) .NET Foundation and Contributors
# See LICENSE file in the project root for full license information.
#

include(binutils.common)
include(binutils.FreeRTOS)

# board HAL layer: must be added before nf_setup_target_build consumes its source lists
add_subdirectory(_nanoCLR)

# NetMicro.Tahoe.Touch interop assembly (TSC2046 on the shared SPI1 bus), see _nanoCLR/NetMicro.Tahoe.Touch
set(API_NetMicro.Tahoe.Touch ON CACHE INTERNAL "NetMicro.Tahoe.Touch")

# lwIP sources (fetched like the NXP targets do) when System.Net is enabled
if(USE_NETWORKING_OPTION)
    nf_add_lwip_library()
endif()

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

