//
// NetMicro, MIT licence (original work). See sys_dev_adc_native_target.h for the channel map.
//
#include "sys_dev_adc_native_target.h"
#include "CPU_GPIO_decl.h"

extern "C"
{
    // weak: the bus driver is linked with the networking support
    void Tahoe_Spi1_Init(void) __attribute__((weak));
}

#define PIN_TOUCH_CS (3 * 32 + 9)

HRESULT Library_sys_dev_adc_native_System_Device_Adc_AdcController::NativeOpenChannel___VOID__I4(
    CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    int channel = stack.Arg1().NumericByRef().s4;
    if (channel < 0 || channel >= TAHOE_ADC_CHANNEL_COUNT)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }
    if (Tahoe_Spi1_Init == NULL)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_NOT_SUPPORTED);
    }
    Tahoe_Spi1_Init();
    CPU_GPIO_ReservePin(PIN_TOUCH_CS, true);

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_dev_adc_native_System_Device_Adc_AdcController::NativeGetChannelCount___I4(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();
    stack.SetResult_I4(TAHOE_ADC_CHANNEL_COUNT);
    NANOCLR_NOCLEANUP_NOLABEL();
}

HRESULT Library_sys_dev_adc_native_System_Device_Adc_AdcController::NativeGetMaxValue___I4(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();
    stack.SetResult_I4(4095);
    NANOCLR_NOCLEANUP_NOLABEL();
}

HRESULT Library_sys_dev_adc_native_System_Device_Adc_AdcController::NativeGetMinValue___I4(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();
    stack.SetResult_I4(0);
    NANOCLR_NOCLEANUP_NOLABEL();
}

HRESULT Library_sys_dev_adc_native_System_Device_Adc_AdcController::NativeIsChannelModeSupported___BOOLEAN__I4(
    CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();
    stack.SetResult_Boolean(stack.Arg1().NumericByRef().s4 == (int)AdcChannelMode_SingleEnded);
    NANOCLR_NOCLEANUP_NOLABEL();
}

HRESULT Library_sys_dev_adc_native_System_Device_Adc_AdcController::NativeGetResolutionInBits___I4(
    CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();
    stack.SetResult_I4(12);
    NANOCLR_NOCLEANUP_NOLABEL();
}

HRESULT Library_sys_dev_adc_native_System_Device_Adc_AdcController::NativeInit___VOID(CLR_RT_StackFrame &stack)
{
    (void)stack;
    NANOCLR_HEADER();
    NANOCLR_NOCLEANUP_NOLABEL();
}
