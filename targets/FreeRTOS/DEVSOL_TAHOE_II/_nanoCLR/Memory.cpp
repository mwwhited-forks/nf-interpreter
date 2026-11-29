//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
#include <nanoHAL.h>

// CLR heap: top part of the 8 MB SDRAM (see nanoCLR/IMXS.ld, region CLR_HEAP).
extern "C" unsigned char __clr_heap_start__[];
extern "C" unsigned char __clr_heap_end__[];

void HeapLocation(unsigned char *&baseAddress, unsigned int &sizeInBytes)
{
    NATIVE_PROFILE_PAL_HEAP();

    baseAddress = __clr_heap_start__;
    sizeInBytes = (unsigned int)(__clr_heap_end__ - __clr_heap_start__);
}
