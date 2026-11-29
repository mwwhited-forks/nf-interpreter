//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//

#include <nanoPAL_BlockStorage.h>

// TODO: Intel 28F320C3 CFI driver (Target_BlockStorage_Intel28F.c). Layout below mirrors the stock firmware 4.x map:
//   0x10000000  2 x 64 KB   bootstrap (nanoBooter)
//   0x10020000  1536 KB     code (nanoCLR)
//   0x101A0000  2240 KB     deployment
//   0x103D0000  2 x 64 KB   storage A/B
//   0x103F0000  64 KB       configuration
// (the 28F320C3 bottom/top boot parameter blocks (8 KB) are not modelled yet; to be read from CFI.)
extern struct BlockStorageDevice Device_BlockStorage;
extern struct MEMORY_MAPPED_NOR_BLOCK_CONFIG Device_BlockStorageConfig;
extern IBlockStorageDevice Intel28F_BlockStorageInterface;

void BlockStorage_AddDevices()
{
    BlockStorageList_AddDevice(
        (BlockStorageDevice *)&Device_BlockStorage,
        &Intel28F_BlockStorageInterface,
        &Device_BlockStorageConfig,
        false);
}
