//
// NetMicro, MIT licence. Original work.
// SDRAM-backed block storage for bench testing: a managed application can be deployed over the wire
// protocol and run without any flash write. Contents are lost at reset. Enabled with NETMICRO_RAM_DEPLOY.
//
#include <nanoHAL_Types.h>
#include <nanoPAL_BlockStorage.h>
#include <string.h>
#include "Target_BlockStorage_Ram.h"

#define RAM_BLOCK_SIZE  0x10000u
#define RAM_NUM_BLOCKS  32u
#define RAM_DEPLOY_LAST 29u // blocks 0..29 deployment, 30..31 config

static uint8_t s_store[RAM_NUM_BLOCKS * RAM_BLOCK_SIZE] __attribute__((aligned(8)));
static BlockRange s_ranges[2];
static BlockRegionInfo s_region;
static DeviceBlockInfo s_deviceInfo;
static bool s_initialised = false;

MEMORY_MAPPED_NOR_BLOCK_CONFIG Ram_BlockStorageConfig = {
    {
        {0, false},
        &s_deviceInfo,
    },
    {
        0,
        false,
        0,
        0,
        32,
        0, // base address, filled in at initialisation
        RAM_NUM_BLOCKS * RAM_BLOCK_SIZE,
        0,
        0,
        0,
    },
    0,
    0,
    0,
};

BlockStorageDevice Ram_BlockStorage;

static bool Ram_InitializeDevice(void *context)
{
    (void)context;
    if (s_initialised)
    {
        return true;
    }
    memset(s_store, 0xFF, sizeof(s_store));
    s_ranges[0].RangeType = BlockRange_BLOCKTYPE_DEPLOYMENT;
    s_ranges[0].StartBlock = 0;
    s_ranges[0].EndBlock = RAM_DEPLOY_LAST;
    s_ranges[1].RangeType = BlockRange_BLOCKTYPE_CONFIG;
    s_ranges[1].StartBlock = RAM_DEPLOY_LAST + 1;
    s_ranges[1].EndBlock = RAM_NUM_BLOCKS - 1;
    s_region.Attributes = 0;
    s_region.Start = (uint32_t)s_store;
    s_region.NumBlocks = RAM_NUM_BLOCKS;
    s_region.BytesPerBlock = RAM_BLOCK_SIZE;
    s_region.NumBlockRanges = 2;
    s_region.BlockRanges = s_ranges;
    s_deviceInfo.Attribute = MediaAttribute_SupportsXIP;
    s_deviceInfo.BytesPerSector = 2;
    s_deviceInfo.NumRegions = 1;
    s_deviceInfo.Regions = &s_region;
    Ram_BlockStorageConfig.Memory.BaseAddress = (uint32_t)s_store;
    s_initialised = true;
    return true;
}

static bool Ram_UninitializeDevice(void *context)
{
    (void)context;
    return true;
}

static DeviceBlockInfo *Ram_GetDeviceInfo(void *context)
{
    (void)context;
    return &s_deviceInfo;
}

static bool Ram_InRange(ByteAddress a, unsigned int n)
{
    uint32_t base = (uint32_t)s_store;
    return a >= base && (uint64_t)a + n <= (uint64_t)base + sizeof(s_store);
}

static bool Ram_Read(void *context, ByteAddress startAddress, unsigned int numBytes, unsigned char *buffer)
{
    (void)context;
    if (!Ram_InRange(startAddress, numBytes))
    {
        return false;
    }
    memcpy(buffer, (const void *)startAddress, numBytes);
    return true;
}

static bool Ram_Write(
    void *context,
    ByteAddress startAddress,
    unsigned int numBytes,
    unsigned char *buffer,
    bool readModifyWrite)
{
    (void)context;
    (void)readModifyWrite;
    if (!Ram_InRange(startAddress, numBytes))
    {
        return false;
    }
    uint8_t *dst = (uint8_t *)startAddress;
    for (unsigned int i = 0; i < numBytes; i++)
    {
        dst[i] &= buffer[i]; // NOR semantics: programming only clears bits
    }
    return true;
}

static bool Ram_IsBlockErased(void *context, ByteAddress blockStartAddress, unsigned int length)
{
    (void)context;
    const uint8_t *p = (const uint8_t *)blockStartAddress;
    for (unsigned int i = 0; i < length; i++)
    {
        if (p[i] != 0xFF)
        {
            return false;
        }
    }
    return true;
}

static bool Ram_EraseBlock(void *context, ByteAddress address)
{
    (void)context;
    uint32_t base = (uint32_t)s_store;
    if (!Ram_InRange(address, 1))
    {
        return false;
    }
    uint32_t blockStart = base + ((address - base) / RAM_BLOCK_SIZE) * RAM_BLOCK_SIZE;
    memset((void *)blockStart, 0xFF, RAM_BLOCK_SIZE);
    return true;
}

static void Ram_SetPowerState(void *context, unsigned int state)
{
    (void)context;
    (void)state;
}

IBlockStorageDevice Ram_BlockStorageInterface = {
    &Ram_InitializeDevice,
    &Ram_UninitializeDevice,
    &Ram_GetDeviceInfo,
    &Ram_Read,
    &Ram_Write,
    NULL,
    &Ram_IsBlockErased,
    &Ram_EraseBlock,
    &Ram_SetPowerState,
    NULL,
};
