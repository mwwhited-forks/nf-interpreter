//
// NetMicro, MIT licence (original work). Register facts from the MC9328MXS reference manual and
// the SPI1 bring-up in _lwIP/tahoe_spi1.c (proven on the bench).
//
// System.Device.Spi back end: one bus (SPI1, nanoFramework bus index 0), polled, synchronous.
// The bus is shared with the ENC28J60 and the TSC2046, so every transfer takes the SPI1 lock
// and restores the control register it found. Chip selects are plain GPIO pins (pin number =
// port * 32 + bit), driven here around each transfer.
#include "sys_dev_spi_native_target.h"
#include "tahoe_spi1.h"

#define R32(a)       (*(volatile uint32_t *)(a))
#define SPI_CTRL     R32(0x00213008)
#define GPIO_BASE    0x0021C000UL
#define GPIO_DR(pin) R32(GPIO_BASE + ((pin) >> 5) * 0x100UL + 0x1C)

#define CTRL_XCH     0x100
#define CTRL_MASK    0xFFFFu
// base clock 48 MHz; DATARATE field 0..7 divides by 4 << n
#define SPI_BASE_HZ  48000000UL

static uint32_t RateField(uint32_t hz)
{
    for (uint32_t n = 0; n < 7; n++)
    {
        if (SPI_BASE_HZ / (4UL << n) <= hz)
        {
            return n;
        }
    }
    return 7;
}

static void CsSet(const SPI_DEVICE_CONFIGURATION &c, bool active)
{
    if (c.DeviceChipSelect < 0)
    {
        return;
    }
    uint32_t pin = (uint32_t)c.DeviceChipSelect;
    bool level = active ? c.ChipSelectActiveState : !c.ChipSelectActiveState;
    if (level)
    {
        GPIO_DR(pin) |= (1u << (pin & 31));
    }
    else
    {
        GPIO_DR(pin) &= ~(1u << (pin & 31));
    }
}

static uint32_t BuildCtrl(const SPI_DEVICE_CONFIGURATION &c, uint32_t bits)
{
    uint32_t v = (RateField(c.Clock_RateHz) << 13) | (1u << 10) | (1u << 9) | ((bits - 1) & 0x1F);
    if (c.Spi_Mode == SpiMode_Mode2 || c.Spi_Mode == SpiMode_Mode3)
    {
        v |= (1u << 4); // POL
    }
    if (c.Spi_Mode == SpiMode_Mode1 || c.Spi_Mode == SpiMode_Mode3)
    {
        v |= (1u << 5); // PHA
    }
    return v;
}

bool CPU_SPI_Initialize(uint8_t bus, const SPI_DEVICE_CONFIGURATION &spiDeviceConfig)
{
    (void)spiDeviceConfig;
    if (bus != 0)
    {
        return false;
    }
    Tahoe_Spi1_Init();
    return true;
}

bool CPU_SPI_Uninitialize(uint8_t bus)
{
    (void)bus;
    return true; // the bus stays up: Ethernet and touch share it
}

SPI_OP_STATUS CPU_SPI_OP_Status(uint8_t busIndex, uint32_t deviceHandle)
{
    (void)busIndex;
    (void)deviceHandle;
    return SPI_OP_COMPLETE;
}

HRESULT CPU_SPI_Add_Device(const SPI_DEVICE_CONFIGURATION &spiDeviceConfig, uint32_t &handle)
{
    if (spiDeviceConfig.Spi_Bus != 0 || spiDeviceConfig.BusMode != SpiBusMode_master)
    {
        return CLR_E_INVALID_PARAMETER;
    }
    handle = 1;
    return S_OK;
}

bool CPU_SPI_Remove_Device(uint32_t deviceHandle)
{
    (void)deviceHandle;
    return true;
}

void CPU_SPI_Wait_Busy(uint32_t deviceHandle, SPI_DEVICE_CONFIGURATION &sdev)
{
    (void)deviceHandle;
    (void)sdev;
}

void CPU_SPI_Abort(uint32_t deviceHandle, SPI_DEVICE_CONFIGURATION &sdev)
{
    (void)deviceHandle;
    (void)sdev;
}

