//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
// i.MXS GPIO (ports A-D, 32 pins each; pin number = port * 32 + bit). Input/output plus pin
// interrupts through the AITC (port A IRQ 11, B 12, C 13, D 62). The chip has no both-edge mode,
// so EDGE_BOTH re-arms the opposite polarity after every event. Debounce is a tick-time filter.
#include "sys_dev_gpio_native_target.h"
#include "FreeRTOS.h"
#include "task.h"

extern "C" void vPortRegisterIrq(uint32_t ulNumber, void (*pxHandler)(void));

#define GPIO_BASE       0x0021C000UL
#define GPIO_PORT_SIZE  0x100UL
#define GPIO_DDIR       0x00
#define GPIO_OCR1       0x04
#define GPIO_OCR2       0x08
#define GPIO_DR         0x1C
#define GPIO_GIUS       0x20
#define GPIO_SSR        0x24
#define GPIO_ICR1       0x28
#define GPIO_ICR2       0x2C
#define GPIO_IMR        0x30
#define GPIO_ISR        0x34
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

struct PinIrq
{
    GPIO_INTERRUPT_SERVICE_ROUTINE isr;
    void *param;
    uint32_t debounceMs;
    uint32_t lastTick;
    uint8_t edge;
    bool used;
};
static PinIrq pinIrq[GPIO_MAX_PINS];
static const uint8_t portIrqNumber[4] = {11, 12, 13, 62};

// ICR code: 0 positive edge, 1 negative edge, 2 positive level, 3 negative level
static void SetIcr(GPIO_PIN pin, uint32_t code)
{
    uint32_t b = pin & 31;
    volatile uint32_t *r = Reg(pin, b < 16 ? GPIO_ICR1 : GPIO_ICR2);
    uint32_t sh = (b & 15) * 2;
    *r = (*r & ~(3u << sh)) | (code << sh);
}

// Port D level-low hook for the ENC28J60 INT line (PD8), used by the lwIP netif. The pin is masked in the
// ISR and re-armed by Tahoe_PortD_LevelRearm once the task has drained the source.
static uint32_t portDHookMask;
static void (*portDHook)(void);
static void PortDIrq(void);

extern "C" void Tahoe_PortD_LevelLowEnable(uint32_t bit, void (*fn)(void))
{
    GPIO_PIN pin = 96 + bit;
    portDHook = fn;
    portDHookMask = 1u << bit;
    *Reg(pin, GPIO_GIUS) |= Bit(pin);
    *Reg(pin, GPIO_DDIR) &= ~Bit(pin);
    SetIcr(pin, 3);
    *Reg(pin, GPIO_ISR) = Bit(pin);
    *Reg(pin, GPIO_IMR) |= Bit(pin);
    vPortRegisterIrq(portIrqNumber[3], PortDIrq);
}

extern "C" void Tahoe_PortD_LevelRearm(void)
{
    GPIO_PIN pin = 96 + 8;
    uint32_t b = portDHookMask;
    SetIcr(pin, 3);
    *Reg(pin, GPIO_ISR) = b;
    *Reg(pin, GPIO_IMR) |= b;
}

static void PortIrq(uint32_t port)
{
    uint32_t base = port * 32;
    volatile uint32_t *isr = (volatile uint32_t *)(GPIO_BASE + port * GPIO_PORT_SIZE + GPIO_ISR);
    uint32_t pending = *isr;
    if (port == 3 && portDHook != NULL && (pending & portDHookMask))
    {
        // The line is not gated by IMR alone: also make the level condition false (INT low -> wait for high)
        // so the ISR flag can be cleared, otherwise the interrupt re-enters forever.
        GPIO_PIN pin = 96 + 8;
        *Reg(pin, GPIO_IMR) &= ~portDHookMask;
        SetIcr(pin, (*Reg(pin, GPIO_SSR) & portDHookMask) ? 3 : 2);
        portDHook();
    }
    *isr = pending;
    for (uint32_t b = 0; b < 32 && pending; b++)
    {
        if (!(pending & (1u << b)))
        {
            continue;
        }
        pending &= ~(1u << b);
        PinIrq &pi = pinIrq[base + b];
        if (!pi.used || pi.isr == NULL)
        {
            continue;
        }
        GPIO_PIN pin = base + b;
        bool state = (*Reg(pin, GPIO_SSR) & Bit(pin)) != 0;
        if (pi.edge == GPIO_INT_EDGE_BOTH)
        {
            SetIcr(pin, state ? 1 : 0); // next event is the opposite transition
        }
        uint32_t now = xTaskGetTickCountFromISR();
        if (pi.debounceMs != 0 && (now - pi.lastTick) < pi.debounceMs)
        {
            continue;
        }
        pi.lastTick = now;
        pi.isr(pin, state, pi.param);
    }
}

