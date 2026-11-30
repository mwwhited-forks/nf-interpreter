//
// NetMicro, MIT licence. Original work.
// AT91SAM7X512 internal flash block storage (memory mapped at 0x00100000, two 256 KB banks, 256-byte pages).
//
// Geometry is fixed: 64 erase blocks of 8 KB (the config area is one block). The SAM7X flash has no block
// erase for the user area: a page write erases the page first, so an "erase block" is 32 page writes of 0xFF
// and a write is read-modify-write per page. Flash programming is OFF by default (hardware-safety rules:
// no flash write until the owner approves a write test; nothing is flashed from this build). Build with
// -DNETMICRO_MINI_FLASH_WRITE to enable the EFC code. That code is not exercised by the emulator (no EFC
// page model) and has not run on hardware.
//
// Logical map (byte offsets from 0x00100000), matching nanoCLR/AT91SAM7X.ld:
//   0x000000-0x03FFFF CODE, 0x040000-0x07DFFF DEPLOYMENT, 0x07E000-0x07FFFF CONFIG
//
#include <nanoHAL_Types.h>
#include <nanoPAL_BlockStorage.h>
#include <string.h>
#include "Target_BlockStorage_AT91.h"
#include "AT91_flash_driver.h"

#define FLASH_BASE       0x00100000u
#define FLASH_SIZE       0x00080000u
#define FLASH_BLOCK_SIZE 0x2000u
#define FLASH_NUM_BLOCKS (FLASH_SIZE / FLASH_BLOCK_SIZE)
#define FLASH_PAGE_SIZE  256u

typedef struct
{
    uint32_t firstBlock;
    uint32_t endBlock; // exclusive
    uint32_t type;
} LogicalArea;

static const LogicalArea s_areas[] = {
    {0, 32, BlockRange_BLOCKTYPE_CODE},
    {32, 63, BlockRange_BLOCKTYPE_DEPLOYMENT},
    {63, 64, BlockRange_BLOCKTYPE_CONFIG},
};
#define NUM_AREAS (sizeof(s_areas) / sizeof(s_areas[0]))

static BlockRange s_ranges[NUM_AREAS];
static BlockRegionInfo s_region;
static DeviceBlockInfo s_deviceInfo;
static bool s_initialised = false;

MEMORY_MAPPED_NOR_BLOCK_CONFIG Device_BlockStorageConfig = {
    {
        {0, false},
        &s_deviceInfo,
    },
    {
        0,          // chip select
        false,      // read only
        0,          // wait states
        0,          // release counts
        32,         // bit width
        FLASH_BASE, // base address
        FLASH_SIZE, // size in bytes
        0,
        0,
        0,
    },
    0,
    0,
    0,
};

BlockStorageDevice Device_BlockStorage;

#ifdef NETMICRO_MINI_FLASH_WRITE
#define R32(a)    (*(volatile uint32_t *)(a))
#define EFC0_BASE 0xFFFFFF60u
#define EFC1_BASE 0xFFFFFF70u
#define EFC_FCR   0x04u
#define EFC_FSR   0x08u
#define FSR_FRDY  (1u << 0)
#define FSR_LOCKE (1u << 2)
#define FSR_PROGE (1u << 3)
#define FCMD_WP   1u
#define FCMD_KEY  (0x5Au << 24)
#define BANK_SIZE 0x40000u

// Program one 256-byte page. Runs from SRAM with IRQs masked: the flash is not readable while it is written.
__attribute__((section(".ramfunc"), noinline, target("arm"))) static bool prvProgramPage(
    uint32_t pageAddr,
    const uint32_t *words)
{
    uint32_t cpsr, tmp;
    __asm volatile("mrs %0, cpsr\n\torr %1, %0, #0xC0\n\tmsr cpsr_c, %1" : "=r"(cpsr), "=r"(tmp)::"memory");
    uint32_t off = pageAddr - FLASH_BASE;
    uint32_t efc = (off >= BANK_SIZE) ? EFC1_BASE : EFC0_BASE;
    uint32_t page = (off % BANK_SIZE) / FLASH_PAGE_SIZE;
    volatile uint32_t *dst = (volatile uint32_t *)pageAddr;
    for (uint32_t i = 0; i < FLASH_PAGE_SIZE / 4; i++)
    {
        dst[i] = words[i];
    }
    R32(efc + EFC_FCR) = FCMD_KEY | (page << 8) | FCMD_WP;
    uint32_t sr;
    do
    {
        sr = R32(efc + EFC_FSR);
    } while (!(sr & FSR_FRDY));
    __asm volatile("msr cpsr_c, %0" ::"r"(cpsr) : "memory");
    return (sr & (FSR_PROGE | FSR_LOCKE)) == 0;
}
#endif

