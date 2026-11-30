#
# Copyright (c) .NET Foundation and Contributors
# See LICENSE file in the project root for full license information.
#

include(FetchContent)
FetchContent_GetProperties(freertos)

list(APPEND FreeRTOS_INCLUDE_DIRS ${TARGET_BASE_LOCATION})

# The official FreeRTOS ARM7 port for the Atmel AT91SAM7 (portable/GCC/ARM7_AT91SAM7S, MIT licence,
# Amazon.com / Real Time Engineers Ltd headers kept). It is used unmodified from the FreeRTOS fetch.
set(FreeRTOS_ARM7_PORT_DIR ${freertos_SOURCE_DIR}/portable/GCC/ARM7_AT91SAM7S)
list(APPEND FreeRTOS_INCLUDE_DIRS ${FreeRTOS_ARM7_PORT_DIR})

set(FreeRTOS_AT91SAM7X_SRC_FILE SRC_FILE-NOTFOUND)

# heap_4 gives coalescing and a configTOTAL_HEAP_SIZE static array
find_file(FreeRTOS_AT91SAM7X_SRC_FILE heap_4.c
    PATHS ${freertos_SOURCE_DIR}/portable/MemMang
    CMAKE_FIND_ROOT_PATH_BOTH
)
list(APPEND FreeRTOS_SOURCES ${FreeRTOS_AT91SAM7X_SRC_FILE})

list(APPEND FreeRTOS_SOURCES
    ${FreeRTOS_ARM7_PORT_DIR}/port.c
    ${FreeRTOS_ARM7_PORT_DIR}/portISR.c
)

# portISR.c uses the ARM "interrupt" attribute and naked context switch code, so it must be built in ARM
# state (the rest of the image is Thumb). The old Atmel headers are not -Wextra clean.
set_source_files_properties(${FreeRTOS_ARM7_PORT_DIR}/portISR.c PROPERTIES COMPILE_FLAGS "-marm -fno-lto -Wno-error")
set_source_files_properties(${FreeRTOS_ARM7_PORT_DIR}/port.c PROPERTIES COMPILE_FLAGS "-Wno-error")
set_source_files_properties(${TARGET_BASE_LOCATION}/startup/atomics.c PROPERTIES COMPILE_FLAGS "-marm -fno-lto")
