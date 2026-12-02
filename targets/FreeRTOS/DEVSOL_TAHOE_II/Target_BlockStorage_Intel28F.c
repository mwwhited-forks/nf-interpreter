//
// NetMicro, MIT licence. Original work.
// Intel 28F320C3 (CFI, 16-bit bus, memory mapped at 0x10000000) block storage driver.
//
// The erase-block geometry is read from the CFI query table at InitializeDevice, so the same
// build works for top- and bottom-boot parts. The logical map (bootstrap, code, deployment,
// config) is given as byte addresses below and split across the CFI regions.
//
// Program and erase run from RAM (.ramfunc) with interrupts masked, because the single-bank
// part cannot be read while it is being written. Both caches are cleaned/invalidated after
// every write or erase.
//
#include <nanoHAL_Types.h>
#include <nanoPAL_BlockStorage.h>
#include <string.h>
#include "Target_BlockStorage_Intel28F.h"

#define FLASH_BASE 0x10000000u

#define CMD_READ_ARRAY   0x00FFu
#define CMD_CFI_QUERY    0x0098u
#define CMD_READ_STATUS  0x0070u
#define CMD_CLEAR_STATUS 0x0050u
#define CMD_PROGRAM      0x0040u
#define CMD_ERASE        0x0020u
#define CMD_CONFIRM      0x00D0u
#define CMD_LOCK_SETUP   0x0060u

#define SR_READY   (1u << 7)
#define SR_ERASE_E (1u << 5)
#define SR_PROG_E  (1u << 4)
#define SR_VPP_E   (1u << 3)
#define SR_LOCK_E  (1u << 1)

#define MAX_REGIONS 4
#define MAX_RANGES  6

// logical map: byte offsets from FLASH_BASE (layout of the stock 4.x firmware, see docs)
typedef struct
{
    uint32_t start;
    uint32_t end; // exclusive
    uint32_t type;
} LogicalArea;

static const LogicalArea s_areas[] = {
    {0x000000, 0x020000, BlockRange_BLOCKTYPE_BOOTSTRAP},
    {0x020000, 0x0E0000, BlockRange_BLOCKTYPE_CODE},
    {0x0E0000, 0x1A0000, BlockRange_BLOCKTYPE_UPDATE}, // staged nanoCLR update (startup/nm_update.c)
    {0x1A0000, 0x3D0000, BlockRange_BLOCKTYPE_DEPLOYMENT},
    {0x3F0000, 0x400000, BlockRange_BLOCKTYPE_CONFIG},
};

static BlockRange s_ranges[MAX_REGIONS][MAX_RANGES];
static BlockRegionInfo s_regions[MAX_REGIONS];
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
        16,         // bit width
        FLASH_BASE, // base address
        0x00400000, // size in bytes
        0,
        0,
        0,
    },
    0,
    0,
    0,
};

BlockStorageDevice Device_BlockStorage;

#ifdef NETMICRO_MMU
// With the MMU on, flash is mapped cacheable (write-through) at 0x10000000 for code and rodata. Commands and status
// reads must bypass the data cache, so they go through an uncached alias of the same chip at +0x20000000 (see start.S).
#define FLASH16(a) (*(volatile uint16_t *)((uint32_t)(a) + 0x20000000u))
#else
#define FLASH16(a) (*(volatile uint16_t *)(a))
#endif

// ---- cache maintenance (ARM920T, by set/way) ----
__attribute__((section(".ramfunc"), noinline, unused)) static void prvCleanInvalidateCaches(void)
{
    for (uint32_t seg = 0; seg < 8; seg++)
    {
        for (uint32_t idx = 0; idx < 64; idx++)
        {
            uint32_t v = (idx << 26) | (seg << 5);
            __asm volatile("mcr p15, 0, %0, c7, c14, 2" ::"r"(v)); // clean and invalidate D line
        }
    }
    uint32_t z = 0;
    __asm volatile("mcr p15, 0, %0, c7, c10, 4" ::"r"(z)); // drain write buffer
    __asm volatile("mcr p15, 0, %0, c7, c5, 0" ::"r"(z));  // invalidate I-cache
}

__attribute__((section(".ramfunc"), noinline, unused)) static uint32_t prvIrqOff(void)
{
    uint32_t old, tmp;
    __asm volatile("mrs %0, cpsr\n\torr %1, %0, #0xC0\n\tmsr cpsr_c, %1" : "=r"(old), "=r"(tmp)::"memory");
    return old;
}

__attribute__((section(".ramfunc"), noinline, unused)) static void prvIrqRestore(uint32_t old)
{
    __asm volatile("msr cpsr_c, %0" ::"r"(old) : "memory");
}

__attribute__((section(".ramfunc"), noinline, unused)) static uint16_t prvWaitReady(uint32_t addr)
{
    uint16_t sr;
    FLASH16(addr) = CMD_READ_STATUS;
    do
    {
        sr = FLASH16(addr);
    } while (!(sr & SR_READY));
    return sr;
}

