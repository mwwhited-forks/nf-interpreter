#
# NetMicro, MIT licence (original work). Interop module: NetMicro.Tahoe.Display (Tahoe-II LCD drawing API).
# Layout follows the other FindnanoFramework.* modules; the native sources live in the target folder.
#

# native code directory
set(BASE_PATH_FOR_THIS_MODULE ${TARGET_BASE_LOCATION}/_nanoCLR/NetMicro.Tahoe.Display)

# set include directories
list(APPEND NetMicro.Tahoe.Display_INCLUDE_DIRS ${CMAKE_SOURCE_DIR}/src/CLR/Core)
list(APPEND NetMicro.Tahoe.Display_INCLUDE_DIRS ${CMAKE_SOURCE_DIR}/src/CLR/Include)
list(APPEND NetMicro.Tahoe.Display_INCLUDE_DIRS ${CMAKE_SOURCE_DIR}/src/HAL/Include)
list(APPEND NetMicro.Tahoe.Display_INCLUDE_DIRS ${CMAKE_SOURCE_DIR}/src/PAL/Include)
list(APPEND NetMicro.Tahoe.Display_INCLUDE_DIRS ${BASE_PATH_FOR_THIS_MODULE})

# source files
set(NetMicro.Tahoe.Display_SRCS
    NetMicro_Tahoe_Display.cpp
    NetMicro_Tahoe_Display_NetMicro_Tahoe_Display_Display_mshl.cpp
    NetMicro_Tahoe_Display_NetMicro_Tahoe_Display_Display.cpp
)

foreach(SRC_FILE ${NetMicro.Tahoe.Display_SRCS})

    set(NetMicro.Tahoe.Display_SRC_FILE SRC_FILE-NOTFOUND)

    find_file(NetMicro.Tahoe.Display_SRC_FILE ${SRC_FILE}
        PATHS
            "${BASE_PATH_FOR_THIS_MODULE}"

        CMAKE_FIND_ROOT_PATH_BOTH
    )

    if (BUILD_VERBOSE)
        message("${SRC_FILE} >> ${NetMicro.Tahoe.Display_SRC_FILE}")
    endif()

    list(APPEND NetMicro.Tahoe.Display_SOURCES ${NetMicro.Tahoe.Display_SRC_FILE})

endforeach()

include(FindPackageHandleStandardArgs)

FIND_PACKAGE_HANDLE_STANDARD_ARGS(NetMicro.Tahoe.Display DEFAULT_MSG NetMicro.Tahoe.Display_INCLUDE_DIRS NetMicro.Tahoe.Display_SOURCES)
