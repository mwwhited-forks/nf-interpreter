//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
// Tahoe-II: COM1 = i.MXS UART1 (DE9, shared with the debugger), COM2 = UART2 (PB28 CTS, PB29 RTS, PB30 TXD, PB31 RXD; XBee J5).
// COM2 is never a debug link. COM1 opens only if the debugger has not latched UART1.

#ifndef SYS_IO_SER_NATIVE_
#define SYS_IO_SER_NATIVE_

#include "FreeRTOS.h"
#include "task.h"
#include <nanoHAL.h>
#include <target_system_io_ports_config.h>
#include <sys_io_ser_native.h>

typedef struct
{
    uint8_t *data;
    size_t dataSize;
} uart_transfer_t;

typedef struct
{
    uint8_t uartNum;

    uint32_t baudRate;
    uint8_t dataBits;
    uint8_t parity;   // Parity_* value from managed code
    uint8_t stopBits; // 1 or 2
    uart_transfer_t xfer;

    uint8_t *TxBuffer;
    uint16_t TxOngoingCount;

    HAL_RingBuffer<uint8_t> RxRingBuffer;
    uint8_t *RxBuffer;
    uint16_t RxBytesToRead;
    uint8_t WatchChar;
    uint8_t NewLineChar;
    uint32_t ReceivedBytesThreshold;

    TaskHandle_t xRTaskToNotify;
    TaskHandle_t xWTaskToNotify;

} NF_PAL_UART;

#endif // SYS_IO_SER_NATIVE_