__attribute__((section(".ramfunc"), noinline, unused)) static bool prvProgramWord(uint32_t addr, uint16_t value)
{
    FLASH16(addr) = CMD_CLEAR_STATUS;
    FLASH16(addr) = CMD_PROGRAM;
    FLASH16(addr) = value;
    uint16_t sr = prvWaitReady(addr);
    FLASH16(addr) = CMD_CLEAR_STATUS;
    FLASH16(addr) = CMD_READ_ARRAY;
    // read-back verify (bug 0005): the array must now hold exactly the word written
    return (sr & (SR_PROG_E | SR_VPP_E | SR_LOCK_E)) == 0 && FLASH16(addr) == value;
}

__attribute__((section(".ramfunc"), noinline, unused)) static bool prvEraseBlock(uint32_t blockAddr)
{
    FLASH16(blockAddr) = CMD_CLEAR_STATUS;
    FLASH16(blockAddr) = CMD_LOCK_SETUP; // unlock the block (blocks power up locked)
    FLASH16(blockAddr) = CMD_CONFIRM;
    prvWaitReady(blockAddr);
    FLASH16(blockAddr) = CMD_CLEAR_STATUS;
    FLASH16(blockAddr) = CMD_ERASE;
    FLASH16(blockAddr) = CMD_CONFIRM;
    uint16_t sr = prvWaitReady(blockAddr);
    FLASH16(blockAddr) = CMD_CLEAR_STATUS;
    FLASH16(blockAddr) = CMD_READ_ARRAY;
    return (sr & (SR_ERASE_E | SR_VPP_E | SR_LOCK_E)) == 0;
}

// Program unlock: blocks power up locked, so unlock the block before the first program in it.
__attribute__((section(".ramfunc"), noinline, unused)) static void prvUnlockBlock(uint32_t blockAddr)
{
    FLASH16(blockAddr) = CMD_CLEAR_STATUS;
    FLASH16(blockAddr) = CMD_LOCK_SETUP;
    FLASH16(blockAddr) = CMD_CONFIRM;
    prvWaitReady(blockAddr);
    FLASH16(blockAddr) = CMD_CLEAR_STATUS;
    FLASH16(blockAddr) = CMD_READ_ARRAY;
}

// ---- CFI ----
__attribute__((unused)) static uint16_t prvCfi(uint32_t wordIndex)
{
    return FLASH16(FLASH_BASE + wordIndex * 2u) & 0xFFu;
}

#ifndef NETMICRO_FLASH_PROBE
// Geometry verified by CFI probe over JTAG on 2026-11-30 (Intel 0x89/0x88C5, bottom boot):
// 8 x 8 KB parameter blocks at 0x000000, then 63 x 64 KB main blocks. Build with -DNETMICRO_FLASH_PROBE to
// read it from the CFI query table instead.
static bool prvReadGeometry(void)
{
    static const struct { uint32_t blocks, size; } geo[2] = {{8, 0x2000}, {63, 0x10000}};
    uint32_t addr = FLASH_BASE;
    for (uint32_t r = 0; r < 2; r++)
    {
        s_regions[r].Attributes = 0;
        s_regions[r].Start = addr;
        s_regions[r].NumBlocks = geo[r].blocks;
        s_regions[r].BytesPerBlock = geo[r].size;
        s_regions[r].NumBlockRanges = 0;
        s_regions[r].BlockRanges = s_ranges[r];
        addr += geo[r].blocks * geo[r].size;
    }
    s_deviceInfo.NumRegions = 2;
    return true;
}
#else
static bool prvReadGeometry(void)
{
    bool ok = false;
    uint32_t old = prvIrqOff();
    FLASH16(FLASH_BASE) = CMD_CFI_QUERY;
    if (prvCfi(0x10) == 'Q' && prvCfi(0x11) == 'R' && prvCfi(0x12) == 'Y')
    {
        uint32_t regions = prvCfi(0x2C);
        if (regions >= 1 && regions <= MAX_REGIONS)
        {
            uint32_t addr = FLASH_BASE;
            for (uint32_t r = 0; r < regions; r++)
            {
                uint32_t base = 0x2D + r * 4;
                uint32_t blocks = (prvCfi(base) | (prvCfi(base + 1) << 8)) + 1;
                uint32_t size = (prvCfi(base + 2) | (prvCfi(base + 3) << 8)) * 256u;
                s_regions[r].Attributes = 0;
                s_regions[r].Start = addr;
                s_regions[r].NumBlocks = blocks;
                s_regions[r].BytesPerBlock = size;
                s_regions[r].NumBlockRanges = 0;
                s_regions[r].BlockRanges = s_ranges[r];
                addr += blocks * size;
            }
            s_deviceInfo.NumRegions = regions;
            ok = true;
        }
    }
    FLASH16(FLASH_BASE) = CMD_READ_ARRAY;
    prvIrqRestore(old);
    return ok;
}
#endif