static bool prvInRange(ByteAddress a, unsigned int n)
{
    return a >= FLASH_BASE && (uint64_t)a + n <= (uint64_t)FLASH_BASE + FLASH_SIZE;
}

// ---- IBlockStorageDevice ----
static bool AT91Flash_InitializeDevice(void *context)
{
    (void)context;
    if (s_initialised)
    {
        return true;
    }
    for (uint32_t a = 0; a < NUM_AREAS; a++)
    {
        s_ranges[a].RangeType = s_areas[a].type;
        s_ranges[a].StartBlock = s_areas[a].firstBlock;
        s_ranges[a].EndBlock = s_areas[a].endBlock - 1;
    }
    s_region.Attributes = 0;
    s_region.Start = FLASH_BASE;
    s_region.NumBlocks = FLASH_NUM_BLOCKS;
    s_region.BytesPerBlock = FLASH_BLOCK_SIZE;
    s_region.NumBlockRanges = NUM_AREAS;
    s_region.BlockRanges = s_ranges;
    s_deviceInfo.Attribute = MediaAttribute_SupportsXIP;
    s_deviceInfo.BytesPerSector = 4;
    s_deviceInfo.NumRegions = 1;
    s_deviceInfo.Regions = &s_region;
    s_initialised = true;
    return true;
}

static bool AT91Flash_UninitializeDevice(void *context)
{
    (void)context;
    return true;
}

static DeviceBlockInfo *AT91Flash_GetDeviceInfo(void *context)
{
    (void)context;
    return &s_deviceInfo;
}

static bool AT91Flash_Read(void *context, ByteAddress startAddress, unsigned int numBytes, unsigned char *buffer)
{
    (void)context;
    if (!prvInRange(startAddress, numBytes))
    {
        return false;
    }
    memcpy(buffer, (const void *)startAddress, numBytes);
    return true;
}

bool AT91Flash_Write(
    void *context,
    ByteAddress startAddress,
    unsigned int numBytes,
    unsigned char *buffer,
    bool readModifyWrite)
{
    (void)context;
    (void)readModifyWrite;
#ifndef NETMICRO_MINI_FLASH_WRITE
    (void)startAddress;
    (void)numBytes;
    (void)buffer;
    return false; // flash writes disabled until the owner approves a write test
#else
    if (!prvInRange(startAddress, numBytes))
    {
        return false;
    }
    uint32_t page[FLASH_PAGE_SIZE / 4];
    uint32_t addr = startAddress;
    uint32_t end = startAddress + numBytes;
    while (addr < end)
    {
        uint32_t pageStart = addr & ~(FLASH_PAGE_SIZE - 1u);
        uint32_t n = pageStart + FLASH_PAGE_SIZE - addr;
        if (n > end - addr)
        {
            n = end - addr;
        }
        memcpy(page, (const void *)pageStart, FLASH_PAGE_SIZE);
        uint8_t *p = (uint8_t *)page + (addr - pageStart);
        for (uint32_t i = 0; i < n; i++)
        {
            p[i] &= buffer[addr - startAddress + i]; // NOR semantics: programming only clears bits
        }
        if (!prvProgramPage(pageStart, page))
        {
            return false;
        }
        addr += n;
    }
    return true;
#endif
}

bool AT91Flash_IsBlockErased(void *context, ByteAddress blockStartAddress, unsigned int length)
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

bool AT91Flash_EraseBlock(void *context, ByteAddress address)
{
    (void)context;
#ifndef NETMICRO_MINI_FLASH_WRITE
    (void)address;
    return false;
#else
    if (!prvInRange(address, 1))
    {
        return false;
    }
    uint32_t blockStart = FLASH_BASE + ((address - FLASH_BASE) / FLASH_BLOCK_SIZE) * FLASH_BLOCK_SIZE;
    uint32_t blank[FLASH_PAGE_SIZE / 4];
    memset(blank, 0xFF, sizeof(blank));
    for (uint32_t off = 0; off < FLASH_BLOCK_SIZE; off += FLASH_PAGE_SIZE)
    {
        if (!prvProgramPage(blockStart + off, blank))
        {
            return false;
        }
    }
    return true;
#endif
}

static void AT91Flash_SetPowerState(void *context, unsigned int state)
{
    (void)context;
    (void)state;
}

IBlockStorageDevice AT91Flash_BlockStorageInterface = {
    &AT91Flash_InitializeDevice,
    &AT91Flash_UninitializeDevice,
    &AT91Flash_GetDeviceInfo,
    &AT91Flash_Read,
    &AT91Flash_Write,
    NULL,
    &AT91Flash_IsBlockErased,
    &AT91Flash_EraseBlock,
    &AT91Flash_SetPowerState,
    NULL,
};
