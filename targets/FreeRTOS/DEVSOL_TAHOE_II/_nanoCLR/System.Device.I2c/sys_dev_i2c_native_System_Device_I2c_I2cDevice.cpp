//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
// i.MXS I2C master (bus 1 only), polled. Register layout and the divider table follow the
// Device Solutions Meridian BSP I2C driver (Apache-2.0, Copyright Device Solutions Ltd).
// Registers are 32-bit spaced at 0x00217000: IADR, IFDR, I2CR, I2SR, I2DR.
#include "sys_dev_i2c_native_target.h"

typedef Library_sys_dev_i2c_native_System_Device_I2c_I2cConnectionSettings I2cConnectionSettings;
typedef Library_sys_dev_i2c_native_System_Device_I2c_I2cTransferResult I2cTransferResult;
typedef Library_corlib_native_System_SpanByte SpanByte;

#define I2C_BASE 0x00217000UL
#define I2C_IADR (*(volatile uint32_t *)(I2C_BASE + 0x00))
#define I2C_IFDR (*(volatile uint32_t *)(I2C_BASE + 0x04))
#define I2C_I2CR (*(volatile uint32_t *)(I2C_BASE + 0x08))
#define I2C_I2SR (*(volatile uint32_t *)(I2C_BASE + 0x0C))
#define I2C_I2DR (*(volatile uint32_t *)(I2C_BASE + 0x10))

#define CR_IEN  0x80
#define CR_MSTA 0x20
#define CR_MTX  0x10
#define CR_TXAK 0x08
#define CR_RSTA 0x04
#define SR_IBB  0x20
#define SR_IAL  0x10
#define SR_IIF  0x02
#define SR_RXAK 0x01

// GPIO port A: pins 15 (SDA) and 16 (SCL) go to the peripheral (primary) function
#define GPIOA_GIUS (*(volatile uint32_t *)(0x0021C000UL + 0x20))
#define GPIOA_PUEN (*(volatile uint32_t *)(0x0021C000UL + 0x40))

static const uint16_t dividers[64] = {
    30,  32,  36,  42,  48,  52,  60,  72,  80,   88,   104,  128,  144,  160,  192,  240,
    288, 320, 384, 480, 576, 640, 768, 960, 1152, 1280, 1536, 1920, 2304, 2560, 3072, 3840,
    22,  24,  26,  28,  32,  36,  40,  44,  48,   56,   64,   72,   80,   96,   112,  128,
    160, 192, 224, 256, 320, 384, 448, 512, 640,  768,  896,  1024, 1280, 1536, 1792, 2048};

// Assumes the peripheral clock is the 96 MHz HCLK set by the bootloader; if it is slower the
// bus simply runs proportionally slower. Picks the smallest divider that is >= the request.
static uint8_t ClockRateFor(uint32_t kHz)
{
    uint32_t want = 96000UL / kHz;
    uint8_t best = 0x1F;
    uint32_t bestDiv = 0xFFFFFFFF;
    for (uint8_t i = 0; i < 64; i++)
    {
        if (dividers[i] >= want && dividers[i] < bestDiv)
        {
            best = i;
            bestDiv = dividers[i];
        }
    }
    return best;
}

static int deviceCount = 0;

static bool WaitIif(void)
{
    for (uint32_t i = 0; i < 2000000; i++)
    {
        if (I2C_I2SR & SR_IIF)
        {
            I2C_I2SR &= ~SR_IIF;
            return true;
        }
    }
    return false;
}

static void BusStop(void)
{
    I2C_I2CR &= ~(CR_MSTA | CR_MTX | CR_TXAK | CR_RSTA);
    for (uint32_t i = 0; i < 100000 && (I2C_I2SR & SR_IBB); i++)
    {
    }
}

static void BusEnable(uint32_t kHz)
{
    GPIOA_GIUS &= ~((1u << 15) | (1u << 16));
    GPIOA_PUEN |= (1u << 15) | (1u << 16);
    I2C_I2CR = CR_IEN;
    I2C_IADR = 0x7E;
    I2C_IFDR = ClockRateFor(kHz);
    I2C_I2SR &= ~(SR_IAL | SR_IIF);
}