static void prvBuildRanges(void)
{
    for (uint32_t a = 0; a < sizeof(s_areas) / sizeof(s_areas[0]); a++)
    {
        uint32_t aStart = FLASH_BASE + s_areas[a].start;
        uint32_t aEnd = FLASH_BASE + s_areas[a].end;
        for (uint32_t r = 0; r < s_deviceInfo.NumRegions; r++)
        {
            BlockRegionInfo *reg = &s_regions[r];
            uint32_t rStart = reg->Start;
            uint32_t rEnd = rStart + reg->NumBlocks * reg->BytesPerBlock;
            uint32_t lo = aStart > rStart ? aStart : rStart;
            uint32_t hi = aEnd < rEnd ? aEnd : rEnd;
            if (lo < hi && reg->NumBlockRanges < MAX_RANGES)
            {
                BlockRange *br = &s_ranges[r][reg->NumBlockRanges++];
                br->RangeType = s_areas[a].type;
                br->StartBlock = (lo - rStart) / reg->BytesPerBlock;
                br->EndBlock = (hi - rStart) / reg->BytesPerBlock - 1;
            }
        }
    }
}

// ---- EIM CS0 write protect: stock leaves CS0L = 0x0C11 (WP, bit 4, set). CFI commands need it clear. ----
#define EIM_CS0L (*(volatile uint32_t *)0x00220004u)
#define CS0L_WP  (1u << 4)

static uint32_t prvWriteEnable(void)
{
    uint32_t old = EIM_CS0L;
    EIM_CS0L = old & ~CS0L_WP;
    return old;
}

static void prvWriteRestore(uint32_t old)
{
    EIM_CS0L = old;
}

// ---- IBlockStorageDevice ----
bool Intel28F_InitializeDevice(void *context)
{
    (void)context;
    if (s_initialised)
    {
        return true;
    }
    s_deviceInfo.Attribute = MediaAttribute_SupportsXIP;
    s_deviceInfo.BytesPerSector = 2;
    s_deviceInfo.Regions = s_regions;
    if (!prvReadGeometry())
    {
        return false;
    }
    prvBuildRanges();
    s_initialised = true;
    return true;
}

bool Intel28F_UninitializeDevice(void *context)
{
    (void)context;
    return true;
}

DeviceBlockInfo *Intel28F_GetDeviceInfo(void *context)
{
    (void)context;
    return &s_deviceInfo;
}

bool Intel28F_Read(void *context, ByteAddress startAddress, unsigned int numBytes, unsigned char *buffer)
{
    (void)context;
    memcpy(buffer, (const void *)startAddress, numBytes);
    return true;
}

bool Intel28F_Write(
    void *context,
    ByteAddress startAddress,
    unsigned int numBytes,
    unsigned char *buffer,
    bool readModifyWrite)
{
#ifdef NETMICRO_FLASH_READONLY
    (void)context; (void)startAddress; (void)numBytes; (void)buffer; (void)readModifyWrite;
    return false; // read-only build
#else
    (void)context;
    (void)readModifyWrite; // NOR: programming can only clear bits, the caller erases first
    bool ok = true;
    uint32_t addr = startAddress;
    uint32_t end = startAddress + numBytes;
    uint32_t lastBlock = 0xFFFFFFFFu;
    uint32_t old = prvIrqOff();
    uint32_t wp = prvWriteEnable();

    while (addr < end && ok)
    {
        uint32_t wordAddr = addr & ~1u;
        uint16_t value = 0xFFFFu;
        if (addr & 1u)
        {
            value = (uint16_t)(0x00FFu | (buffer[addr - startAddress] << 8));
        }
        else
        {
            value = buffer[addr - startAddress];
            value |= (addr + 1 < end) ? (uint16_t)(buffer[addr + 1 - startAddress] << 8) : 0xFF00u;
        }
        uint32_t blk = wordAddr >> 13; // unlock once per 8 KB window (covers parameter blocks too)
        if (blk != lastBlock)
        {
            prvUnlockBlock(wordAddr);
            lastBlock = blk;
        }
        ok = prvProgramWord(wordAddr, value);
        addr = (addr & 1u) ? addr + 1 : ((addr + 1 < end) ? addr + 2 : addr + 1);
    }
    prvCleanInvalidateCaches();
    prvWriteRestore(wp);
    prvIrqRestore(old);
    return ok;
#endif
}

bool Intel28F_IsBlockErased(void *context, ByteAddress blockStartAddress, unsigned int length)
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

bool Intel28F_EraseBlock(void *context, ByteAddress address)
{
#ifdef NETMICRO_FLASH_READONLY
    (void)context; (void)address;
    return false;
#else
    (void)context;
    uint32_t old = prvIrqOff();
    uint32_t wp = prvWriteEnable();
    bool ok = prvEraseBlock(address);
    prvCleanInvalidateCaches();
    prvWriteRestore(wp);
    prvIrqRestore(old);
    return ok;
#endif
}

void Intel28F_SetPowerState(void *context, unsigned int state)
{
    (void)context;
    (void)state;
}

IBlockStorageDevice Intel28F_BlockStorageInterface = {
    &Intel28F_InitializeDevice,
    &Intel28F_UninitializeDevice,
    &Intel28F_GetDeviceInfo,
    &Intel28F_Read,
    &Intel28F_Write,
    NULL,
    &Intel28F_IsBlockErased,
    &Intel28F_EraseBlock,
    &Intel28F_SetPowerState,
    NULL,
};
