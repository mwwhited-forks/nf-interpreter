//
// Copyright (c) .NET Foundation and Contributors
// Portions Copyright (c) Microsoft Corporation.  All rights reserved.
// See LICENSE file in the project root for full license information.
//
// Adapted from the NXP FreeRTOS System.IO.Ports back end. The LPUART calls are replaced by the
// i.MXS UART registers (NetMicro, MIT: register facts as UART1 in startup/board_uart.c). COM1 = UART1 (DE9), COM2 =
// UART2 (XBee). COM1 is shared with the debugger: opening it fails if the debugger latched UART1 first.

#include "sys_io_ser_native_target.h"

extern "C" void vPortRegisterIrq(uint32_t ulNumber, void (*pxHandler)(void));
// UART1 ownership, startup/board_uart.c (this library is built without the startup include directory)
extern "C" int BoardUart_AppClaim(void);
extern "C" void BoardUart_AppRelease(void);

#define R32(a)       (*(volatile uint32_t *)(a))
#define UART1_BASE   0x00206000UL
#define UART2_BASE   0x00207000UL
#define UBASE(n)     ((n) == 1 ? UART1_BASE : UART2_BASE)
#define U_URXD(n)    R32(UBASE(n) + 0x00)
#define U_UTXD(n)    R32(UBASE(n) + 0x40)
#define U_UCR1(n)    R32(UBASE(n) + 0x80)
#define U_UCR2(n)    R32(UBASE(n) + 0x84)
#define U_UFCR(n)    R32(UBASE(n) + 0x90)
#define U_USR2(n)    R32(UBASE(n) + 0x98)
#define U_UBIR(n)    R32(UBASE(n) + 0xA4)
#define U_UBMR(n)    R32(UBASE(n) + 0xA8)
#define PORTC        0x0021C200UL
#define PC_OCR1      R32(PORTC + 0x04)
#define PC_GIUS      R32(PORTC + 0x20)
#define PC_GPR       R32(PORTC + 0x38)
#define PORTB        0x0021C100UL
#define PB_OCR2      R32(PORTB + 0x08)
#define PB_GIUS      R32(PORTB + 0x20)
#define PB_GPR       R32(PORTB + 0x38)
#define PB_PUEN      R32(PORTB + 0x40)
#define UART1_RX_IRQ 30u
#define UART2_RX_IRQ 24u
#define UART_RX_IRQ(n) ((n) == 1 ? UART1_RX_IRQ : UART2_RX_IRQ)

// UCR2: SRST 0, RXEN 1, TXEN 2, WS 5 (8 data bits), STPB 6 (2 stop), PROE 7 (odd), PREN 8, IRTS 14.
// Reference clock 16 MHz (UFCR RFDIV=1); baud = 16 MHz * (UBIR+1) / (16 * (UBMR+1)) with UBIR=15.
static void Uart_Setup(const NF_PAL_UART *p)
{
    const uint8_t n = p->uartNum;

    if (n == 1)
    {
        // PC11 TXD, PC12 RXD to the UART function (as BoardUart_Init)
        PC_GIUS &= ~((1u << 11) | (1u << 12));
        PC_GPR &= ~((1u << 11) | (1u << 12));
        PC_OCR1 &= ~((3u << 22) | (3u << 24));
    }
    else
    {
        // PB28..PB31 to the UART function, CTS and RXD pulled up
        PB_GIUS &= ~(0xFu << 28);
        PB_GPR &= ~(0xFu << 28);
        PB_OCR2 &= ~(0xFFu << 24);
        PB_PUEN |= (1u << 28) | (1u << 31);
    }

    U_UCR1(n) = 4;
    U_UCR2(n) = 0;
    U_UFCR(n) = (5u << 7) | 1u; // RFDIV=1 (16 MHz), RXTL=1
    uint32_t cr2 = (1u << 14) | (1u << 2) | (1u << 1) | 1u;
    if (p->dataBits == 8)
    {
        cr2 |= (1u << 5);
    }
    if (p->stopBits == 2)
    {
        cr2 |= (1u << 6);
    }
    if (p->parity != Parity_None)
    {
        cr2 |= (1u << 8);
        if (p->parity == Parity_Odd)
        {
            cr2 |= (1u << 7);
        }
    }
    U_UCR2(n) = cr2;
    U_UBIR(n) = 15;
    U_UBMR(n) = (16000000u / p->baudRate) - 1;
    U_UCR1(n) = 5 | (1u << 9); // UARTEN, UARTCLKEN, RRDYEN (receive interrupt)
}

