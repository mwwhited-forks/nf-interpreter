//
// NetMicro, MIT licence (original work). Native side of NetMicro.Tahoe.Touch.
// TSC2046 (schematic part ADS7846N) on the shared SPI1 bus: CS PD9, PENIRQ PD10 (active low).
// The bus, the chip-select parking and the lock come from _lwIP/tahoe_spi1.c (shared with the ENC28J60);
// the pen interrupt goes through the target's System.Device.Gpio support (cpu_gpio.cpp), and both
// panel pins are reserved there so managed GpioController cannot open them.
//

#include "NetMicro_Tahoe_Touch.h"
#include "NetMicro_Tahoe_Touch_NetMicro_Tahoe_Touch_Touch.h"
#include "CPU_GPIO_decl.h"

extern "C"
{
    // weak: the bus driver is linked with the networking support; without it Initialize reports not supported
    void Tahoe_Spi1_Init(void) __attribute__((weak));
    void Tahoe_Spi1_Lock(void) __attribute__((weak));
    void Tahoe_Spi1_Unlock(void) __attribute__((weak));
    uint8_t Tahoe_Spi1_Xfer(uint8_t b) __attribute__((weak));
}

using namespace NetMicro_Tahoe_Touch::NetMicro_Tahoe_Touch;

#define PORTD_DR      (*(volatile uint32_t *)(0x0021C300UL + 0x1C))
#define SPI1_CTRL     (*(volatile uint32_t *)(0x00213008UL))
#define PIN_TOUCH_CS  (3 * 32 + 9)
#define PIN_PENIRQ    (3 * 32 + 10)
#define CMD_X         0xD0
#define CMD_Y         0x90
#define CMD_Z1        0xB0
#define CMD_Z2        0xC0
#define PRESSURE_MIN  64 // Z1 raw reading above this counts as touched (uncalibrated default)

static bool s_initialized = false;
static volatile uint32_t s_penEdges = 0;
static int s_raw[4];

static void PenIsr(GPIO_PIN pin, bool state, void *arg)
{
    (void)pin;
    (void)state;
    (void)arg;
    s_penEdges = s_penEdges + 1;
}

static int Convert(uint8_t cmd)
{
    Tahoe_Spi1_Xfer(cmd);
    uint32_t hi = Tahoe_Spi1_Xfer(0);
    uint32_t lo = Tahoe_Spi1_Xfer(0);
    return (int)((((hi << 8) | lo) >> 3) & 0xFFF);
}

void Touch::Initialize(HRESULT &hr)
{
    if (s_initialized)
    {
        return;
    }
    if (Tahoe_Spi1_Init == NULL || Tahoe_Spi1_Xfer == NULL)
    {
        hr = CLR_E_NOT_SUPPORTED;
        return;
    }
    Tahoe_Spi1_Init();
    CPU_GPIO_ReservePin(PIN_TOUCH_CS, true);
    CPU_GPIO_ReservePin(PIN_PENIRQ, true);
    s_penEdges = 0;
    CPU_GPIO_EnableInputPin(PIN_PENIRQ, 0, PenIsr, NULL, GPIO_INT_EDGE_LOW, PinMode_Input);
    s_initialized = true;
}

bool Touch::IsPenDown(HRESULT &hr)
{
    (void)hr;
    return CPU_GPIO_GetPinState(PIN_PENIRQ) == GpioPinValue_Low;
}

bool Touch::Sample(HRESULT &hr)
{
    (void)hr;
    if (!s_initialized)
    {
        return false;
    }
    Tahoe_Spi1_Lock();
    uint32_t saved = SPI1_CTRL;
    SPI1_CTRL = (saved & ~(7u << 13)) | (3u << 13); // /32 = 1.5 MHz, inside the TSC2046 limit (bus default is /16)
    PORTD_DR &= ~(1u << 9);
    s_raw[0] = Convert(CMD_X);
    s_raw[1] = Convert(CMD_Y);
    s_raw[2] = Convert(CMD_Z1);
    s_raw[3] = Convert(CMD_Z2);
    PORTD_DR |= (1u << 9);
    SPI1_CTRL = saved;
    Tahoe_Spi1_Unlock();
    return s_raw[2] > PRESSURE_MIN && IsPenDown(hr);
}

signed int Touch::GetRaw(signed int channel, HRESULT &hr)
{
    (void)hr;
    return (channel >= 0 && channel < 4) ? s_raw[channel] : 0;
}

signed int Touch::PenDownCount(HRESULT &hr)
{
    (void)hr;
    return (signed int)s_penEdges;
}
