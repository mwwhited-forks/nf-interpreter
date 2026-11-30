//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
#include <nanoHAL.h>

// CLR heap: remainder of the 128 KB SRAM after data, bss and stacks (see nanoCLR/AT91SAM7X.ld).
extern "C" unsigned char __clr_heap_start__[];
extern "C" unsigned char __clr_heap_end__[];

void HeapLocation(unsigned char *&baseAddress, unsigned int &sizeInBytes)
{
    NATIVE_PROFILE_PAL_HEAP();

    baseAddress = __clr_heap_start__;
    sizeInBytes = (unsigned int)(__clr_heap_end__ - __clr_heap_start__);
}
