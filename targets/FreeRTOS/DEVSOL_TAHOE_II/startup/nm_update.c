//
// NetMicro, MIT licence. Original work.
// nanoCLR self-update over the wire: apply a staged image at boot.
//
// Host side (tools/scripts/flash-nanoclr-usb.py) writes the new nanoCLR image into the UPDATE range
// (0x100F0000..0x101A0000) with ordinary WriteMemory, then the header block (0x100E0000) last, then reboots.
// This function runs from start.S before main(). If a valid header is present it erases the CLR range
// (0x10020000..), copies the staged image in, verifies it word by word, erases the header block and resets the
// board. The erase/program/verify loop runs from RAM (.ramfunc, already copied by start.S) because the
// single-bank flash cannot be read while it is being written.
//
// Not power-fail safe: a power cut between the first erase and the last program leaves no runnable CLR. The staged
// copy and header stay, so the next boot (stock bootloader jumps to 0x10020000, which is erased) needs JTAG recovery
// (tools/scripts/recover-nanoclr.sh). Design: docs/designs/tahoe-ii/usb-firmware-update.md.
//
#include <stdint.h>

#define NMU_HDR_ADDR   0x100E0000u
#define NMU_IMG_ADDR   0x100F0000u
#define NMU_IMG_MAX    0x000B0000u
#define NMU_DEST_ADDR  0x10020000u
#define NMU_DEST_MAX   0x000C0000u // CLR range 0x10020000..0x100E0000
#define NMU_BLOCK      0x10000u
#define NMU_MAGIC      0x50554D4Eu // "NMUP"

typedef struct
{
    uint32_t magic;
    uint32_t size;     // image bytes, multiple of 4
    uint32_t imageCrc; // nanoFramework CRC32 (poly 04C11DB7, MSB first, init 0, no final xor) over the image
    uint32_t dest;     // must be NMU_DEST_ADDR
    uint32_t hdrCrc;   // same CRC over the four words above
} NmuHeader;

#ifdef NETMICRO_MMU
#define NMU_ALIAS 0x20000000u // uncached alias of the flash chip, used for commands and status
#else
#define NMU_ALIAS 0u
#endif
#define F16(a) (*(volatile uint16_t *)((uint32_t)(a) + NMU_ALIAS))

#define WDOG_WSR (*(volatile uint16_t *)0x00201004)
#define WDOG_WCR (*(volatile uint16_t *)0x00201000)

#define RAMF __attribute__((section(".ramfunc"), noinline))

static uint32_t crc32nf(const uint8_t *p, uint32_t n, uint32_t crc)
{
    while (n--)
    {
        crc ^= (uint32_t)*p++ << 24;
        for (int i = 0; i < 8; i++)
        {
            crc = (crc & 0x80000000u) ? (crc << 1) ^ 0x04C11DB7u : (crc << 1);
        }
    }
    return crc;
}

RAMF static void nmuFeed(void)
{
    WDOG_WSR = 0x5555;
    WDOG_WSR = 0xAAAA;
}

RAMF static uint16_t nmuWait(uint32_t a)
{
    uint16_t sr;
    F16(a) = 0x70;
    do
    {
        sr = F16(a);
    } while (!(sr & 0x80));
    return sr;
}

RAMF static int nmuErase(uint32_t blk)
{
    F16(blk) = 0x50;
    F16(blk) = 0x60; // unlock block
    F16(blk) = 0xD0;
    nmuWait(blk);
    F16(blk) = 0x50;
    F16(blk) = 0x20;
    F16(blk) = 0xD0;
    uint16_t sr = nmuWait(blk);
    F16(blk) = 0x50;
    F16(blk) = 0xFF;
    return (sr & 0x2A) == 0; // erase error, VPP error, lock error
}

RAMF static int nmuProgram(uint32_t a, uint16_t v)
{
    F16(a) = 0x50;
    F16(a) = 0x40;
    F16(a) = v;
    uint16_t sr = nmuWait(a);
    F16(a) = 0x50;
    F16(a) = 0xFF;
    return (sr & 0x1A) == 0 && F16(a) == v;
}

// Erase the CLR range and copy the staged image in. Returns 1 when every word reads back equal.
RAMF static int nmuSwap(uint32_t size)
{
    for (uint32_t off = 0; off < size; off += NMU_BLOCK)
    {
        nmuFeed();
        if (!nmuErase(NMU_DEST_ADDR + off))
        {
            return 0;
        }
    }
    for (uint32_t off = 0; off < size; off += 2)
    {
        if ((off & 0x3FF) == 0)
        {
            nmuFeed();
        }
        uint16_t v = F16(NMU_IMG_ADDR + off);
        if (!nmuProgram(NMU_DEST_ADDR + off, v))
        {
            return 0;
        }
    }
    for (uint32_t off = 0; off < size; off += 2)
    {
        if (F16(NMU_IMG_ADDR + off) != F16(NMU_DEST_ADDR + off))
        {
            return 0;
        }
    }
    return 1;
}

RAMF static void nmuClearHeader(void)
{
    nmuFeed();
    nmuErase(NMU_HDR_ADDR);
}

RAMF static void nmuReset(void)
{
    WDOG_WCR = 0x0003u; // WT=0 (0.5 s), WDBG, WDE: reset shortly
    for (;;)
    {
    }
}

// Swap, drop the header and reset, all in RAM. NetMicro_ApplyStagedUpdate lives in the CLR range that nmuSwap
// erases and rewrites, so returning into it after the swap fetches from the new (or erased) flash and aborts
// (bug 0008). The original NETMF keeps SectionForFlashOperations in RAM for the same reason.
RAMF static void nmuFinish(uint32_t size)
{
    for (int attempt = 0; attempt < 3; attempt++)
    {
        if (nmuSwap(size))
        {
            break;
        }
    }
    // success or not, clear the header so a bad image cannot loop; a failed swap needs JTAG recovery anyway
    nmuClearHeader();
    nmuReset();
}

// Run once per boot from start.S, after .data (incl. .ramfunc) is in RAM and .bss is clear.
void NetMicro_ApplyStagedUpdate(void)
{
    const NmuHeader *h = (const NmuHeader *)NMU_HDR_ADDR;
    if (h->magic != NMU_MAGIC)
    {
        return;
    }
    // The stock bootloader leaves EIM CS0L with WP (bit 4) set, so any flash command write data-aborts
    // (bug 0008: abort at 0x100002a4 with the CLR and header untouched). Clear it before touching flash.
    *(volatile uint32_t *)0x00220004u &= ~0x10u;
    NmuHeader c = *h;
    if (crc32nf((const uint8_t *)&c, 16, 0) != c.hdrCrc || c.dest != NMU_DEST_ADDR || c.size == 0 ||
        (c.size & 3) != 0 || c.size > NMU_DEST_MAX || c.size > NMU_IMG_MAX)
    {
        nmuClearHeader(); // corrupt header: drop it so it does not retry forever
        nmuReset();
    }
    if (crc32nf((const uint8_t *)NMU_IMG_ADDR, c.size, 0) != c.imageCrc)
    {
        nmuClearHeader();
        nmuReset();
    }
    nmuFinish(c.size); // never returns: flash code is gone once the CLR range is erased
}