static void PortAIrq(void) { PortIrq(0); }
static void PortBIrq(void) { PortIrq(1); }
static void PortCIrq(void) { PortIrq(2); }
static void PortDIrq(void) { PortIrq(3); }
static void (*const portHandlers[4])(void) = {PortAIrq, PortBIrq, PortCIrq, PortDIrq};

static void ArmPinIrq(GPIO_PIN pin, uint8_t edge)
{
    uint32_t port = pin >> 5;
    switch (edge)
    {
        case GPIO_INT_EDGE_LOW:
            SetIcr(pin, 1);
            break;
        case GPIO_INT_EDGE_HIGH:
            SetIcr(pin, 0);
            break;
        case GPIO_INT_EDGE_BOTH:
            SetIcr(pin, (*Reg(pin, GPIO_SSR) & Bit(pin)) ? 1 : 0);
            break;
        case GPIO_INT_LEVEL_HIGH:
            SetIcr(pin, 2);
            break;
        default:
            SetIcr(pin, 3);
            break;
    }
    *Reg(pin, GPIO_ISR) = Bit(pin);
    *Reg(pin, GPIO_IMR) |= Bit(pin);
    vPortRegisterIrq(portIrqNumber[port], portHandlers[port]);
}

static void DisarmPinIrq(GPIO_PIN pin)
{
    *Reg(pin, GPIO_IMR) &= ~Bit(pin);
    *Reg(pin, GPIO_ISR) = Bit(pin);
    pinIrq[pin].used = false;
    pinIrq[pin].isr = NULL;
}

bool CPU_GPIO_Initialize()
{
    memset(pinReserved, 0, sizeof(pinReserved));
    memset(pinIrq, 0, sizeof(pinIrq));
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
    (void)driveMode; // the board has external pull-ups on its inputs; the chip has none internally
    if (pinNumber >= GPIO_MAX_PINS)
    {
        return false;
    }
    DisarmPinIrq(pinNumber);
    *Reg(pinNumber, GPIO_GIUS) |= Bit(pinNumber);
    *Reg(pinNumber, GPIO_DDIR) &= ~Bit(pinNumber);
    if (pinISR != NULL && intEdge != GPIO_INT_NONE)
    {
        PinIrq &pi = pinIrq[pinNumber];
        pi.isr = pinISR;
        pi.param = isrParam;
        pi.debounceMs = debounceTimeMilliseconds;
        pi.lastTick = xTaskGetTickCount() - debounceTimeMilliseconds;
        pi.edge = (uint8_t)intEdge;
        pi.used = true;
        ArmPinIrq(pinNumber, pi.edge);
    }
    return true;
}

bool CPU_GPIO_EnableOutputPin(GPIO_PIN pinNumber, GpioPinValue InitialState, PinMode driveMode)
{
    (void)driveMode;
    if (pinNumber >= GPIO_MAX_PINS)
    {
        return false;
    }
    DisarmPinIrq(pinNumber);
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
        DisarmPinIrq(pinNumber);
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
    return pinNumber < GPIO_MAX_PINS ? pinIrq[pinNumber].debounceMs : 0;
}

bool CPU_GPIO_SetPinDebounce(GPIO_PIN pinNumber, uint32_t debounceTimeMilliseconds)
{
    if (pinNumber >= GPIO_MAX_PINS)
    {
        return false;
    }
    pinIrq[pinNumber].debounceMs = debounceTimeMilliseconds;
    return true;
}
