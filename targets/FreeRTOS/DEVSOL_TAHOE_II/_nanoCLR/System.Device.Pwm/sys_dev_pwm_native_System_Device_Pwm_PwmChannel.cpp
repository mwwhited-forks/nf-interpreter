//
// NetMicro, MIT licence (original work). i.MXS PWM in tone mode. Register layout and pin setup follow
// the MC9328MXS reference manual chapter 17 (PWMO (Hz) = PCLK / (PERIOD + 2), PCLK = PERCLK1 16 MHz / divider / prescaler).
// Writes to the PWM registers are ignored while PWMC.EN is clear, so enable first, then period, then sample.
//
#include "sys_dev_pwm_native_target.h"
#include "CPU_GPIO_decl.h"

typedef Library_sys_dev_pwm_native_System_Device_Pwm_PwmChannel PwmChannel;

#define PWM_BASE 0x00208000UL
#define PWM_PWMC (*(volatile uint32_t *)(PWM_BASE + 0x00))
#define PWM_PWMS (*(volatile uint32_t *)(PWM_BASE + 0x04))
#define PWM_PWMP (*(volatile uint32_t *)(PWM_BASE + 0x08))
#define PWM_CNT  (*(volatile uint32_t *)(PWM_BASE + 0x0C))
#define PWMC_SWR 0x00010000UL
#define PWMC_EN  0x00000010UL

#define GPIOA_DDIR (*(volatile uint32_t *)(0x0021C000UL + 0x00))
#define GPIOA_DR   (*(volatile uint32_t *)(0x0021C000UL + 0x1C))
#define GPIOA_GIUS (*(volatile uint32_t *)(0x0021C000UL + 0x20))
#define GPIOA_GPR  (*(volatile uint32_t *)(0x0021C000UL + 0x38))

#define PERCLK1_HZ 16000000UL

static bool s_running = false;
static bool s_inUse = false;

// Programs period, prescaler and sample from the channel's frequency (Hz), duty (1/10000) and polarity.
static void Apply(CLR_RT_HeapBlock *pThis)
{
    uint32_t freq = (uint32_t)pThis[PwmChannel::FIELD___frequency].NumericByRef().s4;
    uint32_t duty = pThis[PwmChannel::FIELD___dutyCycle].NumericByRef().u4;
    int polarity = pThis[PwmChannel::FIELD___polarity].NumericByRef().s4;
    if (freq == 0)
    {
        freq = 1;
    }
    if (duty > PwmChannel::CONST_DutyCycleFactor)
    {
        duty = PwmChannel::CONST_DutyCycleFactor;
    }
    if (polarity == (int)PwmPulsePolarity_ActiveLow)
    {
        duty = PwmChannel::CONST_DutyCycleFactor - duty;
    }

    // divide by 2 (CLKSEL 0) and the smallest prescaler that keeps the period inside 16 bits
    uint32_t presc = 0;
    uint32_t counts = (PERCLK1_HZ / 2) / freq;
    while (counts > 0xFFFD && presc < 127)
    {
        presc++;
        counts = (PERCLK1_HZ / (2 * (presc + 1))) / freq;
    }
    if (counts < 4)
    {
        counts = 4;
    }
    if (counts > 0xFFFD)
    {
        counts = 0xFFFD;
    }
    uint32_t period = counts - 2;
    uint32_t sample = (uint32_t)(((uint64_t)counts * duty) / PwmChannel::CONST_DutyCycleFactor);

    PWM_PWMC = (presc << 8) | PWMC_EN;
    PWM_PWMP = period;
    PWM_PWMS = sample;
}

HRESULT Library_sys_dev_pwm_native_System_Device_Pwm_PwmChannel::NativeInit___VOID(CLR_RT_StackFrame &stack)
{
    (void)stack;
    NANOCLR_HEADER();

    if (s_inUse || CPU_GPIO_PinIsBusy(TAHOE_PWM_PIN))
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_OPERATION);
    }
    s_inUse = true;
    CPU_GPIO_ReservePin(TAHOE_PWM_PIN, true);

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_dev_pwm_native_System_Device_Pwm_PwmChannel::NativeSetDesiredFrequency___VOID__I4(
    CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    int desired;
    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    desired = stack.Arg1().NumericByRef().s4;
    if (desired <= 0 || desired > 4000000)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_INVALID_PARAMETER);
    }
    pThis[FIELD___frequency].NumericByRef().s4 = desired;
    if (s_running)
    {
        Apply(pThis);
    }

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_dev_pwm_native_System_Device_Pwm_PwmChannel::NativeSetActiveDutyCyclePercentage___VOID__R8(
    CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    double d;
    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    d = stack.Arg1().NumericByRef().r8;
    if (d < 0 || d > 1.0)
    {
        NANOCLR_SET_AND_LEAVE(CLR_E_OUT_OF_RANGE);
    }
    pThis[FIELD___dutyCycle].NumericByRef().u4 = (uint32_t)(d * PwmChannel::CONST_DutyCycleFactor);
    if (s_running)
    {
        Apply(pThis);
    }

    NANOCLR_NOCLEANUP();
}

HRESULT Library_sys_dev_pwm_native_System_Device_Pwm_PwmChannel::NativeStart___VOID(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    CLR_RT_HeapBlock *pThis = stack.This();
    FAULT_ON_NULL(pThis);

    PWM_PWMC = PWMC_SWR; // reset, releases itself after a few cycles
    for (int i = 0; i < 1000 && (PWM_PWMC & PWMC_SWR); i++)
    {
    }
    PWM_PWMC = PWMC_EN;
    Apply(pThis);
    // PA2 to its primary function (PWMO): clear GIUS and GPR bit 2
    GPIOA_GIUS &= ~(1u << TAHOE_PWM_PIN);
    GPIOA_GPR &= ~(1u << TAHOE_PWM_PIN);
    s_running = true;

    NANOCLR_NOCLEANUP();
}

static void StopOutput()
{
    PWM_PWMC &= ~PWMC_EN; // output forced low
    // back to a GPIO output driven low
    GPIOA_DR &= ~(1u << TAHOE_PWM_PIN);
    GPIOA_DDIR |= (1u << TAHOE_PWM_PIN);
    GPIOA_GIUS |= (1u << TAHOE_PWM_PIN);
    s_running = false;
}

HRESULT Library_sys_dev_pwm_native_System_Device_Pwm_PwmChannel::NativeStop___VOID(CLR_RT_StackFrame &stack)
{
    (void)stack;
    NANOCLR_HEADER();
    StopOutput();
    NANOCLR_NOCLEANUP_NOLABEL();
}

HRESULT Library_sys_dev_pwm_native_System_Device_Pwm_PwmChannel::DisposeNative___VOID(CLR_RT_StackFrame &stack)
{
    (void)stack;
    NANOCLR_HEADER();
    if (s_running)
    {
        StopOutput();
    }
    if (s_inUse)
    {
        s_inUse = false;
        CPU_GPIO_ReservePin(TAHOE_PWM_PIN, false);
    }
    NANOCLR_NOCLEANUP_NOLABEL();
}

HRESULT Library_sys_dev_pwm_native_System_Device_Pwm_PwmChannel::GetChannel___STATIC__I4__I4__I4(
    CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();

    int pin = stack.Arg0().NumericByRef().s4;
    // one channel (0) on PA2; the timer argument is ignored because there is only one PWM unit
    stack.SetResult_I4(pin == TAHOE_PWM_PIN ? 0 : -1);

    NANOCLR_NOCLEANUP_NOLABEL();
}
