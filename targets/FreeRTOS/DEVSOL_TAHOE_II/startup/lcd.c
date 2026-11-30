// NetMicro, MIT licence (original work). Tahoe-II LCD: board-side framebuffer + minimal drawing.
// The LCDC timing, pin mux and clocks are inherited from the stock firmware (not yet our own init).
#include <stdint.h>
#include "lcd_font.h"

#define LCD_W 320
#define LCD_H 240
#define LCDC_LSSAR (*(volatile uint32_t *)0x00205000)
#define GPIO_D_DR  (*(volatile uint32_t *)0x0021C31C)

static uint16_t lcd_fb[LCD_W * LCD_H] __attribute__((aligned(32)));

uint16_t Lcd_Rgb(int r, int g, int b) { return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); }

void Lcd_Fill(int x0, int y0, int x1, int y1, uint16_t c)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= LCD_W) x1 = LCD_W - 1;
    if (y1 >= LCD_H) y1 = LCD_H - 1;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            lcd_fb[y * LCD_W + x] = c;
}

int Lcd_Text(int x, int y, const char *s, uint16_t c)
{
    for (; *s; s++)
    {
        int g = (unsigned char)*s - 32;
        if (g < 0 || g > 94) g = 0;
        for (int r = 0; r < 16; r++)
            for (int b = 0; b < 16; b++)
                if ((font_rows[g][r] & (0x8000 >> b)) && (unsigned)(x + b) < LCD_W && (unsigned)(y + r) < LCD_H)
                    lcd_fb[(y + r) * LCD_W + x + b] = c;
        x += font_adv[g];
    }
    return x;
}

// Clean D-cache by MVA over the framebuffer so the LCDC DMA sees the pixels, then latch the base.
void Lcd_Present(void)
{
    uintptr_t a = (uintptr_t)lcd_fb;
    for (; a < (uintptr_t)lcd_fb + sizeof(lcd_fb); a += 32)
        __asm volatile("mcr p15, 0, %0, c7, c10, 1" ::"r"(a));
    __asm volatile("mcr p15, 0, %0, c7, c10, 4" ::"r"(0));
    LCDC_LSSAR = (uint32_t)(uintptr_t)lcd_fb;
}

void Lcd_Banner(const char *line1, const char *line2)
{
    Lcd_Fill(0, 0, LCD_W - 1, LCD_H - 1, Lcd_Rgb(0, 0, 48));
    Lcd_Fill(0, 0, LCD_W - 1, 3, Lcd_Rgb(0, 200, 0));
    Lcd_Text(8, 20, line1, Lcd_Rgb(255, 255, 255));
    Lcd_Text(8, 44, line2, Lcd_Rgb(255, 255, 0));
    Lcd_Present();
    GPIO_D_DR |= 0x800; // backlight PD11 on
}
