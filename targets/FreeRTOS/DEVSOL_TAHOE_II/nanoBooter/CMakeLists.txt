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
if(TAHOE_COLD_START)
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/coldstart.S")
else()
    list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/start.S")
endif()
list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/board_uart.c")
list(APPEND NANOBOOTER_PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../startup/hooks.c")
list(APPEND TARGET_FREERTOS_NANOBOOTER_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/../startup")

# append include directory for debugger
list(APPEND TARGET_FREERTOS_NANOBOOTER_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/src/CLR/Debugger")

# make var global
set(NANOBOOTER_PROJECT_SOURCES ${NANOBOOTER_PROJECT_SOURCES} CACHE INTERNAL "make global")
set(TARGET_FREERTOS_NANOBOOTER_INCLUDE_DIRS ${TARGET_FREERTOS_NANOBOOTER_INCLUDE_DIRS} CACHE INTERNAL "make global")