static void Uart_Write(uint8_t n, const uint8_t *data, size_t size)
{
    for (size_t i = 0; i < size; i++)
    {
        while (!(U_USR2(n) & (1u << 14))) // TXFE: room in the transmit FIFO
        {
        }
        U_UTXD(n) = data[i];
    }
    while (!(U_USR2(n) & (1u << 3))) // TXDC: transmit complete
    {
    }
}

// COM1 = UART1 (shared with the debugger), COM2 = UART2.
static NF_PAL_UART Uart_PAL1;
static NF_PAL_UART Uart_PAL2;
NF_PAL_UART *const Uart_PAL[]{NULL, &Uart_PAL1, &Uart_PAL2};

// Task firing up event after receiving wanted amount of bytes
static void vREvent(void *pvParameters)
{
    (void)pvParameters;
    uint32_t ulNotifiedValue;

    while (1)
    {
        xTaskNotifyWait(pdFALSE, 0xffffffff, &ulNotifiedValue, portMAX_DELAY);

        if ((ulNotifiedValue & 0x02) != 0)
        {
            Events_Set(SYSTEM_EVENT_FLAG_COM_IN);
        }
    }
}

// Task for transmitting data (blocking write)
static void vWEvent(void *pvParameters)
{
    uint32_t ulNotifiedValue;
    NF_PAL_UART *palUart = (NF_PAL_UART *)pvParameters;

    while (1)
    {
        xTaskNotifyWait(pdFALSE, 0xffffffff, &ulNotifiedValue, portMAX_DELAY);

        if ((ulNotifiedValue & 0x01) != 0)
        {
            Uart_Write(palUart->uartNum, palUart->xfer.data, palUart->xfer.dataSize);
            Events_Set(SYSTEM_EVENT_FLAG_COM_OUT);
        }
    }
}

static void Uart_Isr(uint8_t n)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    NF_PAL_UART *palUart = Uart_PAL[n];
    uint32_t v;

    while ((v = U_URXD(n)) & (1u << 15)) // CHARRDY
    {
        uint8_t byte = (uint8_t)v;
        palUart->RxRingBuffer.Push(byte); // a full buffer drops the byte

        if (palUart->RxBytesToRead > 0)
        {
            if (palUart->RxRingBuffer.Length() >= palUart->RxBytesToRead)
            {
                palUart->RxBytesToRead = 0;
                xTaskNotifyFromISR(palUart->xRTaskToNotify, 0x02, eSetBits, &xHigherPriorityTaskWoken);
            }
        }
        else if (palUart->NewLineChar > 0 && byte == palUart->NewLineChar)
        {
            Events_Set(SYSTEM_EVENT_FLAG_COM_IN);
        }
    }

    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

static void Uart1_Isr(void)
{
    Uart_Isr(1);
}

