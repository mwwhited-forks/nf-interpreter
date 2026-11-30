// NetMicro, MIT licence (original work). Register facts from the MC9328MXS reference manual,
// values proven on the bench with devices/tahoe-ii/enet-net (SPI1 3 MHz, mode 0).
#include "FreeRTOS.h"
#include "semphr.h"
#include "tahoe_spi1.h"

#define R32(a) (*(volatile uint32_t *)(a))
#define PORTA 0x0021C000u
#define PORTC 0x0021C200u
#define PORTD 0x0021C300u
#define DDIR(p) R32((p) + 0x00)
#define OCR1(p) R32((p) + 0x04)
#define DR(p)   R32((p) + 0x1C)
#define GIUS(p) R32((p) + 0x20)
#define GPR(p)  R32((p) + 0x38)
#define SPI_RX   R32(0x00213000)
#define SPI_TX   R32(0x00213004)
#define SPI_CTRL R32(0x00213008)
#define SPI_INT  R32(0x0021300C)
#define SPI_RST  R32(0x0021301C)

volatile uint32_t g_tahoeSpi1Errors;
static SemaphoreHandle_t s_lock;
static int s_inited;

void Tahoe_Spi1_Init(void)
{
    if (s_inited)
    {
        return;
    }
    taskENTER_CRITICAL();
    if (!s_inited)
    {
        // park the other slaves' chip selects high (shared MISO): SD CS PA9, touch CS PD9; ENC28J60 CS PD7 high
        OCR1(PORTA) |= (3u << 18);
        GIUS(PORTA) |= (1u << 9);
        DR(PORTA) |= (1u << 9);
        DDIR(PORTA) |= (1u << 9);
        OCR1(PORTD) |= (3u << 18) | (3u << 14);
        GIUS(PORTD) |= (1u << 9) | (1u << 7);
        DR(PORTD) |= (1u << 9) | (1u << 7);
        DDIR(PORTD) |= (1u << 9) | (1u << 7);
        DDIR(PORTD) &= ~(1u << 8); // ENC28J60 INT input

        // SCLK PC14, MISO PC16, MOSI PC17 to the SPI1 primary function
        GIUS(PORTC) &= ~((1u << 14) | (1u << 16) | (1u << 17));
        GPR(PORTC) &= ~((1u << 14) | (1u << 16) | (1u << 17));
        DDIR(PORTC) = (DDIR(PORTC) | (1u << 14) | (1u << 17)) & ~(1u << 16);
        SPI_RST = 1;
        for (volatile int i = 0; i < 2000; i++)
        {
        }
        SPI_CTRL = (2u << 13) | (1u << 10) | (1u << 9) | 7u; // /16, master, enable, mode 0, 8 bit
        s_lock = xSemaphoreCreateRecursiveMutex();
        s_inited = 1;
    }
    taskEXIT_CRITICAL();
}

void Tahoe_Spi1_Lock(void)
{
    xSemaphoreTakeRecursive(s_lock, portMAX_DELAY);
}

void Tahoe_Spi1_Unlock(void)
{
    xSemaphoreGiveRecursive(s_lock);
}

uint8_t Tahoe_Spi1_Xfer(uint8_t b)
{
    uint32_t n = 0;
    SPI_TX = b;
    SPI_CTRL |= 0x100; // XCH
    while (SPI_CTRL & 0x100)
    {
        if (++n > 200000)
        {
            g_tahoeSpi1Errors++;
            return 0xEE;
        }
    }
    n = 0;
    while (!(SPI_INT & 8)) // RR
    {
        if (++n > 200000)
        {
            g_tahoeSpi1Errors++;
            return 0xEE;
        }
    }
    return (uint8_t)SPI_RX;
}
