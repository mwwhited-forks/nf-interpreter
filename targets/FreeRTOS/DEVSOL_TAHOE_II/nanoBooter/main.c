//
// Copyright (c) NetMicro contributors. MIT licence.
// Tahoe-II nanoBooter entry point. Runs after startup (start.S or coldstart.S) has the clocks, chip
// selects, SDRAM and stacks ready. Prints a banner and the registers the cold start programs, so a
// serial terminal (or JTAG) can confirm the init, then optionally hands over to nanoCLR.
//
#include <stdint.h>
#include "board_uart.h"
#ifdef NETMICRO_BOOT_WP
#include "FreeRTOS.h"
#include "task.h"
#include <nanoHAL_v2.h>
#include <WireProtocol_ReceiverThread.h>
#include <nanoPAL_BlockStorage.h>
#include "board_usb.h"
#endif

#define REG32(a) (*(volatile uint32_t *)(a))

#define CSCR    0x0021B000u
#define MPCTL0  0x0021B004u
#define SPCTL0  0x0021B00Cu
#define PCDR    0x0021B020u
#define GPCR    0x0021B80Cu
#define CS0U    0x00220000u
#define CS0L    0x00220004u
#define SDCTL0  0x00221000u

// nanoCLR image location in flash (code area, see Target_BlockStorage_Intel28F.c) and its SDRAM entry
#ifndef NANOCLR_FLASH_BASE
#define NANOCLR_FLASH_BASE 0x10020000u
#endif

#ifdef NETMICRO_BOOT_LOG
static void putStr(const char *s)
{
    while (*s)
    {
        BoardUart_PutByte((uint8_t)*s++);
    }
}

static void putHex(uint32_t v)
{
    static const char d[] = "0123456789ABCDEF";
    for (int i = 28; i >= 0; i -= 4)
    {
        BoardUart_PutByte((uint8_t)d[(v >> i) & 0xF]);
    }
}

static void putReg(const char *name, uint32_t addr)
{
    putStr(name);
    putStr(" = 0x");
    putHex(REG32(addr));
    putStr("\r\n");
}
#else
// No boot log: UART1 stays untouched for the application and the debugger.
#define putStr(s) ((void)0)
#define putReg(n, a) ((void)0)
#endif

// SDRAM sanity beyond the cold start's two-word check: write and read back a pattern across the 8 MB.
static int sdramTest(void)
{
    volatile uint32_t *base = (volatile uint32_t *)0x08700000u; // above the stacks/heap region start is not
    for (uint32_t i = 0; i < 0x1000; i++)                       // used before the CLR runs; test the top 1 MB
    {
        base[i] = 0xA5A50000u ^ (i * 0x01010101u);
    }
    for (uint32_t i = 0; i < 0x1000; i++)
    {
        if (base[i] != (0xA5A50000u ^ (i * 0x01010101u)))
        {
            return -1;
        }
    }
    return 0;
}

// nanoCLR image check: vector 0 is "ldr pc, [pc, #off]" (0xE59FF0xx), the reset address it loads lies inside the
// nanoCLR flash range, and the first word at that address is programmed. An erased or half-erased image fails.
// It cannot see a truncated body: the image carries no size or CRC (the update header holds them separately).
#define NANOCLR_FLASH_END (NANOCLR_FLASH_BASE + 0x000C0000u)
static int clrImageLooksValid(void)
{
    uint32_t v0 = REG32(NANOCLR_FLASH_BASE);
    if ((v0 & 0xFFFFF000u) != 0xE59FF000u)
    {
        return 0;
    }
    uint32_t entry = REG32(NANOCLR_FLASH_BASE + 8u + (v0 & 0xFFFu));
    if (entry < NANOCLR_FLASH_BASE || entry >= NANOCLR_FLASH_END || (entry & 3u))
    {
        return 0;
    }
    uint32_t w = REG32(entry);
    return w != 0xFFFFFFFFu && w != 0u;
}

// Boot clipboard (nanoFramework BootClipboard, linker section .boot_clipboard at 0x087FF000, same in nanoCLR): nanoCLR writes
// BootRequest_NanoBooter (1) here on "Reboot EnterNanoBooter" and resets; the booter then stays resident instead of jumping.
__attribute__((unused)) static int stayRequested(void)
{
    volatile uint32_t *c = (volatile uint32_t *)0x087FF000u;
    if (c[0] == 0x4F41A583u && c[1] == 1u)
    {
        c[1] = 0; // consume the request
        return 1;
    }
    return 0;
}

int main(void)
{
#ifdef NETMICRO_BOOT_LOG
    BoardUart_Init(115200);
#endif
    putStr("\r\nNetMicro nanoBooter, Tahoe-II\r\n");
    putReg("CSCR  ", CSCR);
    putReg("MPCTL0", MPCTL0);
    putReg("SPCTL0", SPCTL0);
    putReg("PCDR  ", PCDR);
    putReg("GPCR  ", GPCR);
    putReg("CS0U  ", CS0U);
    putReg("CS0L  ", CS0L);
    putReg("SDCTL0", SDCTL0);
    int sdramOk = sdramTest();
    putStr(sdramOk == 0 ? "SDRAM test OK\r\n" : "SDRAM test FAILED\r\n");
    (void)sdramOk;

#ifdef NETMICRO_BOOT_CLR
    // Image check: erased flash reads 0xFFFFFFFF; the nanoCLR vector 0 is a branch or ldr pc.
    int stay = stayRequested();
    if (!stay && clrImageLooksValid())
    {
        putStr("Starting nanoCLR\r\n");
        ((void (*)(void))NANOCLR_FLASH_BASE)();
    }
    putStr("No nanoCLR image\r\n");
#endif

#ifdef NETMICRO_BOOT_WP
#define WPMARK(n) "wp: " n "\r\n"
    // The cold-start vectors jump through a pointer table in SDRAM (coldstart.S VEC_TABLE); hand FreeRTOS its handlers,
    // exactly as start.S does for the nanoCLR. The SDRAM test above overwrote the table, so fill it after the test.
    extern void vPortYieldProcessor(void);
    extern void vPortIrqEntry(void);
    REG32(0x08700108u) = (uint32_t)vPortYieldProcessor;
    REG32(0x08700118u) = (uint32_t)vPortIrqEntry;
    // Stay resident: flash map for the memory commands, then USB + UART wire protocol (Ping answers as NanoBooter).
    BoardUart_Init(115200);
    putStr(WPMARK("uart"));
    BoardUart_EnableRxIrq();
    putStr(WPMARK("rxirq"));
    BlockStorageList_Initialize();
    putStr(WPMARK("bslist"));
    BlockStorage_AddDevices();
    putStr(WPMARK("bsdev"));
    BoardUsb_Init();
    putStr(WPMARK("usb"));
    xTaskCreate(ReceiverThread, "ReceiverThread", 2048, NULL, configMAX_PRIORITIES - 1, NULL);
    putStr(WPMARK("rxtask"));
    vTaskStartScheduler();
#endif

    for (;;)
    {
    }
}
