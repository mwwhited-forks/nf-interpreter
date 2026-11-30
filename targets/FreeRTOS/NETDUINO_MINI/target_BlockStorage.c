//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
#include <nanoPAL_BlockStorage.h>
#include "Target_BlockStorage_AT91.h"

// Layout is defined in Target_BlockStorage_AT91.c.
void BlockStorage_AddDevices()
{
    BlockStorageList_AddDevice(
        (BlockStorageDevice *)&Device_BlockStorage,
        &AT91Flash_BlockStorageInterface,
        &Device_BlockStorageConfig,
        false);
}
