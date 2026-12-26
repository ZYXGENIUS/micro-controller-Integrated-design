#include <stdio.h>
#include "stm32f10x.h"
#include "display.h"
#include "OLED_Font.h"

/* SSD1306, PB6 SCL and PB7 SDA, open-drain with board pull-ups. */
#define SCL (1U << 6)
#define SDA (1U << 7)
static unsigned address;

static void line(unsigned pin, int high)
{
    if (high) GPIOB->BSRR = pin;
    else GPIOB->BRR = pin;
    wait_us(2);
}

static int send_byte(unsigned value)
{
    unsigned mask;
    int ack;
    for (mask = 0x80; mask; mask >>= 1) {
        line(SDA, value & mask);
        line(SCL, 1);
        line(SCL, 0);
    }
    line(SDA, 1);
    line(SCL, 1);
    ack = !(GPIOB->IDR & SDA);
    line(SCL, 0);
    return ack;
}

static int write_block(unsigned control, const uint8_t *data, unsigned count)
{
    int ok;
    line(SDA, 0);  /* START, bus idle high */
    line(SCL, 0);
    ok = send_byte(address) && send_byte(control);
    while (ok && count--) ok = send_byte(*data++);
    line(SDA, 0);
    line(SCL, 1);
    line(SDA, 1);  /* STOP */
    return ok;
}

static void show_line(unsigned row, const char *text)
{
    unsigned half, col;
    uint8_t cursor[] = {0xb0, 0, 0x10};
    uint8_t pixels[128];
    if (!address) return;
    for (half = 0; half < 2; ++half) {
        const char *ch = text;
        for (col = 0; col < sizeof(pixels); col += 8) {
            unsigned glyph = *ch ? (unsigned)(*ch++ - ' ') : 0;
            unsigned i;
            for (i = 0; i < 8; ++i)
                pixels[col + i] = OLED_F8x16[glyph][8 * half + i];
        }
        cursor[0] = (uint8_t)(0xb0 + 2 * row + half);
        if (!write_block(0, cursor, sizeof(cursor)) ||
            !write_block(0x40, pixels, sizeof(pixels))) return;
    }
}

void display_init(void)
{
    static const uint8_t setup[] = {
        0xae, 0x20, 0x02, 0xc8, 0x40, 0x81, 0xff, 0xa1, 0xa6, 0xa8,
        0x3f, 0xa4, 0xd3, 0x00, 0xd5, 0xf0, 0xd9, 0x22, 0xda, 0x12,
        0xdb, 0x20, 0x8d, 0x14, 0xaf
    };
    unsigned row;
    GPIOB->BSRR = SCL | SDA;
    GPIOB->CRL = (GPIOB->CRL & 0x00ffffffU) | 0x66000000U;
    wait_us(10);
    if ((GPIOB->IDR & (SCL | SDA)) != (SCL | SDA)) return;
    for (address = 0x78; address <= 0x7a; address += 2) {
        if (write_block(0, setup, sizeof(setup))) {
            for (row = 0; row < 4; ++row) show_line(row, "");
            return;
        }
    }
    address = 0;
}

static void show_distance(unsigned row, const char *label, int mm)
{
    char text[17];
    if (mm > 0) sprintf(text, "%s  %4d mm", label, mm);
    else sprintf(text, "%s    --", label);
    show_line(row, text);
}

void display_range(unsigned row, int mm)
{
    static const char *const label[] = {"L", "C", "R"};
    show_distance(row, label[row], mm);
}

void display_left(int mm)
{
    show_distance(1, "L", mm);
}

void display_status(const char *action, unsigned duty)
{
    char text[17];
    sprintf(text, "%-10s %3u%%", action, duty);
    show_line(3, text);
}

void display_leg(const char *name)
{
    show_line(0, name);
}
