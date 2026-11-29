//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
#include <nanoPAL_BlockStorage.h>
#include "Target_BlockStorage_Intel28F.h"
#include "Target_BlockStorage_Ram.h"

// Layout (stock 4.x map) is defined in Target_BlockStorage_Intel28F.c.
void BlockStorage_AddDevices()
{
#ifdef NETMICRO_RAM_DEPLOY
    // bench build: deployment/config live in SDRAM, flash is not touched
    BlockStorageList_AddDevice((BlockStorageDevice *)&Ram_BlockStorage, &Ram_BlockStorageInterface, &Ram_BlockStorageConfig, false);
#else
    BlockStorageList_AddDevice(
        (BlockStorageDevice *)&Device_BlockStorage,
        &Intel28F_BlockStorageInterface,
        &Device_BlockStorageConfig,
        false);
#endif
}