static void Uart2_Isr(void)
{
    Uart_Isr(2);
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::get_BytesToRead___I4(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    NF_PAL_UART *palUart;

    uint8_t uartNum = 0;
    size_t read_count = 0;

    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    if (pThis[FIELD___disposed].NumericByRef().u1 != 0)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_OBJECT_DISPOSED);
    }

    uartNum = pThis[FIELD___portIndex].NumericByRef().s4;

    // Quit if parameters or device is invalid or out of range
    if (uartNum >= (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])))
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }

    palUart = Uart_PAL[uartNum];
    read_count = palUart->RxRingBuffer.Length();

    stack.SetResult_U4(read_count);

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::get_InvertSignalLevels___BOOLEAN(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    (void)stack;

    NANOCLR_SET_AND_LEAVE(CLR_E_NOT_SUPPORTED);

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::set_InvertSignalLevels___VOID__BOOLEAN(
    CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    (void)stack;

    NANOCLR_SET_AND_LEAVE(CLR_E_NOT_SUPPORTED);

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::Read___I4__SZARRAY_U1__I4__I4(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    CLR_RT_HeapBlock hbTimeout;
    CLR_RT_HeapBlock_Array *dataBuffer = NULL;
    NF_PAL_UART *palUart = NULL;

    uint8_t *data = NULL;

    uint8_t uartNum = 0;
    size_t bytesRead = 0;
    size_t bytesToRead = 0;
    size_t offset = 0;
    uint32_t length;
    size_t count = 0;

    int64_t *timeoutTicks;
    bool eventResult = true;

    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    if (pThis[FIELD___disposed].NumericByRef().u1 != 0)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_OBJECT_DISPOSED);
    }

    uartNum = pThis[FIELD___portIndex].NumericByRef().s4;

    // Quit if parameters or device is invalid or out of range
    if (uartNum >= (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])))
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }

    palUart = Uart_PAL[uartNum];

    // setup timeout
    hbTimeout.SetInteger((CLR_INT64)pThis[FIELD___readTimeout].NumericByRef().s4 * TIME_CONVERSION__TO_MILLISECONDS);
    NANOCLR_CHECK_HRESULT(stack.SetupTimeoutFromTicks(hbTimeout, timeoutTicks));

    // dereference the data buffer from the argument
    dataBuffer = stack.Arg1().DereferenceArray();
    // The offset to start filling the buffer
    offset = stack.Arg2().NumericByRef().s4;
    // the number of bytes the caller asked for
    count = stack.Arg3().NumericByRef().s4;

    // perform parameter validation (only on initial call)
    if (stack.m_customState == 1)
    {
        // get the size of the buffer
        length = dataBuffer->m_numOfElements;

        // check parameters
        FAULT_ON_NULL_ARG(dataBuffer);

        if ((offset > length) || (count > length))
        {
            NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_OPERATION);
        }

        if (offset + count > length)
        {
            NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
        }
    }

    // get a the pointer to the array by using the first element of the array
    data = dataBuffer->GetElement(offset);

    // Check what's available in Rx ring buffer
    if (palUart->RxRingBuffer.Length() >= count)
    {
        // read from Rx ring buffer
        bytesToRead = count;

        // we have enough bytes, skip wait for event
        eventResult = false;

        // clear event by getting it
        Events_Get(SYSTEM_EVENT_FLAG_COM_IN);
    }
    else
    {
        if (stack.m_customState == 1)
        {
            // not enough bytes available, have to read from UART
            palUart->RxBytesToRead = count;

            // clear event by getting it
            Events_Get(SYSTEM_EVENT_FLAG_COM_IN);

            // don't read anything from the buffer yet
            bytesToRead = 0;
        }
    }

    while (eventResult)
    {
        if (stack.m_customState == 1)
        {
            if (bytesToRead > 0)
            {
                // enough bytes available
                eventResult = false;
            }
            else
            { // need to read from the UART
                // update custom state
                stack.m_customState = 2;
            }
        }
        else
        {
            // wait for event
            NANOCLR_CHECK_HRESULT(
                g_CLR_RT_ExecutionEngine
                    .WaitEvents(stack.m_owningThread, *timeoutTicks, Event_SerialPortIn, eventResult));

            if (!eventResult)
            {
                // event timeout
                NANOCLR_SET_AND_LEAVE(CLR_E_TIMEOUT);
            }
        }
    }

    if (bytesToRead > 0)
    {
        // pop the requested bytes from the ring buffer
        bytesRead = palUart->RxRingBuffer.Pop(data, bytesToRead);
    }

    // pop "hbTimeout" heap block from stack
    stack.PopValue();

    // return how many bytes were read
    stack.SetResult_U4(bytesRead);

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::ReadExisting___STRING(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    NF_PAL_UART *palUart = NULL;
    uint8_t uartNum = 0;
    uint8_t *buffer = NULL;
    uint32_t bufferLength;

    CLR_RT_HeapBlock &top = stack.PushValue();

    // get a pointer to the managed object instance and check that it's not NULL
    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    if (pThis[FIELD___disposed].NumericByRef().u1 != 0)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_OBJECT_DISPOSED);
    }

    // Choose the driver for this SerialDevice
    uartNum = pThis[FIELD___portIndex].NumericByRef().s4;

    // Quit if parameters or device is invalid or out of range
    if (uartNum >= (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])))
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }

    palUart = Uart_PAL[uartNum];

    bufferLength = palUart->RxRingBuffer.Length();

    if (bufferLength)
    {
        // there are bytes available in the Rx buffer
        // setup read buffer
        buffer = (uint8_t *)platform_malloc(bufferLength);

        // sanity check
        if (buffer == NULL)
        {
            NANOCLR_SET_AND_LEAVE(CLR_E_OUT_OF_MEMORY);
        }

        // fill data buffer from Rx buffer
        palUart->RxRingBuffer.Pop(buffer, bufferLength);

        NANOCLR_CHECK_HRESULT(CLR_RT_HeapBlock_String::CreateInstance(top, (const char *)buffer, bufferLength));
    }
    else
    {
        // create an empty <string>
        NANOCLR_CHECK_HRESULT(CLR_RT_HeapBlock_String::CreateInstance(top, (const char *)NULL));
    }

    NANOCLR_CLEANUP();

    if (buffer != NULL)
    {
        platform_free(buffer);
    }

    NANOCLR_CLEANUP_END();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::ReadLine___STRING(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    CLR_RT_HeapBlock hbTimeout;
    NF_PAL_UART *palUart = NULL;
    uint8_t uartNum = 0;

    uint8_t *line = NULL;
    const char *newLine = NULL;
    uint32_t newLineLength;

    int64_t *timeoutTicks;
    bool eventResult = true;
    bool newLineFound = false;

    // get a pointer to the managed object instance and check that it's not NULL
    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    if (pThis[FIELD___disposed].NumericByRef().u1 != 0)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_OBJECT_DISPOSED);
    }

    // setup timeout
    hbTimeout.SetInteger((CLR_INT64)pThis[FIELD___readTimeout].NumericByRef().s4 * TIME_CONVERSION__TO_MILLISECONDS);
    NANOCLR_CHECK_HRESULT(stack.SetupTimeoutFromTicks(hbTimeout, timeoutTicks));

    // Choose the driver for this SerialDevice
    uartNum = pThis[FIELD___portIndex].NumericByRef().s4;

    // Quit if parameters or device is invalid or out of range
    if (uartNum >= (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])))
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }

    palUart = Uart_PAL[uartNum];

    if (stack.m_customState == 1)
    {
        // check if there is a full line available to read
        GLOBAL_LOCK();
        newLineFound = GetLineFromRxBuffer(pThis, &(palUart->RxRingBuffer), line);
        GLOBAL_UNLOCK();

        // check if there is a full line available to read
        if (newLineFound)
        {
            // got one!
            eventResult = false;
        }
        else
        {
            // get new line from field
            newLine = pThis[FIELD___newLine].RecoverString();

            // sanity check for NULL string
            if (newLine == NULL)
            {
                NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
            }

            newLineLength = hal_strlen_s(newLine);

            // set new line char as the last one in the string
            // only if this one is found it will have a chance of the others being there
            // need to subtract one because we are 0 indexed
            palUart->NewLineChar = newLine[newLineLength - 1];

            stack.m_customState = 2;
        }
    }

    while (eventResult)
    {
        // wait for event
        NANOCLR_CHECK_HRESULT(
            g_CLR_RT_ExecutionEngine.WaitEvents(stack.m_owningThread, *timeoutTicks, Event_SerialPortIn, eventResult));

        // clear the new line watch char
        palUart->NewLineChar = 0;

        if (eventResult)
        {
            GLOBAL_LOCK();
            GetLineFromRxBuffer(pThis, &(palUart->RxRingBuffer), line);
            GLOBAL_UNLOCK();

            // done here
            break;
        }
        else
        {
            // event timeout
            NANOCLR_SET_AND_LEAVE(CLR_E_TIMEOUT);
        }
    }

    // pop "hbTimeout" heap block from stack
    stack.PopValue();

    // return how many bytes were read
    stack.SetResult_String((const char *)line);

    // free memory, if needed
    if (line != NULL)
    {
        platform_free(line);
    }

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::Write___VOID__SZARRAY_U1__I4__I4(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    NF_PAL_UART *palUart = NULL;

    size_t length = 0;

    CLR_RT_HeapBlock_Array *dataBuffer;
    CLR_RT_HeapBlock hbTimeout;
    int64_t *timeoutTicks;
    bool eventResult = true;

    uint8_t *data = NULL;
    uint8_t uartNum = 0;
    size_t count = 0;
    size_t offset = 0;

    // get a pointer to the managed object instance and check that it's not NULL
    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    if (pThis[FIELD___disposed].NumericByRef().u1 != 0)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_OBJECT_DISPOSED);
    }

    uartNum = pThis[FIELD___portIndex].NumericByRef().s4;

    // Quit if parameters or device is invalid or out of range
    if (uartNum >= (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])))
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }

    palUart = Uart_PAL[uartNum];

    // setup timeout
    hbTimeout.SetInteger((CLR_INT64)pThis[FIELD___writeTimeout].NumericByRef().s4 * TIME_CONVERSION__TO_MILLISECONDS);
    NANOCLR_CHECK_HRESULT(stack.SetupTimeoutFromTicks(hbTimeout, timeoutTicks));

    // perform parameter validation and setup TX operation
    if (stack.m_customState == 1)
    {
        // dereference the data buffer from the argument
        dataBuffer = stack.Arg1().DereferenceArray();
        offset = stack.Arg2().NumericByRef().s4;
        count = stack.Arg3().NumericByRef().s4;

        // get the size of the buffer
        length = dataBuffer->m_numOfElements;

        // check parameters
        FAULT_ON_NULL_ARG(dataBuffer);

        if ((offset > length) || (count > length))
        {
            NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_OPERATION);
        }

        if (offset + count > length)
        {
            NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
        }

        // get a the pointer to the array by using the first element of the array
        data = dataBuffer->GetElement(offset);

        // push onto the eval stack how many bytes are being pushed to the UART
        stack.PushValueI4(count);

        // store pointer
        palUart->TxBuffer = data;

        // set TX ongoing count
        palUart->TxOngoingCount = count;

        // Set transfer structure to nano ring buffer
        palUart->xfer.data = (uint8_t *)palUart->TxBuffer;
        palUart->xfer.dataSize = count;

        // Notify task that we want to transmit data.
        xTaskNotify(palUart->xWTaskToNotify, 0x01, eSetBits);

        // bump custom state
        stack.m_customState = 2;
    }

    while (eventResult)
    {
        // non-blocking wait allowing other threads to run while we wait for the TX operation to complete
        NANOCLR_CHECK_HRESULT(
            g_CLR_RT_ExecutionEngine.WaitEvents(stack.m_owningThread, *timeoutTicks, Event_SerialPortOut, eventResult));

        if (eventResult)
        {
            // event occurred
            // get from the eval stack how many bytes were buffered to TX
            count = stack.m_evalStack[1].NumericByRef().s4;

            // reset TX ongoing count
            palUart->TxOngoingCount = 0;

            // done here
            break;
        }
        else
        {
            palUart->TxOngoingCount = 0;
            NANOCLR_SET_AND_LEAVE(CLR_E_TIMEOUT);
        }
    }

    // pop "count" heap block from stack
    stack.PopValue();

    // pop "hbTimeout" heap block from stack
    stack.PopValue();

    stack.SetResult_U4(count);

    // null pointers and vars
    pThis = NULL;

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::NativeDispose___VOID(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    NF_PAL_UART *palUart;

    uint8_t uartNum = 0;

    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    uartNum = pThis[FIELD___portIndex].NumericByRef().s4;

    // Quit if parameters or device is invalid or out of range
    if (uartNum >= (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])) || Uart_PAL[uartNum] == NULL)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }

    palUart = Uart_PAL[uartNum];

    // Free ring buffer memory
    platform_free(palUart->RxBuffer);

    // null all pointers
    palUart->RxBuffer = NULL;
    palUart->TxBuffer = NULL;

    // Deinitialize device and delete FreeRTOS idle tasks
    vPortRegisterIrq(UART_RX_IRQ(uartNum), NULL);
    U_UCR1(uartNum) = 0;
    vTaskDelete(palUart->xRTaskToNotify);
    vTaskDelete(palUart->xWTaskToNotify);

    if (uartNum == 1)
    {
        // hand UART1 back: 115200 and the debugger's receive ring
        BoardUart_AppRelease();
    }

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::NativeInit___VOID(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    uint8_t uartNum = 0;
    NF_PAL_UART *palUart = NULL;
    BaseType_t xReturned;
    int32_t bufferSize;
    uint8_t watchChar;

    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    uartNum = pThis[FIELD___portIndex].NumericByRef().s4;

    // Quit if parameters or device is invalid or out of range
    if (uartNum >= (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])) || Uart_PAL[uartNum] == NULL)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }

    palUart = Uart_PAL[uartNum];

    // COM1 is shared with the debugger: fail if it latched UART1 first, else keep the debugger off it
    if (uartNum == 1 && !BoardUart_AppClaim())
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_OPERATION);
    }

    // Allocate memory for RX circular buffer
    bufferSize = pThis[FIELD___bufferSize].NumericByRef().s4;

    palUart->RxBuffer = (uint8_t *)platform_malloc(bufferSize * sizeof(uint8_t));

    if (palUart->RxBuffer == NULL)
    {
        if (uartNum == 1)
        {
            BoardUart_AppRelease();
        }
        NANOCLR_SET_AND_LEAVE(CLR_E_OUT_OF_MEMORY);
    }

    // Initialize RX buffer
    palUart->RxRingBuffer.Initialize(palUart->RxBuffer, bufferSize);
    palUart->RxBytesToRead = 0;

    // get watch character
    watchChar = pThis[FIELD___watchChar].NumericByRef().u1;

    // set watch char, if set
    if (watchChar != 0)
    {
        palUart->WatchChar = watchChar;
    }

    // now all the rest
    palUart->TxOngoingCount = 0;
    palUart->NewLineChar = 0;

    // defaults until NativeConfig runs: 9600 8N1
    palUart->baudRate = 9600;
    palUart->dataBits = 8;
    palUart->parity = Parity_None;
    palUart->stopBits = 1;

    // FreeRTOS Task needs parameter data survive after this function finish, so write this parameter to Uart_PAL
    // structure.
    palUart->uartNum = uartNum;

    // Create idle task waiting for read/write.
    xReturned = xTaskCreate(
        vREvent,
        "UART Read Event",
        configMINIMAL_STACK_SIZE,
        (void *)palUart,
        configMAX_PRIORITIES - 1,
        &palUart->xRTaskToNotify);
    if (xReturned == errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_OUT_OF_MEMORY);
    }

    xReturned = xTaskCreate(
        vWEvent,
        "UART Read Event",
        configMINIMAL_STACK_SIZE,
        (void *)palUart,
        configMAX_PRIORITIES,
        &palUart->xWTaskToNotify);

    if (xReturned == errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_OUT_OF_MEMORY);
    }

    // the tasks exist, so the receive interrupt can now be enabled
    Uart_Setup(palUart);
    vPortRegisterIrq(UART_RX_IRQ(uartNum), uartNum == 1 ? Uart1_Isr : Uart2_Isr);

    // the managed Open() does not call NativeConfig, so apply baud rate, data bits, parity and stop bits now
    NANOCLR_CHECK_HRESULT(NativeConfig___VOID(stack));

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::NativeConfig___VOID(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    uint8_t uartNum = 0;
    uint32_t baud = 0;
    NF_PAL_UART *palUart = NULL;

    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    uartNum = pThis[FIELD___portIndex].NumericByRef().s4;

    if (uartNum >= (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])) || Uart_PAL[uartNum] == NULL)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_IO);
    }

    palUart = Uart_PAL[uartNum];

    // Check RS485 mode is not selected as currently not supported
    if ((SerialMode)pThis[FIELD___mode].NumericByRef().s4 != SerialMode_Normal)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_NOTIMPL);
    }

    baud = (uint32_t)pThis[FIELD___baudRate].NumericByRef().s4;
    if (baud < 300 || baud > 921600)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }
    palUart->baudRate = baud;

    switch (pThis[FIELD___dataBits].NumericByRef().s4)
    {
        default:
            NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
            break;
        case 7:
            palUart->dataBits = 7;
            break;
        case 8:
            palUart->dataBits = 8;
            break;
    }

    switch (pThis[FIELD___parity].NumericByRef().s4)
    {
        default:
            NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
            break;
        case Parity_None:
        case Parity_Even:
        case Parity_Odd:
            palUart->parity = (uint8_t)pThis[FIELD___parity].NumericByRef().s4;
            break;
    }

    switch ((StopBits)pThis[FIELD___stopBits].NumericByRef().s4)
    {
        default:
            NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
            break;
        case StopBits_One:
            palUart->stopBits = 1;
            break;
        case StopBits_Two:
            palUart->stopBits = 2;
            break;
    }

    // write the settings to the UART (this also keeps the receive interrupt enabled)
    Uart_Setup(palUart);

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::NativeSetWatchChar___VOID(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    NF_PAL_UART *palUart;
    uint8_t uartNum;

    // get a pointer to the managed object instance and check that it's not NULL
    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    // Choose the driver for this SerialDevice
    uartNum = (uint8_t)pThis[FIELD___portIndex].NumericByRef().s4;

    // Quit if parameters or device is invalid or out of range
    if (uartNum >= (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])))
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }

    palUart = Uart_PAL[uartNum];

    // set watch char
    palUart->WatchChar = (uint8_t)pThis[FIELD___watchChar].NumericByRef().u1;

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::NativeWriteString___VOID__STRING__BOOLEAN(
    CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    NF_PAL_UART *palUart;
    uint8_t uartNum;

    CLR_RT_HeapBlock hbTimeout;
    int64_t *timeoutTicks;
    bool eventResult = true;

    bool isNewAllocation = false;
    char *buffer = NULL;
    uint32_t bufferLength;
    int32_t length = 0;

    // get a pointer to the managed object instance and check that it's not NULL
    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    if (pThis[FIELD___disposed].NumericByRef().u1 != 0)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_OBJECT_DISPOSED);
    }

    // Choose the driver for this SerialDevice
    uartNum = (uint8_t)pThis[FIELD___portIndex].NumericByRef().s4;

    // Quit if parameters or device is invalid or out of range
    if (uartNum >= (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])))
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }

    palUart = Uart_PAL[uartNum];

    if (stack.Arg1().RecoverString() == NULL)
    {
        // text string it's empty so there is noting to do here
        stack.SetResult_U4(0);
        NANOCLR_SET_AND_LEAVE(S_OK);
    }

    // setup timeout
    hbTimeout.SetInteger((CLR_INT64)pThis[FIELD___writeTimeout].NumericByRef().s4 * TIME_CONVERSION__TO_MILLISECONDS);
    NANOCLR_CHECK_HRESULT(stack.SetupTimeoutFromTicks(hbTimeout, timeoutTicks));

    // perform parameter validation and setup TX operation
    if (stack.m_customState == 1)
    {
        // get buffer to output
        NANOCLR_CHECK_HRESULT(SetupWriteLine(stack, &buffer, &bufferLength, &isNewAllocation));

        // push onto the eval stack how many bytes are being pushed to the UART
        stack.PushValueI4(bufferLength);

        // push onto the eval stack if the buffer was allocated
        stack.PushValueI4(isNewAllocation ? 1 : 0);

        // store pointer
        palUart->TxBuffer = (uint8_t *)buffer;

        // set TX ongoing count
        palUart->TxOngoingCount = bufferLength;

        // Set transfer structure to nano ring buffer
        palUart->xfer.data = (uint8_t *)palUart->TxBuffer;
        palUart->xfer.dataSize = bufferLength;

        // Notify task that we want to transmit data.
        xTaskNotify(palUart->xWTaskToNotify, 0x01, eSetBits);

        // bump custom state
        stack.m_customState = 2;
    }

    while (eventResult)
    {
        // non-blocking wait allowing other threads to run while we wait for the Tx operation to complete
        NANOCLR_CHECK_HRESULT(
            g_CLR_RT_ExecutionEngine.WaitEvents(stack.m_owningThread, *timeoutTicks, Event_SerialPortOut, eventResult));

        if (eventResult)
        {
            // event occurred

            // pop "isNewAllocation" from the eval stack
            isNewAllocation = stack.m_evalStack[2].NumericByRef().s4 == 1 ? true : false;

            // get from the eval stack how many bytes were buffered to Tx
            length = stack.m_evalStack[1].NumericByRef().s4;

            // reset Tx ongoing count
            palUart->TxOngoingCount = 0;

            // done here
            break;
        }
        else
        {
            palUart->TxOngoingCount = 0;

            NANOCLR_SET_AND_LEAVE(CLR_E_TIMEOUT);
        }
    }

    // pop "length" heap block from stack
    stack.PopValue();

    // pop "isNewAllocation" heap block from stack
    stack.PopValue();

    // pop "hbTimeout" heap block from stack
    stack.PopValue();

    stack.SetResult_U4(length);

    // free memory, if it was allocated
    if (isNewAllocation)
    {
        platform_free(palUart->TxBuffer);
    }

    // null pointers and vars
    pThis = NULL;

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::NativeReceivedBytesThreshold___VOID__I4(
    CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    NF_PAL_UART *palUart;
    int32_t threshold;
    uint8_t uartNum;

    // get a pointer to the managed object instance and check that it's not NULL
    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    // check if threshold is valid
    threshold = (int32_t)stack.Arg1().NumericByRef().s4;

    if (threshold <= 0)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_OUT_OF_RANGE);
    }

    uartNum = (int)pThis[FIELD___portIndex].NumericByRef().s4;

    // Choose the driver for this SerialDevice
    palUart = Uart_PAL[uartNum];

    // update field
    pThis[FIELD___receivedBytesThreshold].NumericByRef().s4 = threshold;

    // update threshold value
    palUart->ReceivedBytesThreshold = threshold;

    // fake call to event handler in case port is open and the new threshold was set
    // to a value lower than the bytes that are already available
    if (pThis[FIELD___opened].NumericByRef().u1 && (uint32_t)threshold <= palUart->RxRingBuffer.Length())
    {
        PostManagedEvent(EVENT_SERIAL, 0, uartNum, SerialData_Chars);
    }

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_io_ser_native_System_IO_Ports_SerialPort::GetDeviceSelector___STATIC__STRING(
    CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    char deviceSelectorString[41] = {0};
    int len = 0;
    for (uint8_t i = 1; i < (sizeof(Uart_PAL) / sizeof(Uart_PAL[0])); i++)
    {
        if (Uart_PAL[i] != NULL)
        {
            char com[6] = "COM1,";
            com[3] = i + '0';
            len += 5;
            strcat(deviceSelectorString, com);
        }
    }
    // remove trailing comma
    deviceSelectorString[len - 1] = 0;

    // because the caller is expecting a result to be returned
    // we need set a return result in the stack argument using the appropriate SetResult according to the variable type
    // (a string here)
    stack.SetResult_String(deviceSelectorString);

    NANOCLR_NOCLEANUP_NOLABEL();
}
