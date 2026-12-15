#include <stdlib.h>

#include "font8x8_basic.h"
#include "gfx.h"

void gfx_init(gfx_t *g, uint16_t *buf, int w, int h)
{
    g->buf = buf;
    g->w = w;
    g->h = h;
    g->fg = GFX_WHITE;
}

void gfx_set_color(gfx_t *g, uint16_t color)
{
    g->fg = color;
}

void gfx_clear(gfx_t *g, uint16_t color)
{
    uint16_t *p = g->buf;
    uint16_t *end = p + (g->w * g->h);
    while (p < end) {
        *p++ = color;
    }
}

void gfx_pixel(gfx_t *g, int x, int y)
{
    if ((unsigned)x >= (unsigned)g->w || (unsigned)y >= (unsigned)g->h) {
        return;
    }
    g->buf[(y * g->w) + x] = g->fg;
}

void gfx_hline(gfx_t *g, int x0, int x1, int y)
{
    if (y < 0 || y >= g->h) {
        return;
    }
    if (x0 > x1) {
        int tmp = x0;
        x0 = x1;
        x1 = tmp;
    }
    if (x1 < 0 || x0 >= g->w) {
        return;
    }
    if (x0 < 0) {
        x0 = 0;
    }
    if (x1 >= g->w) {
        x1 = g->w - 1;
    }

    uint16_t *row = g->buf + (y * g->w) + x0;
    for (int x = x0; x <= x1; x++) {
        *row++ = g->fg;
    }
}

void gfx_vline(gfx_t *g, int x, int y0, int y1)
{
    if (y0 > y1) {
        int tmp = y0;
        y0 = y1;
        y1 = tmp;
    }
    for (int y = y0; y <= y1; y++) {
        gfx_pixel(g, x, y);
    }
}

void gfx_line(gfx_t *g, int x0, int y0, int x1, int y1)
{
    int dx = abs(x1 - x0);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        gfx_pixel(g, x0, y0);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = err * 2;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void gfx_fill_rect(gfx_t *g, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    int x1 = x + w - 1;
    int y1 = y + h - 1;
    for (int row = y; row <= y1; row++) {
        gfx_hline(g, x, x1, row);
    }
}

void gfx_rect(gfx_t *g, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    int x1 = x + w - 1;
    int y1 = y + h - 1;
    gfx_hline(g, x, x1, y);
    gfx_hline(g, x, x1, y1);
    gfx_vline(g, x, y, y1);
    gfx_vline(g, x1, y, y1);
}

void gfx_circle(gfx_t *g, int cx, int cy, int r)
{
    if (r < 0) {
        return;
    }
    int x = r;
    int y = 0;
    int err = 1 - x;
    while (x >= y) {
        gfx_pixel(g, cx + x, cy + y);
        gfx_pixel(g, cx + y, cy + x);
        gfx_pixel(g, cx - y, cy + x);
        gfx_pixel(g, cx - x, cy + y);
        gfx_pixel(g, cx - x, cy - y);
        gfx_pixel(g, cx - y, cy - x);
        gfx_pixel(g, cx + y, cy - x);
        gfx_pixel(g, cx + x, cy - y);
        y++;
        if (err < 0) {
            err += (2 * y) + 1;
        } else {
            x--;
            err += (2 * (y - x)) + 1;
        }
    }
}

void gfx_fill_circle(gfx_t *g, int cx, int cy, int r)
{
    if (r < 0) {
        return;
    }
    int r2 = r * r;
    for (int y = -r; y <= r; y++) {
        int span = 0;
        while (((span + 1) * (span + 1)) + (y * y) <= r2) {
            span++;
        }
        gfx_hline(g, cx - span, cx + span, cy + y);
    }
}

static int32_t edge(int ax, int ay, int bx, int by, int px, int py)
{
    return ((int32_t)(bx - ax) * (py - ay)) - ((int32_t)(by - ay) * (px - ax));
}

void gfx_fill_triangle(gfx_t *g, int x0, int y0, int x1, int y1, int x2, int y2)
{
    int32_t area = edge(x0, y0, x1, y1, x2, y2);
    if (area == 0) {
        return;
    }
    int32_t sign = (area > 0) ? 1 : -1;

    int minx = x0;
    int maxx = x0;
    int miny = y0;
    int maxy = y0;
    if (x1 < minx) {
        minx = x1;
    }
    if (x2 < minx) {
        minx = x2;
    }
    if (x1 > maxx) {
        maxx = x1;
    }
    if (x2 > maxx) {
        maxx = x2;
    }
    if (y1 < miny) {
        miny = y1;
    }
    if (y2 < miny) {
        miny = y2;
    }
    if (y1 > maxy) {
        maxy = y1;
    }
    if (y2 > maxy) {
        maxy = y2;
    }
    if (minx < 0) {
        minx = 0;
    }
    if (miny < 0) {
        miny = 0;
    }
    if (maxx >= g->w) {
        maxx = g->w - 1;
    }
    if (maxy >= g->h) {
        maxy = g->h - 1;
    }

    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            if ((edge(x0, y0, x1, y1, x, y) * sign) >= 0 &&
                (edge(x1, y1, x2, y2, x, y) * sign) >= 0 &&
                (edge(x2, y2, x0, y0, x, y) * sign) >= 0) {
                gfx_pixel(g, x, y);
            }
        }
    }
}

void gfx_triangle(gfx_t *g, int x0, int y0, int x1, int y1, int x2, int y2)
{
    gfx_line(g, x0, y0, x1, y1);
    gfx_line(g, x1, y1, x2, y2);
    gfx_line(g, x2, y2, x0, y0);
}

int gfx_text_width(const char *s, int scale)
{
    if (scale < 1) {
        scale = 1;
    }
    int n = 0;
    while (s[n] != '\0') {
        n++;
    }
    return n * 8 * scale;
}

void gfx_text(gfx_t *g, int x, int y, const char *s, int scale)
{
    if (scale < 1) {
        scale = 1;
    }
    int cx = x;
    for (const char *p = s; *p != '\0'; p++) {
        unsigned char ch = (unsigned char)*p;
        if (ch < 32 || ch > 126) {
            ch = '?';
        }
        const uint8_t *glyph = font8x8_basic[ch];
        for (int row = 0; row < 8; row++) {
            uint8_t bits = glyph[row];
            for (int col = 0; col < 8; col++) {
                if ((bits & (1U << col)) == 0) {
                    continue;
                }
                int px = cx + (col * scale);
                int py = y + (row * scale);
                if (scale == 1) {
                    gfx_pixel(g, px, py);
                } else {
                    gfx_fill_rect(g, px, py, scale, scale);
                }
            }
        }
        cx += 8 * scale;
    }
}
