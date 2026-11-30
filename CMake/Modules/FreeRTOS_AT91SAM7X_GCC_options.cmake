#
# Copyright (c) .NET Foundation and Contributors
# See LICENSE file in the project root for full license information.
#

# Series AT91SAM7X: Atmel AT91SAM7X (AT91SAM7X512), ARM7TDMI, ARMv4T, no FPU.
# Code is built as Thumb (-mthumb -mthumb-interwork) for size; files that need ARM state set -marm per source.

# need to specify this for assembler
set(CMAKE_ASM_FLAGS " -mcpu=arm7tdmi -mthumb-interwork -x assembler-with-cpp" CACHE INTERNAL "asm compiler flags")

# need to specify linker flags here
set(CMAKE_EXE_LINKER_FLAGS " -Wl,--gc-sections -Wl,--no-wchar-size-warning -Wl,--no-warn-rwx-segments -mthumb -mthumb-interwork -mcpu=arm7tdmi -mabi=aapcs -nostartfiles " CACHE INTERNAL "executable linker flags")

# TARGET parameter to set the target that's setting them for
# optional EXTRA_COMPILE_OPTIONS with compile options to be added
macro(nf_set_compile_options)

    # parse arguments
    cmake_parse_arguments(NFSCO "" "TARGET" "EXTRA_COMPILE_OPTIONS" ${ARGN})

    if(NOT NFSCO_TARGET OR "${NFSCO_TARGET}" STREQUAL "")
        message(FATAL_ERROR "Need to set TARGET argument when calling nf_set_compile_options()")
    endif()

    target_compile_options(${NFSCO_TARGET} PUBLIC ${NFSCO_EXTRA_COMPILE_OPTIONS} -mthumb -mthumb-interwork -mcpu=arm7tdmi -mabi=aapcs -nostdlib -Wall -Wextra -Wno-unused-parameter -Werror -ffunction-sections -fshort-wchar -fdata-sections -fno-builtin -fno-common -fomit-frame-pointer -fdollars-in-identifiers -fno-exceptions $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti> -fno-unroll-loops -frounding-math -fsignaling-nans -ffloat-store -fno-math-errno -fcheck-new )

    # no FPU on ARM7TDMI; software floating point
    target_compile_definitions(${NFSCO_TARGET} PUBLIC -DPLATFORM_ARM -DPLATFORM_ARMV4T -DTHUMB_INTERWORK -DUSE_FPU=FALSE)

endmacro()

# TARGET parameter to set the target that's setting them for
# optional EXTRA_LINK_FLAGS with link flags to be added
macro(nf_set_link_options)

    # parse arguments
    cmake_parse_arguments(NFSLO "" "TARGET;EXTRA_LINK_FLAGS" "" ${ARGN})

    if(NOT NFSLO_TARGET OR "${NFSLO_TARGET}" STREQUAL "")
        message(FATAL_ERROR "Need to set TARGET argument when calling nf_set_link_options()")
    endif()

    # set optimization linker flags for RELEASE and MinSizeRel
    if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
        set_property(TARGET ${NFSLO_TARGET} APPEND_STRING PROPERTY LINK_FLAGS " -Os -flto -fuse-linker-plugin ")
    endif()

    # request specs from newlib nano
    set_property(TARGET ${NFSLO_TARGET} APPEND_STRING PROPERTY LINK_FLAGS " --specs=nano.specs --specs=nosys.specs -Wl,--start-group -Xlinker --gc-sections -Wl,--end-group -Xlinker --sort-section=alignment -Xlinker -print-memory-usage -Wl,-Map=${CMAKE_BINARY_DIR}/${NFSLO_TARGET}.map")

    # LTO: libgcc helpers first referenced by the LTRANS code are not rescanned (libgcc is linked last, ARMv4T Thumb-1).
    set_property(TARGET ${NFSLO_TARGET} APPEND_STRING PROPERTY LINK_FLAGS "  -Wl,-u,__aeabi_d2f -Wl,-u,__aeabi_d2iz -Wl,-u,__aeabi_d2lz -Wl,-u,__aeabi_d2uiz -Wl,-u,__aeabi_fadd -Wl,-u,__aeabi_fsub -Wl,-u,__aeabi_lasr -Wl,-u,__aeabi_ldivmod -Wl,-u,__aeabi_llsl -Wl,-u,__aeabi_llsr -Wl,-u,__aeabi_uldivmod -Wl,-u,__gnu_thumb1_case_si -Wl,-u,__gnu_thumb1_case_uhi -Wl,-u,__gnu_thumb1_case_uqi -Wl,-u,__gnu_thumb1_case_sqi -Wl,-u,__gnu_thumb1_case_shi ")

    # include libraries in build
    nf_include_libraries_in_build(${NFSLO_TARGET})

    # set extra linker flags
    set_property(TARGET ${NFSLO_TARGET} APPEND_STRING PROPERTY LINK_FLAGS " ${NFSLO_EXTRA_LINK_FLAGS} ")

    # set optimization flags
    nf_set_optimization_options(${NFSLO_TARGET})

endmacro()
