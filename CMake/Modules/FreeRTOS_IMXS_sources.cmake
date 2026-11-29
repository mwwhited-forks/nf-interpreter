#
# Copyright (c) .NET Foundation and Contributors
# See LICENSE file in the project root for full license information.
#

include(FetchContent)
FetchContent_GetProperties(freertos)

list(APPEND FreeRTOS_INCLUDE_DIRS ${TARGET_BASE_LOCATION})
# the ARM920T FreeRTOS port ships with the target (no upstream port exists)
list(APPEND FreeRTOS_INCLUDE_DIRS ${TARGET_BASE_LOCATION}/port)

set(FreeRTOS_IMXS_SRC_FILE SRC_FILE-NOTFOUND)

find_file(FreeRTOS_IMXS_SRC_FILE heap_4.c
    PATHS ${freertos_SOURCE_DIR}/portable/MemMang
    CMAKE_FIND_ROOT_PATH_BOTH
)
list(APPEND FreeRTOS_SOURCES ${FreeRTOS_IMXS_SRC_FILE})

# port sources written for this target
list(APPEND FreeRTOS_SOURCES
    ${TARGET_BASE_LOCATION}/port/port.c
    ${TARGET_BASE_LOCATION}/port/portISR.S
)
