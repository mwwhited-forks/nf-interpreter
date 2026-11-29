//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
// i.MXS GPIO (ports A-D, 32 pins each; pin number = port * 32 + bit). Polled in/out only for
// now: no pin interrupts, no debounce.
#include "sys_dev_gpio_native_target.h"

#define GPIO_BASE       0x0021C000UL
#define GPIO_PORT_SIZE  0x100UL
#define GPIO_DDIR       0x00
#define GPIO_OCR1       0x04
#define GPIO_OCR2       0x08
#define GPIO_DR         0x1C
#define GPIO_GIUS       0x20
#define GPIO_SSR        0x24
#define GPIO_MAX_PINS   128

static inline volatile uint32_t *Reg(GPIO_PIN pin, uint32_t off)
{
    return (volatile uint32_t *)(GPIO_BASE + (pin >> 5) * GPIO_PORT_SIZE + off);
}

static inline uint32_t Bit(GPIO_PIN pin)
{
    return 1u << (pin & 31);
}

static uint32_t pinReserved[GPIO_MAX_PINS / 32];

bool CPU_GPIO_Initialize()
{
    memset(pinReserved, 0, sizeof(pinReserved));
    return true;
}

bool CPU_GPIO_Uninitialize()
{
    return true;
}

bool CPU_GPIO_ReservePin(GPIO_PIN pinNumber, bool fReserve)
{
    if (pinNumber >= GPIO_MAX_PINS)
    {
        return false;
    }
    if (fReserve)
    {
        pinReserved[pinNumber >> 5] |= Bit(pinNumber);
    }
    else
    {
        pinReserved[pinNumber >> 5] &= ~Bit(pinNumber);
    }
    return true;
}

bool CPU_GPIO_PinIsBusy(GPIO_PIN pinNumber)
{
    return pinNumber < GPIO_MAX_PINS && (pinReserved[pinNumber >> 5] & Bit(pinNumber)) != 0;
}

int32_t CPU_GPIO_GetPinCount()
{
    return GPIO_MAX_PINS;
}

GpioPinValue CPU_GPIO_GetPinState(GPIO_PIN pinNumber)
{
    return (*Reg(pinNumber, GPIO_SSR) & Bit(pinNumber)) ? GpioPinValue_High : GpioPinValue_Low;
}

void CPU_GPIO_SetPinState(GPIO_PIN pinNumber, GpioPinValue PinState)
{
    if (PinState == GpioPinValue_High)
    {
        *Reg(pinNumber, GPIO_DR) |= Bit(pinNumber);
    }
    else
    {
        *Reg(pinNumber, GPIO_DR) &= ~Bit(pinNumber);
    }
}

void CPU_GPIO_TogglePinState(GPIO_PIN pinNumber)
{
    *Reg(pinNumber, GPIO_DR) ^= Bit(pinNumber);
}

bool CPU_GPIO_EnableInputPin(
    GPIO_PIN pinNumber,
    uint32_t debounceTimeMilliseconds,
    GPIO_INTERRUPT_SERVICE_ROUTINE pinISR,
    void *isrParam,
    GPIO_INT_EDGE intEdge,
    PinMode driveMode)
{
    (void)debounceTimeMilliseconds;
    (void)pinISR;
    (void)isrParam;
    (void)intEdge;
    (void)driveMode;
    if (pinNumber >= GPIO_MAX_PINS)
    {
        return false;
    }
    *Reg(pinNumber, GPIO_GIUS) |= Bit(pinNumber);
    *Reg(pinNumber, GPIO_DDIR) &= ~Bit(pinNumber);
    return true;
}

bool CPU_GPIO_EnableOutputPin(GPIO_PIN pinNumber, GpioPinValue InitialState, PinMode driveMode)
{
    (void)driveMode;
    if (pinNumber >= GPIO_MAX_PINS)
    {
        return false;
    }
    // output source = data register (OCR 0b11, two bits per pin: OCR1 pins 0-15, OCR2 pins 16-31)
    *Reg(pinNumber, ((pinNumber & 31) < 16) ? GPIO_OCR1 : GPIO_OCR2) |= 3u << (((pinNumber & 15)) * 2);
    CPU_GPIO_SetPinState(pinNumber, InitialState);
    *Reg(pinNumber, GPIO_GIUS) |= Bit(pinNumber);
    *Reg(pinNumber, GPIO_DDIR) |= Bit(pinNumber);
    return true;
}

void CPU_GPIO_DisablePin(GPIO_PIN pinNumber, PinMode driveMode, uint32_t alternateFunction)
{
    (void)driveMode;
    (void)alternateFunction;
    if (pinNumber < GPIO_MAX_PINS)
    {
        *Reg(pinNumber, GPIO_DDIR) &= ~Bit(pinNumber);
    }
}

bool CPU_GPIO_SetDriveMode(GPIO_PIN pinNumber, PinMode driveMode)
{
    (void)pinNumber;
    return driveMode == PinMode_Input || driveMode == PinMode_Output;
}

bool CPU_GPIO_DriveModeSupported(GPIO_PIN pinNumber, PinMode driveMode)
{
    (void)pinNumber;
    return driveMode == PinMode_Input || driveMode == PinMode_Output;
}

uint32_t CPU_GPIO_GetPinDebounce(GPIO_PIN pinNumber)
{
    (void)pinNumber;
    return 0;
}

bool CPU_GPIO_SetPinDebounce(GPIO_PIN pinNumber, uint32_t debounceTimeMilliseconds)
{
    (void)pinNumber;
    (void)debounceTimeMilliseconds;
    return false;
}
