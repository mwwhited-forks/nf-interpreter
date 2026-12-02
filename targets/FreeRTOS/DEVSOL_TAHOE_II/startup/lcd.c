// NetMicro, MIT licence (original work). Tahoe-II LCD: own LCDC bring-up, board-side framebuffer, minimal drawing.
//
// Lcd_Init() programs the i.MXS LCDC (0x00205000), the LCD pixel clock divider (PCDR PCLK_DIV2), the Port D pin
// mux for the LCD pins and the PD11 backlight GPIO. It assumes only that the PLLs are already running at 96 MHz
// and SDRAM works (the board startup / JTAG loader provides both; own clock+SDRAM init is a later phase).
// Register values are the ones read back over JTAG from the stock-configured board (2026-11-30, read only),
// decoded with the MC9328MXS Reference Manual chapter 16 (LCDC). No Device Solutions BSP source was used.
#include <stdint.h>
#include "lcd_font.h"

#define LCD_W 320
#define LCD_H 240
#define REG(a) (*(volatile uint32_t *)(a))

// LCDC (MC9328MXS RM 16.4), word access only
#define LCDC_BASE  0x00205000u
#define LCDC_LSSAR REG(LCDC_BASE + 0x00) // screen start address
#define LCDC_LSR   REG(LCDC_BASE + 0x04) // XMAX[25:20] in 16-pixel units | YMAX[9:0]
#define LCDC_LVPWR REG(LCDC_BASE + 0x08) // virtual page width in 32-bit words
#define LCDC_LCPR  REG(LCDC_BASE + 0x0C) // cursor position (cursor off)
#define LCDC_LCWHBR REG(LCDC_BASE + 0x10) // cursor width/height/blink
#define LCDC_LCCMR REG(LCDC_BASE + 0x14) // cursor colour
#define LCDC_LPCR  REG(LCDC_BASE + 0x18) // panel configuration
#define LCDC_LHCR  REG(LCDC_BASE + 0x1C) // horizontal timing
#define LCDC_LVCR  REG(LCDC_BASE + 0x20) // vertical timing
#define LCDC_LPOR  REG(LCDC_BASE + 0x24) // panning offset
#define LCDC_LSCR  REG(LCDC_BASE + 0x28) // Sharp configuration 1 (CLS/PS/REV delays)
#define LCDC_LPCCR REG(LCDC_BASE + 0x2C) // PWM contrast control
#define LCDC_LDCR  REG(LCDC_BASE + 0x30) // DMA control
#define LCDC_LRMCR REG(LCDC_BASE + 0x34) // refresh mode: bit1 LCDC_EN, bit0 SELF_REF
#define LCDC_LICR  REG(LCDC_BASE + 0x38)
#define LCDC_LIER  REG(LCDC_BASE + 0x3C)

// PLL / clock controller
#define PLL_PCDR REG(0x0021B020u)

// GPIO port D (0x0021C300): DDIR 00, OCR1 04, OCR2 08, DR 1C, GIUS 20, GPR 38
#define GPIO_D 0x0021C300u
#define GPIO_D_DDIR REG(GPIO_D + 0x00)
#define GPIO_D_OCR1 REG(GPIO_D + 0x04)
#define GPIO_D_DR   REG(GPIO_D + 0x1C)
#define GPIO_D_GIUS REG(GPIO_D + 0x20)
#define GPIO_D_GPR  REG(GPIO_D + 0x38)

// LCD signals on port D: bit 6 LSCLK, 12 ACD/OE, 13 LP/HSYNC, 14 FLM/VSYNC, 15..30 LD0..LD15.
// Bits 7..10 are ENC28J60 CS/INT and touch CS/IRQ GPIOs on this board, bit 11 (CONTRAST) is the backlight GPIO.
#define LCD_PINS_D ((1u << 6) | 0x7FFFF000u)
#define BACKLIGHT_BIT (1u << 11)

// 320x240 RGB565 TFT, KWH035ST12-F02. PERCLK2 = 96 MHz / (PCLK_DIV2 + 1) = 48 MHz, pixel clock = 48 / (PCD + 1).
#define LPCR_VALUE 0xF8D00088u // TFT, colour, 16-bit bus, 16 bpp, FLM/LP/OE active low, shift clock neg edge, PCD=8 (5.33 MHz)
#define LHCR_VALUE 0x10001104u // H_WIDTH 4, H_WAIT_1 0x11, H_WAIT_2 4  -> 350 clocks per line
#define LVCR_VALUE 0x04001407u // V_WIDTH 1, V_WAIT_1 0x14, V_WAIT_2 7  -> ~268 lines per frame (~57 Hz)

static uint16_t lcd_fb[LCD_W * LCD_H] __attribute__((aligned(32)));
static int lcd_ready;

uint16_t Lcd_Rgb(int r, int g, int b) { return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); }

static void lcd_delay(volatile int n) { while (n-- > 0) {} }

// Clean D-cache by MVA over the framebuffer so the LCDC DMA sees the pixels.
static void lcd_clean_fb(void)
{
    uintptr_t a = (uintptr_t)lcd_fb;
    for (; a < (uintptr_t)lcd_fb + sizeof(lcd_fb); a += 32)
        __asm volatile("mcr p15, 0, %0, c7, c10, 1" ::"r"(a));
    __asm volatile("mcr p15, 0, %0, c7, c10, 4" ::"r"(0));
}

