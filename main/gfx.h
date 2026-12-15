#pragma once

#include <stdint.h>

#define GFX_BLACK   0x0000
#define GFX_WHITE   0xFFFF
#define GFX_RED     0xF800
#define GFX_GREEN   0x07E0
#define GFX_BLUE    0x001F
#define GFX_YELLOW  0xFFE0
#define GFX_CYAN    0x07FF
#define GFX_MAGENTA 0xF81F
#define GFX_ORANGE  0xFD20
#define GFX_GRAY    0x8410
#define GFX_DGRAY   0x4208
#define GFX_NAVY    0x0010
#define GFX_LGRAY   0xC618

typedef struct {
    uint16_t *buf;
    int w;
    int h;
    uint16_t fg;
} gfx_t;

static inline uint16_t gfx_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
}

void gfx_init(gfx_t *g, uint16_t *buf, int w, int h);
void gfx_set_color(gfx_t *g, uint16_t color);
void gfx_clear(gfx_t *g, uint16_t color);
void gfx_pixel(gfx_t *g, int x, int y);
void gfx_hline(gfx_t *g, int x0, int x1, int y);
void gfx_vline(gfx_t *g, int x, int y0, int y1);
void gfx_line(gfx_t *g, int x0, int y0, int x1, int y1);
void gfx_rect(gfx_t *g, int x, int y, int w, int h);
void gfx_fill_rect(gfx_t *g, int x, int y, int w, int h);
void gfx_circle(gfx_t *g, int cx, int cy, int r);
void gfx_fill_circle(gfx_t *g, int cx, int cy, int r);
void gfx_triangle(gfx_t *g, int x0, int y0, int x1, int y1, int x2, int y2);
void gfx_fill_triangle(gfx_t *g, int x0, int y0, int x1, int y1, int x2, int y2);
int gfx_text_width(const char *s, int scale);
void gfx_text(gfx_t *g, int x, int y, const char *s, int scale);
