#
# Copyright (c) .NET Foundation and Contributors
# See LICENSE file in the project root for full license information.
#

# PAL source files 
list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_SOURCE_DIR}/src/PAL/BlockStorage/nanoPAL_BlockStorage.c")

# append nanoBooter source files
list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/main.c")
# TAHOE_COLD_START=ON: flash-resident cold start (vectors, clocks, EIM, SDRAM init, stacks, .data/.bss) instead of the
# SDRAM-bench start.S that relies on the stock bootloader having initialised the hardware. See
# docs/designs/tahoe-ii/bootloader-init.md. Default OFF: the cold start is untested on hardware.
option(TAHOE_COLD_START "Tahoe-II nanoBooter does its own clock/EIM/SDRAM init" OFF)
option(TAHOE_BOOT_CLR "nanoBooter chains to nanoCLR at 0x10020000 when an image is present" OFF)
# TAHOE_BOOT_LOG=ON: nanoBooter prints a banner and register dump on UART1 (COM1, DB9 J3, 115200). Default OFF so the
# shipped booter leaves UART1 untouched for applications and the debugger; bench work turns it on.
option(TAHOE_BOOT_LOG "nanoBooter writes a boot log to UART1" OFF)
# TAHOE_BOOT_WP=ON: when no valid nanoCLR image is present (or the host asks), the booter stays resident and serves the
# wire protocol over USB (COM23) and UART1, so the image can be written without JTAG.
option(TAHOE_BOOT_WP "nanoBooter serves the wire protocol (USB and UART) when it stays" OFF)
set(_boot_defs "")
if(TAHOE_BOOT_WP)
    list(APPEND _boot_defs NETMICRO_BOOT_WP)
endif()
if(TAHOE_BOOT_CLR)
    list(APPEND _boot_defs NETMICRO_BOOT_CLR)
endif()
if(TAHOE_BOOT_LOG)
    list(APPEND _boot_defs NETMICRO_BOOT_LOG)
endif()
if(_boot_defs)
    get_filename_component(_boot_main "${CMAKE_CURRENT_SOURCE_DIR}/main.c" ABSOLUTE)
    set_property(SOURCE "${_boot_main}" DIRECTORY "${CMAKE_SOURCE_DIR}/targets/FreeRTOS/DEVSOL_TAHOE_II" PROPERTY COMPILE_DEFINITIONS ${_boot_defs})
endif()
if(TAHOE_COLD_START)
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/coldstart.S")
    # RAM bench test switches (run the cold start from SDRAM without destroying the SDRAM it runs from)
    option(TAHOE_COLD_SKIP_SDRAM "cold start: skip the SDRAM command sequence" OFF)
    option(TAHOE_COLD_SKIP_PLL_RESTART "cold start: skip the PLL restart and lock wait" OFF)
    set(_cold_defs "")
    if(TAHOE_COLD_SKIP_SDRAM)
        list(APPEND _cold_defs COLD_SKIP_SDRAM=1)
    endif()
    if(TAHOE_COLD_SKIP_PLL_RESTART)
        list(APPEND _cold_defs COLD_SKIP_PLL_RESTART=1)
    endif()
    get_filename_component(_cold_src "${CMAKE_CURRENT_SOURCE_DIR}/../startup/coldstart.S" ABSOLUTE)
    set_property(SOURCE "${_cold_src}" DIRECTORY "${CMAKE_SOURCE_DIR}/targets/FreeRTOS/DEVSOL_TAHOE_II" PROPERTY COMPILE_DEFINITIONS ${_cold_defs})
else()
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/start.S")
endif()
list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/board_uart.c")
list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/hooks.c")
if(TAHOE_BOOT_WP)
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/board_usb.c")
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/WireProtocol_HAL_Interface.c")
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/watchdog.c")
    # stock booter command table and monitor commands (Ping answers as NanoBooter), shared with the NXP target
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../../NXP/_nanoBooter/WireProtocol_App_Interface.c")
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/WireProtocol_MonitorCommands.c")
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../Target_BlockStorage_Intel28F.c")
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/atomics.c")
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../_nanoCLR/targetHAL_Power.c")
endif()
list(APPEND TARGET_FREERTOS_NANOBOOTER_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/../startup")

# append include directory for debugger
list(APPEND TARGET_FREERTOS_NANOBOOTER_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/src/CLR/Debugger")

# make var global
set(NANOBOOTER_PROJECT_SOURCES ${NANOBOOTER_PROJECT_SOURCES} CACHE INTERNAL "make global")
set(TARGET_FREERTOS_NANOBOOTER_INCLUDE_DIRS ${TARGET_FREERTOS_NANOBOOTER_INCLUDE_DIRS} CACHE INTERNAL "make global")