// Returns an I2cTransferStatus_* value
static uint32_t Transfer(uint8_t addr, const uint8_t *tx, uint32_t txLen, uint8_t *rx, uint32_t rxLen)
{
    if (I2C_I2SR & SR_IBB)
    {
        BusStop(); // stale busy from an aborted transfer
    }
    I2C_I2SR &= ~(SR_IAL | SR_IIF);

    bool started = false;
    if (txLen > 0)
    {
        I2C_I2CR |= CR_MSTA | CR_MTX;
        started = true;
        I2C_I2DR = (uint32_t)(addr << 1);
        if (!WaitIif())
        {
            BusStop();
            return I2cTransferStatus_ClockStretchTimeout;
        }
        if (I2C_I2SR & SR_RXAK)
        {
            BusStop();
            return I2cTransferStatus_SlaveAddressNotAcknowledged;
        }
        for (uint32_t i = 0; i < txLen; i++)
        {
            I2C_I2DR = tx[i];
            if (!WaitIif())
            {
                BusStop();
                return I2cTransferStatus_ClockStretchTimeout;
            }
            if (I2C_I2SR & SR_RXAK)
            {
                BusStop();
                return I2cTransferStatus_PartialTransfer;
            }
        }
    }

    if (rxLen > 0)
    {
        if (started)
        {
            I2C_I2CR |= CR_RSTA;
        }
        else
        {
            I2C_I2CR |= CR_MSTA | CR_MTX;
        }
        I2C_I2DR = (uint32_t)((addr << 1) | 1);
        if (!WaitIif())
        {
            BusStop();
            return I2cTransferStatus_ClockStretchTimeout;
        }
        if (I2C_I2SR & SR_RXAK)
        {
            BusStop();
            return I2cTransferStatus_SlaveAddressNotAcknowledged;
        }
        I2C_I2CR &= ~(CR_MTX | CR_TXAK);
        if (rxLen == 1)
        {
            I2C_I2CR |= CR_TXAK;
        }
        (void)I2C_I2DR; // dummy read starts the first byte
        for (uint32_t i = 0; i < rxLen; i++)
        {
            if (!WaitIif())
            {
                BusStop();
                return I2cTransferStatus_ClockStretchTimeout;
            }
            uint32_t left = rxLen - i;
            if (left == 2)
            {
                I2C_I2CR |= CR_TXAK; // NACK the last byte
            }
            else if (left == 1)
            {
                // stop before reading the last byte so no further clock is generated
                I2C_I2CR &= ~(CR_MSTA | CR_MTX | CR_TXAK);
            }
            rx[i] = (uint8_t)I2C_I2DR;
        }
        BusStop();
        return I2cTransferStatus_FullTransfer;
    }

    BusStop();
    return I2cTransferStatus_FullTransfer;
}

HRESULT Library_sys_dev_i2c_native_System_Device_I2c_I2cDevice::NativeInit___VOID(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();
    {
        CLR_RT_HeapBlock *pThis = stack.This();
        FAULT_ON_NULL(pThis);
        CLR_RT_HeapBlock *pConfig = pThis[FIELD___connectionSettings].Dereference();
        FAULT_ON_NULL(pConfig);

        int busId = pConfig[I2cConnectionSettings::FIELD___busId].NumericByRef().s4;
        if (busId != 1)
        {
            NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
        }

        uint32_t kHz = 100;
        if (pConfig[I2cConnectionSettings::FIELD___busSpeed].NumericByRef().s4 == 1)
        {
            kHz = 400; // I2cBusSpeed.FastMode
        }

        if (deviceCount++ == 0)
        {
            BusEnable(kHz);
        }
    }
    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_dev_i2c_native_System_Device_I2c_I2cDevice::NativeDispose___VOID(CLR_RT_StackFrame &stack)
{
    (void)stack;
    NANOCLR_HEADER();
    {
        if (deviceCount > 0 && --deviceCount == 0)
        {
            I2C_I2CR = 0;
        }
    }
    NANOCLR_NOCLEANUP_NOLABEL();
}

HRESULT Library_sys_dev_i2c_native_System_Device_I2c_I2cDevice::
    NativeTransmit___SystemDeviceI2cI2cTransferResult__SystemSpanByte__SystemSpanByte(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();
    {
        CLR_RT_HeapBlock *pThis = stack.This();
        FAULT_ON_NULL(pThis);
        CLR_RT_HeapBlock &top = stack.PushValueAndClear();
        CLR_RT_HeapBlock *pConfig = pThis[FIELD___connectionSettings].Dereference();
        FAULT_ON_NULL(pConfig);
        uint8_t addr = (uint8_t)pConfig[I2cConnectionSettings::FIELD___deviceAddress].NumericByRef().s4;

        const uint8_t *tx = NULL;
        uint8_t *rx = NULL;
        uint32_t txLen = 0, rxLen = 0;

        CLR_RT_HeapBlock *w = stack.Arg1().Dereference();
        if (w != NULL)
        {
            CLR_RT_HeapBlock_Array *a = w[SpanByte::FIELD___array].DereferenceArray();
            if (a != NULL)
            {
                tx = a->GetFirstElement();
                txLen = a->m_numOfElements;
            }
        }
        CLR_RT_HeapBlock *r = stack.Arg2().Dereference();
        if (r != NULL)
        {
            CLR_RT_HeapBlock_Array *a = r[SpanByte::FIELD___array].DereferenceArray();
            if (a != NULL)
            {
                rx = a->GetFirstElement();
                rxLen = a->m_numOfElements;
            }
        }

        uint32_t status = Transfer(addr, tx, txLen, rx, rxLen);

        NANOCLR_CHECK_HRESULT(
            g_CLR_RT_ExecutionEngine.NewObjectFromIndex(top, g_CLR_RT_WellKnownTypes.m_I2cTransferResult));
        CLR_RT_HeapBlock *result = top.Dereference();
        FAULT_ON_NULL(result);
        result[I2cTransferResult::FIELD___status].SetInteger((CLR_UINT32)status);
        result[I2cTransferResult::FIELD___bytesTransferred].SetInteger(
            (CLR_UINT32)(status == I2cTransferStatus_FullTransfer ? txLen + rxLen : 0));
    }
    NANOCLR_NOCLEANUP();
}