void Lcd_SetBacklight(int on)
{
    if (on) GPIO_D_DR |= BACKLIGHT_BIT; else GPIO_D_DR &= ~BACKLIGHT_BIT;
}

// Own LCDC bring-up. Safe to call more than once; leaves the panel running a black frame, backlight off.
void Lcd_Init(void)
{
    // PD11 backlight: GPIO (GIUS=1), output source = data register (OCR1 field for pin 11 = 0b11), output, off
    GPIO_D_GIUS |= BACKLIGHT_BIT;
    GPIO_D_OCR1 |= 3u << (2 * 11);
    GPIO_D_DR &= ~BACKLIGHT_BIT;
    GPIO_D_DDIR |= BACKLIGHT_BIT;

    // stop the controller (all configuration except SSA must be done while it is disabled)
    LCDC_LRMCR = 0;

    // LCDC_CLK = PERCLK2: PCLK_DIV2 (PCDR bits 7:4) = 1 -> PLL 96 MHz / 2 = 48 MHz (also feeds SPI1, so keep it)
    PLL_PCDR = (PLL_PCDR & ~0xF0u) | (1u << 4);

    // pin mux: LCD pins to the primary (LCD) function, outputs
    GPIO_D_GIUS &= ~LCD_PINS_D;
    GPIO_D_GPR &= ~LCD_PINS_D;
    GPIO_D_DDIR |= LCD_PINS_D;

    // black frame in our framebuffer
    for (int i = 0; i < LCD_W * LCD_H; i++) lcd_fb[i] = 0;
    lcd_clean_fb();

    LCDC_LSSAR = (uint32_t)(uintptr_t)lcd_fb;
    LCDC_LSR = ((LCD_W / 16) << 20) | LCD_H;
    LCDC_LVPWR = LCD_W * 16 / 32; // words per line at 16 bpp
    LCDC_LCPR = 0;                // cursor disabled
    LCDC_LCWHBR = 0x010100FFu;
    LCDC_LCCMR = 0;
    LCDC_LPCR = LPCR_VALUE;
    LCDC_LHCR = LHCR_VALUE;
    LCDC_LVCR = LVCR_VALUE;
    LCDC_LPOR = 0;
    LCDC_LSCR = 0x04000373u;      // reset value, Sharp CLS/PS/REV signals are not used on this panel
    LCDC_LPCCR = 0;               // PWM contrast off (CONTRAST pin PD11 is the backlight GPIO)
    LCDC_LDCR = 0x00030008u;      // dynamic burst, high mark 3, trigger mark 8 (RM recommendation for SDRAM)
    LCDC_LICR = 0;
    LCDC_LIER = 0;

    LCDC_LRMCR = 2;               // LCDC_EN
    lcd_delay(20000);
    lcd_ready = 1;
}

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

// one-pixel outline of the rectangle (x0,y0)-(x1,y1) inclusive
void Lcd_Rect(int x0, int y0, int x1, int y1, uint16_t c)
{
    Lcd_Fill(x0, y0, x1, y0, c);
    Lcd_Fill(x0, y1, x1, y1, c);
    Lcd_Fill(x0, y0, x0, y1, c);
    Lcd_Fill(x1, y0, x1, y1, c);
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

// Clean the D-cache so the LCDC DMA sees the pixels, then latch the base.
// Weak: returns the DHCP address in network byte order (0 = none). _lwIP/ethernetif.c overrides it.
__attribute__((weak)) uint32_t Tahoe_NetIp(void) { return 0; }

static void lcd_draw_ip(void)
{
    uint32_t ip = Tahoe_NetIp();
    char b[24];
    int n = 0;
    const char *pre = ip ? "IP " : "IP none";
    while (*pre) b[n++] = *pre++;
    if (ip)
    {
        for (int i = 0; i < 4; i++)
        {
            unsigned v = (ip >> (8 * i)) & 0xFF;
            if (v >= 100) b[n++] = '0' + v / 100;
            if (v >= 10) b[n++] = '0' + (v / 10) % 10;
            b[n++] = '0' + v % 10;
            if (i < 3) b[n++] = '.';
        }
    }
    b[n] = 0;
    Lcd_Fill(0, LCD_H - 20, LCD_W - 1, LCD_H - 1, Lcd_Rgb(0, 0, 48));
    Lcd_Text(8, LCD_H - 20, b, Lcd_Rgb(0, 255, 255));
}

void Lcd_Present(void)
{
    lcd_draw_ip();
    lcd_clean_fb();
    LCDC_LSSAR = (uint32_t)(uintptr_t)lcd_fb;
}

void Lcd_Banner(const char *line1, const char *line2)
{
    if (!lcd_ready) Lcd_Init();
    Lcd_Fill(0, 0, LCD_W - 1, LCD_H - 1, Lcd_Rgb(0, 0, 48));
    Lcd_Fill(0, 0, LCD_W - 1, 3, Lcd_Rgb(0, 200, 0));
    Lcd_Text(8, 20, line1, Lcd_Rgb(255, 255, 255));
    Lcd_Text(8, 44, line2, Lcd_Rgb(255, 255, 0));
    { uint32_t cr; __asm volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(cr)); Lcd_Text(8, 68, (cr & 5) == 5 ? "[mmu] MMU+Dcache ON" : "[mmu] MMU off", Lcd_Rgb(0, 255, 0)); }
    Lcd_Present();
    Lcd_SetBacklight(1);
}
