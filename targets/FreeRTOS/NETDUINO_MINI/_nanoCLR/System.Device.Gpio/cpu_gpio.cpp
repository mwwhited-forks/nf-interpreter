//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
// AT91SAM7X parallel I/O controllers: PIOA (pins 0-31) and PIOB (pins 32-63); pin number = port * 32 + bit.
// Polled in/out only: no pin interrupts, no debounce.
#include "sys_dev_gpio_native_target.h"

#define PIO_BASE      0xFFFFF400UL
#define PIO_PORT_SIZE 0x200UL
#define PIO_PER       0x00
#define PIO_OER       0x10
#define PIO_ODR       0x14
#define PIO_SODR      0x30
#define PIO_CODR      0x34
#define PIO_ODSR      0x38
#define PIO_PDSR      0x3C
#define PIO_PUDR      0x60
#define PIO_PUER      0x64
#define GPIO_MAX_PINS 64

static inline volatile uint32_t *Reg(GPIO_PIN pin, uint32_t off)
{
    return (volatile uint32_t *)(PIO_BASE + (pin >> 5) * PIO_PORT_SIZE + off);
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
    return (*Reg(pinNumber, PIO_PDSR) & Bit(pinNumber)) ? GpioPinValue_High : GpioPinValue_Low;
}

void CPU_GPIO_SetPinState(GPIO_PIN pinNumber, GpioPinValue PinState)
{
    *Reg(pinNumber, (PinState == GpioPinValue_High) ? PIO_SODR : PIO_CODR) = Bit(pinNumber);
}

void CPU_GPIO_TogglePinState(GPIO_PIN pinNumber)
{
    CPU_GPIO_SetPinState(pinNumber, (*Reg(pinNumber, PIO_ODSR) & Bit(pinNumber)) ? GpioPinValue_Low : GpioPinValue_High);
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
    if (pinNumber >= GPIO_MAX_PINS)
    {
        return false;
    }
    *Reg(pinNumber, PIO_PER) = Bit(pinNumber);
    *Reg(pinNumber, PIO_ODR) = Bit(pinNumber);
    *Reg(pinNumber, (driveMode == PinMode_InputPullUp) ? PIO_PUER : PIO_PUDR) = Bit(pinNumber);
    return true;
}

bool CPU_GPIO_EnableOutputPin(GPIO_PIN pinNumber, GpioPinValue InitialState, PinMode driveMode)
{
    (void)driveMode;
    if (pinNumber >= GPIO_MAX_PINS)
    {
        return false;
    }
    CPU_GPIO_SetPinState(pinNumber, InitialState);
    *Reg(pinNumber, PIO_PER) = Bit(pinNumber);
    *Reg(pinNumber, PIO_OER) = Bit(pinNumber);
    return true;
}

void CPU_GPIO_DisablePin(GPIO_PIN pinNumber, PinMode driveMode, uint32_t alternateFunction)
{
    (void)driveMode;
    (void)alternateFunction;
    if (pinNumber < GPIO_MAX_PINS)
    {
        *Reg(pinNumber, PIO_ODR) = Bit(pinNumber);
    }
}

bool CPU_GPIO_SetDriveMode(GPIO_PIN pinNumber, PinMode driveMode)
{
    (void)pinNumber;
    return driveMode == PinMode_Input || driveMode == PinMode_InputPullUp || driveMode == PinMode_Output;
}

bool CPU_GPIO_DriveModeSupported(GPIO_PIN pinNumber, PinMode driveMode)
{
    (void)pinNumber;
    return driveMode == PinMode_Input || driveMode == PinMode_InputPullUp || driveMode == PinMode_Output;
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