// transfers one word of 'bits' bits (8 or 16) and returns what was received
static uint32_t Word(bool wide, uint32_t out)
{
    if (!wide)
    {
        return Tahoe_Spi1_Xfer((uint8_t)out);
    }
    uint32_t hi = Tahoe_Spi1_Xfer((uint8_t)(out >> 8));
    uint32_t lo = Tahoe_Spi1_Xfer((uint8_t)out);
    return (hi << 8) | lo;
}

static HRESULT Run(
    SPI_DEVICE_CONFIGURATION &sdev,
    SPI_WRITE_READ_SETTINGS &swrs,
    const void *wp,
    int32_t wn,
    void *rp,
    int32_t rn,
    bool wide)
{
    if (wn < 0 || rn < 0)
    {
        return CLR_E_INVALID_PARAMETER;
    }
    const uint8_t *w8 = (const uint8_t *)wp;
    const uint16_t *w16 = (const uint16_t *)wp;
    uint8_t *r8 = (uint8_t *)rp;
    uint16_t *r16 = (uint16_t *)rp;

    Tahoe_Spi1_Lock();
    uint32_t saved = SPI_CTRL & CTRL_MASK & ~CTRL_XCH;
    SPI_CTRL = BuildCtrl(sdev, 8); // byte-wise, 16-bit words are sent as two bytes MSB first
    CsSet(sdev, true);

    int32_t total = swrs.fullDuplex ? (wn > rn ? wn : rn) : wn + rn;
    for (int32_t i = 0; i < total; i++)
    {
        uint32_t out = 0;
        int32_t ri = -1;
        if (swrs.fullDuplex)
        {
            if (i < wn)
            {
                out = wide ? w16[i] : w8[i];
            }
            if (i < rn)
            {
                ri = i;
            }
        }
        else
        {
            if (i < wn)
            {
                out = wide ? w16[i] : w8[i];
            }
            else
            {
                ri = i - wn;
            }
        }
        uint32_t in = Word(wide, out);
        if (ri >= 0)
        {
            if (wide)
            {
                r16[ri] = (uint16_t)in;
            }
            else
            {
                r8[ri] = (uint8_t)in;
            }
        }
    }

    CsSet(sdev, false);
    SPI_CTRL = saved;
    Tahoe_Spi1_Unlock();
    return S_OK;
}

HRESULT CPU_SPI_nWrite_nRead(
    uint32_t deviceHandle,
    SPI_DEVICE_CONFIGURATION &sdev,
    SPI_WRITE_READ_SETTINGS &swrs,
    uint8_t *writePtr,
    int32_t writeSize,
    uint8_t *readPtr,
    int32_t readSize)
{
    (void)deviceHandle;
    return Run(sdev, swrs, writePtr, writeSize, readPtr, readSize, false);
}

HRESULT CPU_SPI_nWrite16_nRead16(
    uint32_t deviceHandle,
    SPI_DEVICE_CONFIGURATION &sdev,
    SPI_WRITE_READ_SETTINGS &swrs,
    uint16_t *writePtr,
    int32_t writeSize,
    uint16_t *readPtr,
    int32_t readSize)
{
    (void)deviceHandle;
    return Run(sdev, swrs, writePtr, writeSize, readPtr, readSize, true);
}

uint32_t CPU_SPI_PortsMap()
{
    return 1; // SPI1 only
}

uint32_t CPU_SPI_PortsCount()
{
    return 1;
}

void CPU_SPI_GetPins(uint32_t busIndex, GPIO_PIN &clk, GPIO_PIN &miso, GPIO_PIN &mosi)
{
    if (busIndex == 0)
    {
        clk = 2 * 32 + 14;  // PC14
        miso = 2 * 32 + 16; // PC16
        mosi = 2 * 32 + 17; // PC17
    }
    else
    {
        clk = miso = mosi = GPIO_PIN_NONE;
    }
}

uint32_t CPU_SPI_ChipSelectLineCount(uint32_t busIndex)
{
    (void)busIndex;
    return 128; // any GPIO pin can be a chip select
}

HRESULT CPU_SPI_MinClockFrequency(uint32_t busIndex, int32_t *frequency)
{
    (void)busIndex;
    *frequency = (int32_t)(SPI_BASE_HZ / 512);
    return S_OK;
}

HRESULT CPU_SPI_MaxClockFrequency(uint32_t busIndex, int32_t *frequency)
{
    (void)busIndex;
    *frequency = (int32_t)(SPI_BASE_HZ / 4);
    return S_OK;
}
