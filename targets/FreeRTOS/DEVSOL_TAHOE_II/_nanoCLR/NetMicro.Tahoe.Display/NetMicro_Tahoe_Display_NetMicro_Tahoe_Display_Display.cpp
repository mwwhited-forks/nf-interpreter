//
// NetMicro, MIT licence (original work). Implementation of the stubs generated for NetMicro.Tahoe.Display.
// Drawing goes to the board-side framebuffer in startup/lcd.c (own LCDC init, RGB565 320x240).
//

#include "NetMicro_Tahoe_Display.h"
#include "NetMicro_Tahoe_Display_NetMicro_Tahoe_Display_Display.h"

extern "C"
{
    void Lcd_Init(void);
    void Lcd_Fill(int x0, int y0, int x1, int y1, uint16_t c);
    void Lcd_Rect(int x0, int y0, int x1, int y1, uint16_t c);
    int Lcd_Text(int x, int y, const char *s, uint16_t c);
    void Lcd_Present(void);
    void Lcd_SetBacklight(int on);
}

using namespace NetMicro_Tahoe_Display::NetMicro_Tahoe_Display;

void Display::Fill(signed int x, signed int y, signed int w, signed int h, uint16_t color, HRESULT &hr)
{
    (void)hr;
    if (w > 0 && h > 0)
    {
        Lcd_Fill(x, y, x + w - 1, y + h - 1, color);
    }
}

void Display::DrawRect(signed int x, signed int y, signed int w, signed int h, uint16_t color, HRESULT &hr)
{
    (void)hr;
    if (w > 0 && h > 0)
    {
        Lcd_Rect(x, y, x + w - 1, y + h - 1, color);
    }
}

signed int Display::DrawText(signed int x, signed int y, const char *text, uint16_t color, HRESULT &hr)
{
    (void)hr;
    return (text != NULL) ? Lcd_Text(x, y, text, color) : x;
}

void Display::Present(HRESULT &hr)
{
    (void)hr;
    Lcd_Present();
}

void Display::SetBacklight(bool on, HRESULT &hr)
{
    (void)hr;
    Lcd_SetBacklight(on ? 1 : 0);
}
