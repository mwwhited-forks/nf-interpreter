//
// Copyright (c) NetMicro contributors. MIT licence.
// Tahoe-II nanoBooter monitor commands: memory access through the Intel 28F320C3 block storage driver, and Reboot.
// Same shape as the stock NXP booter file (targets/FreeRTOS/NXP/_nanoBooter), with the flash driver swapped.
//
#include <nanoHAL_v2.h>
#include <WireProtocol.h>
#include <Debugger.h>
#include <WireProtocol_MonitorCommands.h>
#include <target_board.h>
#include "Target_BlockStorage_Intel28F.h"

bool Intel28F_Write(void *context, ByteAddress startAddress, unsigned int numBytes, unsigned char *buffer, bool readModifyWrite);
bool Intel28F_EraseBlock(void *context, ByteAddress address);

int AccessMemory(uint32_t location, uint32_t lengthInBytes, uint8_t *buffer, int32_t mode, uint32_t *errorCode)
{
    *errorCode = AccessMemoryErrorCode_NoError;

    switch (mode)
    {
        case AccessMemory_Write:
            return Intel28F_Write(NULL, location, lengthInBytes, buffer, false);

        case AccessMemory_Erase:
            return Intel28F_EraseBlock(NULL, location);

        case AccessMemory_Check:
            *(unsigned int *)buffer = SUPPORT_ComputeCRC((uint32_t *)location, lengthInBytes, 0);
            return true;

        case AccessMemory_Read:
        default:
            return false;
    }
}

int Monitor_Reboot(WP_Message *message)
{
    WP_ReplyToCommand(message, true, false, NULL, 0);
    // Give the reply time to leave, then reset through the watchdog (same sequence as CPU_Reset in the nanoCLR).
    for (volatile uint32_t i = 0; i < 2000000; i++)
    {
    }
    CPU_Reset();
    return true;
}

// The booter has no configuration block store; QueryConfiguration/UpdateConfiguration answer "not supported".
#include <nanoHAL_ConfigurationManager.h>
bool ConfigurationManager_GetConfigurationBlock(void *b, DeviceConfigurationOption c, uint32_t i)
{
    (void)b;
    (void)c;
    (void)i;
    return false;
}

bool ConfigurationManager_StoreConfigurationBlock(
    void *b,
    DeviceConfigurationOption c,
    uint32_t i,
    uint32_t size,
    uint32_t offset,
    bool done)
{
    (void)b;
    (void)c;
    (void)i;
    (void)size;
    (void)offset;
    (void)done;
    return false;
}
