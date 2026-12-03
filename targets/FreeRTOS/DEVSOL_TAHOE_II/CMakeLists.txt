#
# Copyright (c) .NET Foundation and Contributors
# See LICENSE file in the project root for full license information.
#

include(binutils.common)
include(binutils.FreeRTOS)

# The CLR's intrusive list code (CLR_RT_DblLinkedList::Head/Tail) is not strict-aliasing clean: at -O3 GCC 14 hoisted the
# list head and left CLR_RT_ObjectToEvent_Destination::DetachAll spinning forever on thread teardown.
string(APPEND CMAKE_C_FLAGS " -fno-strict-aliasing")
string(APPEND CMAKE_CXX_FLAGS " -fno-strict-aliasing")

# board HAL layer: must be added before nf_setup_target_build consumes its source lists
add_subdirectory(_nanoCLR)

# NetMicro.Tahoe.Display interop assembly (LCD drawing API), see _nanoCLR/NetMicro.Tahoe.Display
set(API_NetMicro.Tahoe.Display ON CACHE INTERNAL "NetMicro.Tahoe.Display")
# NetMicro.Tahoe.Touch interop assembly (TSC2046 on the shared SPI1 bus), see _nanoCLR/NetMicro.Tahoe.Touch
set(API_NetMicro.Tahoe.Touch ON CACHE INTERNAL "NetMicro.Tahoe.Touch")

# lwIP sources (fetched like the NXP targets do) when System.Net is enabled
if(USE_NETWORKING_OPTION)
    nf_add_lwip_library()
endif()

# TAHOE_RAM_DEPLOY=ON: deployment/config in SDRAM (bench builds that must not touch flash). Default OFF: Intel 28F flash.
option(TAHOE_RAM_DEPLOY "Tahoe-II deployment storage in SDRAM instead of flash" OFF)
set(TAHOE_RAM_DEPLOY_DEF "")
if(TAHOE_RAM_DEPLOY)
    set(TAHOE_RAM_DEPLOY_DEF NETMICRO_RAM_DEPLOY)
endif()

# TAHOE_MMU=ON: nanoCLR enables the MMU (1 MB identity sections) and the data cache in start.S. SDRAM write-back, flash
# write-through, I/O uncached, flash driver commands through an uncached alias. See docs/designs (MMU and D-cache).
option(TAHOE_MMU "Tahoe-II nanoCLR runs with MMU and D-cache" OFF)
set(TAHOE_MMU_DEF "")
if(TAHOE_MMU)
    set(TAHOE_MMU_DEF NETMICRO_MMU)
endif()

# No HAS_NANOBOOTER: the booter in flash is the stock Device Solutions TinyBooter, not a nanoBooter, so the
# target must not advertise one (Capabilities, boot clipboard). Recovery stays the stock UART tool.
# TAHOE_NANOBOOTER=ON builds the flash-resident nanoBooter (with TAHOE_COLD_START) for the bootloader-init work.
# Default OFF: the shipped image must not advertise a nanoBooter while the stock TinyBooter is on the board.
option(TAHOE_NANOBOOTER "build nanoBooter (bootloader replacement bench work)" OFF)
if(TAHOE_NANOBOOTER)
nf_setup_target_build(
    HAS_NANOBOOTER

    BOOTER_LINKER_FILE
        IMXS

    BOOTER_EXTRA_COMPILE_DEFINITIONS
        CPU_MC9328MXS

    CLR_LINKER_FILE
        IMXS

    CLR_EXTRA_COMPILE_DEFINITIONS
        CPU_MC9328MXS
        NETMICRO_DISCOVERY_AFTER_LOAD
        ${TAHOE_RAM_DEPLOY_DEF}
        ${TAHOE_MMU_DEF}
        # NETMICRO_HARD_CLR_REBOOT
)
else()
nf_setup_target_build(
    CLR_LINKER_FILE
        IMXS

    CLR_EXTRA_COMPILE_DEFINITIONS
        CPU_MC9328MXS
        NETMICRO_DISCOVERY_AFTER_LOAD
        ${TAHOE_RAM_DEPLOY_DEF}
        ${TAHOE_MMU_DEF}
        # NETMICRO_HARD_CLR_REBOOT
)
endif()

