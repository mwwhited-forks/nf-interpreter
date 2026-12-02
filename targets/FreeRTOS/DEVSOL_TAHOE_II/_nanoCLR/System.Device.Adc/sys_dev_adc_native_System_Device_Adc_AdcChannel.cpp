//
// NetMicro, MIT licence (original work). TSC2046 single-ended conversions over the shared SPI1 bus, see
// _nanoCLR/NetMicro.Tahoe.Touch for the same bus use. Control byte: S=1, A2..A0, 12 bit, SER=1, PD=11
// (internal reference and ADC on), so AUX reads 0 to 2.5 V full scale and VBAT reads (Vin/4) against 2.5 V.
//
#include "sys_dev_adc_native_target.h"

extern "C"
{
    void Tahoe_Spi1_Lock(void) __attribute__((weak));
    void Tahoe_Spi1_Unlock(void) __attribute__((weak));
    uint8_t Tahoe_Spi1_Xfer(uint8_t b) __attribute__((weak));
}

#define PORTD_DR  (*(volatile uint32_t *)(0x0021C300UL + 0x1C))
#define SPI1_CTRL (*(volatile uint32_t *)(0x00213008UL))

static const uint8_t c_command[TAHOE_ADC_CHANNEL_COUNT] = {0xE7 /*AUX*/, 0xA7 /*VBAT*/, 0x87 /*TEMP0*/, 0xF7 /*TEMP1*/};

static int Convert(uint8_t cmd)
{
    Tahoe_Spi1_Xfer(cmd);
    uint32_t hi = Tahoe_Spi1_Xfer(0);
    uint32_t lo = Tahoe_Spi1_Xfer(0);
    return (int)((((hi << 8) | lo) >> 3) & 0xFFF);
}

HRESULT Library_sys_dev_adc_native_System_Device_Adc_AdcChannel::NativeReadValue___I4(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    int channel;
    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    channel = pThis[FIELD___channelNumber].NumericByRef().s4;
    if (channel < 0 || channel >= TAHOE_ADC_CHANNEL_COUNT)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }
    if (Tahoe_Spi1_Xfer == NULL)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_NOT_SUPPORTED);
    }

    {
        Tahoe_Spi1_Lock();
        uint32_t saved = SPI1_CTRL;
        SPI1_CTRL = (saved & ~(7u << 13)) | (3u << 13); // /32 = 1.5 MHz
        PORTD_DR &= ~(1u << 9);
        Convert(c_command[channel]); // first conversion lets the internal reference settle
        int value = Convert(c_command[channel]);
        PORTD_DR |= (1u << 9);
        SPI1_CTRL = saved;
        Tahoe_Spi1_Unlock();
        stack.SetResult_I4(value);
    }

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_dev_adc_native_System_Device_Adc_AdcChannel::NativeDisposeChannel___VOID(CLR_RT_StackFrame &stack)
{
    (void)stack;
    NANOCLR_HEADER();
    NANOCLR_NOCLEANUP_NOLABEL();
}
