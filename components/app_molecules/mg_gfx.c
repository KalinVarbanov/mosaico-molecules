// SPDX-License-Identifier: Apache-2.0
#include "mg_gfx.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define CAP_CENTER 0.36f    /* Inter cap height / 2, in em: centres capitals on y */

void mg_gfx_init(mg_gfx_t *g, uint16_t *px, int stride, int x0, int y0, int w, int h)
{
    g->px = px;
    g->stride = stride;
    g->x0 = x0;
    g->y0 = y0;
    g->cx0 = x0;
    g->cy0 = y0;
    g->cx1 = x0 + w;
    g->cy1 = y0 + h;
}

void mg_gfx_clip(mg_gfx_t *g, int x, int y, int w, int h)
{
    if (x > g->cx0) g->cx0 = x;
    if (y > g->cy0) g->cy0 = y;
    if (x + w < g->cx1) g->cx1 = x + w;
    if (y + h < g->cy1) g->cy1 = y + h;
}

uint32_t mg_mix(uint32_t a, uint32_t b, float t)
{
    uint32_t out = 0;
    for (int s = 0; s <= 16; s += 8) {
        const float va = (float)((a >> s) & 255), vb = (float)((b >> s) & 255);
        int v = (int)(va + (vb - va) * t + 0.5f);
        v = v < 0 ? 0 : v > 255 ? 255 : v;
        out |= (uint32_t)v << s;
    }
    return out;
}

float mg_luma(uint32_t c)
{
    return (0.299f * (float)(c >> 16) + 0.587f * (float)((c >> 8) & 255) + 0.114f * (float)(c & 255)) / 255.0f;
}

static inline uint16_t *at(const mg_gfx_t *g, int x, int y)
{
    return g->px + (y - g->y0) * g->stride + (x - g->x0);
}

static inline uint32_t spread(uint16_t c)
{
    return ((uint32_t)c | ((uint32_t)c << 16)) & 0x07E0F81Fu;
}

/* 565 blend with a 0..255 coverage: 5-bit weights on the spread form. */
static inline void blend(uint16_t *d, uint32_t src_spread, unsigned a)
{
    if (a >= 252) {
        const uint32_t s = src_spread;
        *d = (uint16_t)((s & 0xFFFF) | (s >> 16));
        return;
    }
    const unsigned w = (a + 4) >> 3;
    if (!w) {
        return;
    }
    const uint32_t dst = spread(*d);
    const uint32_t r = ((dst * (32 - w) + src_spread * w) >> 5) & 0x07E0F81Fu;
    *d = (uint16_t)((r & 0xFFFF) | (r >> 16));
}

void mg_fill(mg_gfx_t *g, uint32_t color)
{
    mg_fill_rect(g, g->cx0, g->cy0, g->cx1 - g->cx0, g->cy1 - g->cy0, color);
}

void mg_fill_rect(mg_gfx_t *g, int x, int y, int w, int h, uint32_t color)
{
    int x1 = x + w, y1 = y + h;
    if (x < g->cx0) x = g->cx0;
    if (y < g->cy0) y = g->cy0;
    if (x1 > g->cx1) x1 = g->cx1;
    if (y1 > g->cy1) y1 = g->cy1;
    const uint16_t c = mg_rgb565(color);
    for (int yy = y; yy < y1; ++yy) {
        uint16_t *p = at(g, x, yy);
        for (int xx = x; xx < x1; ++xx) {
            *p++ = c;
        }
    }
}

/* Signed distance from a pixel centre to a rounded box (negative inside). */
static inline float rbox_sd(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    const float qx = fabsf(px - cx) - (hw - r), qy = fabsf(py - cy) - (hh - r);
    if (qx <= 0.0f || qy <= 0.0f) {
        return (qx > qy ? qx : qy) - r;
    }
    return sqrtf(qx * qx + qy * qy) - r;
}

static void bounds(const mg_gfx_t *g, float x, float y, float w, float h, int *ix0, int *iy0, int *ix1, int *iy1)
{
    *ix0 = (int)floorf(x) - 1;
    *iy0 = (int)floorf(y) - 1;
    *ix1 = (int)ceilf(x + w) + 1;
    *iy1 = (int)ceilf(y + h) + 1;
    if (*ix0 < g->cx0) *ix0 = g->cx0;
    if (*iy0 < g->cy0) *iy0 = g->cy0;
    if (*ix1 > g->cx1) *ix1 = g->cx1;
    if (*iy1 > g->cy1) *iy1 = g->cy1;
}

void mg_rrect(mg_gfx_t *g, float x, float y, float w, float h, float r, uint32_t color, int alpha)
{
    int x0, y0, x1, y1;
    bounds(g, x, y, w, h, &x0, &y0, &x1, &y1);
    const float hw = w * 0.5f, hh = h * 0.5f, cx = x + hw, cy = y + hh;
    if (r > hw) r = hw;
    if (r > hh) r = hh;
    const uint32_t s = spread(mg_rgb565(color));
    for (int yy = y0; yy < y1; ++yy) {
        uint16_t *p = at(g, x0, yy);
        const float py = (float)yy + 0.5f;
        for (int xx = x0; xx < x1; ++xx, ++p) {
            const float d = rbox_sd((float)xx + 0.5f, py, cx, cy, hw, hh, r);
            if (d >= 0.5f) {
                continue;
            }
            const float cov = d <= -0.5f ? 1.0f : 0.5f - d;
            blend(p, s, (unsigned)(cov * (float)alpha));
        }
    }
}

void mg_rrect_stroke(mg_gfx_t *g, float x, float y, float w, float h, float r, float lw, uint32_t color, int alpha)
{
    int x0, y0, x1, y1;
    bounds(g, x - lw, y - lw, w + 2 * lw, h + 2 * lw, &x0, &y0, &x1, &y1);
    const float hw = w * 0.5f, hh = h * 0.5f, cx = x + hw, cy = y + hh, half = lw * 0.5f;
    if (r > hw) r = hw;
    if (r > hh) r = hh;
    const uint32_t s = spread(mg_rgb565(color));
    for (int yy = y0; yy < y1; ++yy) {
        uint16_t *p = at(g, x0, yy);
        const float py = (float)yy + 0.5f;
        for (int xx = x0; xx < x1; ++xx, ++p) {
            const float d = fabsf(rbox_sd((float)xx + 0.5f, py, cx, cy, hw, hh, r)) - half;
            if (d >= 0.5f) {
                continue;
            }
            const float cov = d <= -0.5f ? 1.0f : 0.5f - d;
            blend(p, s, (unsigned)(cov * (float)alpha));
        }
    }
}

void mg_circle(mg_gfx_t *g, float cx, float cy, float r, uint32_t color, int alpha)
{
    mg_rrect(g, cx - r, cy - r, 2 * r, 2 * r, r, color, alpha);
}

void mg_ring(mg_gfx_t *g, float cx, float cy, float r, float lw, uint32_t color, int alpha)
{
    int x0, y0, x1, y1;
    bounds(g, cx - r - lw, cy - r - lw, 2 * (r + lw), 2 * (r + lw), &x0, &y0, &x1, &y1);
    const uint32_t s = spread(mg_rgb565(color));
    const float half = lw * 0.5f, inner = r - half - 1.0f, outer = r + half + 1.0f;
    const float in2 = inner > 0 ? inner * inner : 0, out2 = outer * outer;
    for (int yy = y0; yy < y1; ++yy) {
        uint16_t *p = at(g, x0, yy);
        const float dy = (float)yy + 0.5f - cy;
        for (int xx = x0; xx < x1; ++xx, ++p) {
            const float dx = (float)xx + 0.5f - cx, d2 = dx * dx + dy * dy;
            if (d2 < in2 || d2 > out2) {
                continue;
            }
            const float d = fabsf(sqrtf(d2) - r) - half;
            if (d >= 0.5f) {
                continue;
            }
            const float cov = d <= -0.5f ? 1.0f : 0.5f - d;
            blend(p, s, (unsigned)(cov * (float)alpha));
        }
    }
}

void mg_hgradient(mg_gfx_t *g, float x, float y, float w, float h, const uint32_t *stops, int n)
{
    int x0, y0, x1, y1;
    bounds(g, x, y, w, h, &x0, &y0, &x1, &y1);
    const float hw = w * 0.5f, hh = h * 0.5f, cx = x + hw, cy = y + hh, r = hh;
    for (int xx = x0; xx < x1; ++xx) {
        float t = ((float)xx + 0.5f - x) / w;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        const float f = t * (float)(n - 1);
        int i = (int)f;
        if (i > n - 2) i = n - 2;
        const uint32_t s = spread(mg_rgb565(mg_mix(stops[i], stops[i + 1], f - (float)i)));
        for (int yy = y0; yy < y1; ++yy) {
            const float d = rbox_sd((float)xx + 0.5f, (float)yy + 0.5f, cx, cy, hw, hh, r);
            if (d >= 0.5f) {
                continue;
            }
            blend(at(g, xx, yy), s, (unsigned)((d <= -0.5f ? 1.0f : 0.5f - d) * 255.0f));
        }
    }
}

/* 4x4 Bayer thresholds in (0, 1): quantising each channel against them turns
 * the 2-3 RGB565 steps of a faint glow into a fine, even texture instead of rings.
 * Green uses the 5-bit grid of red and blue so the channels step together. */
static const float BAYER4[4][4] = {
    {0.03125f, 0.53125f, 0.15625f, 0.65625f},
    {0.78125f, 0.28125f, 0.90625f, 0.40625f},
    {0.21875f, 0.71875f, 0.09375f, 0.59375f},
    {0.96875f, 0.46875f, 0.84375f, 0.34375f},
};

static inline int quant(float v, float levels, float threshold)
{
    int q = (int)(v * levels + threshold);
    return q < 0 ? 0 : q > (int)levels ? (int)levels : q;
}

void mg_radial(mg_gfx_t *g, float cx, float cy, float r, uint32_t inner, uint32_t bg)
{
    /* Channels in 0..1; smoothstep falloff so the edge has no visible ring. */
    const float ir = (float)((inner >> 16) & 255) / 255.0f, ig = (float)((inner >> 8) & 255) / 255.0f,
                ib = (float)(inner & 255) / 255.0f;
    const float br = (float)((bg >> 16) & 255) / 255.0f, bgc = (float)((bg >> 8) & 255) / 255.0f,
                bb = (float)(bg & 255) / 255.0f;
    const float inv = 1.0f / r;
    for (int yy = g->cy0; yy < g->cy1; ++yy) {
        uint16_t *p = at(g, g->cx0, yy);
        const float dy = (float)yy + 0.5f - cy;
        const float *th = BAYER4[yy & 3];
        for (int xx = g->cx0; xx < g->cx1; ++xx) {
            const float dx = (float)xx + 0.5f - cx;
            float t = sqrtf(dx * dx + dy * dy) * inv;
            t = t > 1.0f ? 1.0f : t;
            const float w = 1.0f - t * t * (3.0f - 2.0f * t);    /* glow weight */
            const float d = th[xx & 3];
            const int r5 = quant(br + (ir - br) * w, 31.0f, d);
            const int g5 = quant(bgc + (ig - bgc) * w, 31.0f, d);
            const int g6 = (g5 << 1) | (g5 >> 4);
            const int b5 = quant(bb + (ib - bb) * w, 31.0f, d);
            *p++ = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
        }
    }
}



/* ---------- molecules ---------- */

void mg_capsule(mg_gfx_t *g, float x1, float y1, float x2, float y2, float width, uint32_t color, int alpha)
{
    const float half = width * 0.5f;
    int x0, y0, xe, ye;
    const float minx = (x1 < x2 ? x1 : x2) - half, miny = (y1 < y2 ? y1 : y2) - half;
    const float maxx = (x1 > x2 ? x1 : x2) + half, maxy = (y1 > y2 ? y1 : y2) + half;
    bounds(g, minx, miny, maxx - minx, maxy - miny, &x0, &y0, &xe, &ye);
    const float dx = x2 - x1, dy = y2 - y1, len2 = dx * dx + dy * dy;
    const float inv = len2 > 1e-6f ? 1.0f / len2 : 0.0f;
    const uint32_t s = spread(mg_rgb565(color));
    for (int yy = y0; yy < ye; ++yy) {
        uint16_t *p = at(g, x0, yy);
        const float py = (float)yy + 0.5f - y1;
        for (int xx = x0; xx < xe; ++xx, ++p) {
            const float px = (float)xx + 0.5f - x1;
            float t = (px * dx + py * dy) * inv;
            t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
            const float ex = px - dx * t, ey = py - dy * t, d2 = ex * ex + ey * ey;
            const float lim = half + 0.5f;
            if (d2 >= lim * lim) {
                continue;
            }
            const float d = sqrtf(d2) - half;
            const float cov = d <= -0.5f ? 1.0f : 0.5f - d;
            blend(p, s, (unsigned)(cov * (float)alpha));
        }
    }
}

void mg_sphere(mg_gfx_t *g, float cx, float cy, float r, uint32_t base)
{
    enum { SHADES = 32 };
    if (r < 0.6f) {
        r = 0.6f;
    }
    int x0, y0, x1, y1;
    bounds(g, cx - r, cy - r, 2 * r, 2 * r, &x0, &y0, &x1, &y1);
    if (x0 >= x1 || y0 >= y1) {
        return;
    }
    /* Same ramp as the prototype's radial gradient: light at 0, body at 0.4, dark rim at 1. */
    uint32_t lut[SHADES];
    const uint32_t light = mg_mix(base, 0xFFFFFF, 0.55f), dark = mg_mix(base, 0x000000, 0.6f);
    for (int i = 0; i < SHADES; ++i) {
        const float t = (float)i / (float)(SHADES - 1);
        const uint32_t c = t < 0.4f ? mg_mix(light, base, t / 0.4f) : mg_mix(base, dark, (t - 0.4f) / 0.6f);
        lut[i] = spread(mg_rgb565(c));
    }
    const float hx = cx - 0.35f * r, hy = cy - 0.4f * r, k = (float)(SHADES - 1) / (1.45f * r);
    const float lim = (r + 0.5f) * (r + 0.5f);
    for (int yy = y0; yy < y1; ++yy) {
        uint16_t *p = at(g, x0, yy);
        const float dy = (float)yy + 0.5f - cy, hdy = (float)yy + 0.5f - hy;
        for (int xx = x0; xx < x1; ++xx, ++p) {
            const float dx = (float)xx + 0.5f - cx, d2 = dx * dx + dy * dy;
            if (d2 >= lim) {
                continue;
            }
            const float hdx = (float)xx + 0.5f - hx;
            int i = (int)(sqrtf(hdx * hdx + hdy * hdy) * k);
            i = i > SHADES - 1 ? SHADES - 1 : i;
            const float edge = r - sqrtf(d2);
            if (edge >= 0.5f) {
                const uint32_t sp = lut[i];
                *p = (uint16_t)((sp & 0xFFFF) | (sp >> 16));
            } else {
                blend(p, lut[i], (unsigned)((edge + 0.5f) * 255.0f));
            }
        }
    }
}

void mg_blit(mg_gfx_t *g, const uint16_t *src, int w, int h, int x, int y)
{
    int sx0 = 0, sy0 = 0, sx1 = w, sy1 = h;
    if (x < g->cx0) sx0 = g->cx0 - x;
    if (y < g->cy0) sy0 = g->cy0 - y;
    if (x + w > g->cx1) sx1 = g->cx1 - x;
    if (y + h > g->cy1) sy1 = g->cy1 - y;
    if (sx1 <= sx0) {
        return;
    }
    for (int yy = sy0; yy < sy1; ++yy) {
        memcpy(at(g, x + sx0, y + yy), src + yy * w + sx0, (size_t)(sx1 - sx0) * 2);
    }
}

void mg_vfade(mg_gfx_t *g, int y, int h, uint32_t color, int a0, int a1)
{
    const uint32_t s = spread(mg_rgb565(color));
    const int ya = y > g->cy0 ? y : g->cy0, yb = y + h < g->cy1 ? y + h : g->cy1;
    for (int yy = ya; yy < yb; ++yy) {
        const int a = a0 + (a1 - a0) * (yy - y) / (h > 1 ? h - 1 : 1);
        if (a <= 0) continue;
        uint16_t *p = at(g, g->cx0, yy);
        for (int xx = g->cx0; xx < g->cx1; ++xx, ++p) {
            blend(p, s, (unsigned)a);
        }
    }
}

void mg_tint(mg_gfx_t *g, uint32_t color, int alpha)
{
    const uint32_t s = spread(mg_rgb565(color));
    for (int yy = g->cy0; yy < g->cy1; ++yy) {
        uint16_t *p = at(g, g->cx0, yy);
        for (int xx = g->cx0; xx < g->cx1; ++xx, ++p) {
            blend(p, s, (unsigned)alpha);
        }
    }
}

/* ---------- text ---------- */

static inline int abs_i(int v)
{
    return v < 0 ? -v : v;
}

const mg_font_t *mg_font(int weight, int size)
{
    const mg_font_t *best = NULL;
    int best_cost = 1 << 30;
    for (unsigned i = 0; i < mg_font_table_count; ++i) {
        const mg_font_t *f = mg_font_table[i];
        int cost = abs_i(f->size - size) * 4 + abs_i(f->weight * 100 - weight) / 100;
        if (f->size > size) cost += 2;      /* prefer not to overflow the layout */
        if (cost < best_cost) {
            best_cost = cost;
            best = f;
        }
    }
    return best;
}

static uint32_t utf8_next(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = *p++;
    if (c >= 0xF0 && p[0] && p[1] && p[2]) {
        c = ((c & 7) << 18) | ((uint32_t)(p[0] & 63) << 12) | ((uint32_t)(p[1] & 63) << 6) | (p[2] & 63);
        p += 3;
    } else if (c >= 0xE0 && p[0] && p[1]) {
        c = ((c & 15) << 12) | ((uint32_t)(p[0] & 63) << 6) | (p[1] & 63);
        p += 2;
    } else if (c >= 0xC0 && p[0]) {
        c = ((c & 31) << 6) | (p[0] & 63);
        p += 1;
    }
    *s = (const char *)p;
    return c;
}

static const mg_glyph_t *glyph(const mg_font_t *f, uint32_t cp)
{
    int lo = 0, hi = (int)f->count - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const uint32_t c = f->glyphs[mid].codepoint;
        if (c == cp) {
            return &f->glyphs[mid];
        }
        if (c < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return cp == '?' ? NULL : glyph(f, '?');
}

static int width_q4(const mg_font_t *f, const char *s, const char *end)
{
    int w = 0;
    while (*s && (!end || s < end)) {
        const mg_glyph_t *gl = glyph(f, utf8_next(&s));
        w += gl ? gl->advance_q4 : 0;
    }
    return w;
}

int mg_text_width(const mg_font_t *f, const char *s)
{
    return (width_q4(f, s, NULL) + 8) >> 4;
}

static void draw_run_tracked(mg_gfx_t *g, const mg_font_t *f, float x, float baseline, const char *s, const char *end,
                             uint32_t color, float tracking)
{
    const uint32_t sp = spread(mg_rgb565(color));
    const int by = (int)floorf(baseline + 0.5f);
    float pen = x;
    while (*s && (!end || s < end)) {
        const mg_glyph_t *gl = glyph(f, utf8_next(&s));
        if (!gl) {
            continue;
        }
        const int gx = (int)floorf(pen + 0.5f) + gl->x_off, gy = by + gl->y_off;
        pen += (float)gl->advance_q4 / 16.0f + tracking;
        if (!gl->w || gx >= g->cx1 || gy >= g->cy1 || gx + gl->w <= g->cx0 || gy + gl->h <= g->cy0) {
            continue;
        }
        const uint8_t *src = f->bits + gl->offset;
        for (int yy = 0; yy < gl->h; ++yy) {
            const int sy = gy + yy;
            if (sy < g->cy0 || sy >= g->cy1) {
                continue;
            }
            int xa = 0, xb = gl->w;
            if (gx + xa < g->cx0) xa = g->cx0 - gx;
            if (gx + xb > g->cx1) xb = g->cx1 - gx;
            uint16_t *p = at(g, gx + xa, sy);
            const uint8_t *row = src + yy * gl->w;
            for (int xx = xa; xx < xb; ++xx, ++p) {
                if (row[xx]) {
                    blend(p, sp, row[xx]);
                }
            }
        }
    }
}

static void draw_run(mg_gfx_t *g, const mg_font_t *f, float x, float baseline, const char *s, const char *end,
                     uint32_t color)
{
    draw_run_tracked(g, f, x, baseline, s, end, color, 0.0f);
}

static int count_glyphs(const char *s)
{
    int n = 0;
    while (*s) {
        (void)utf8_next(&s);
        ++n;
    }
    return n;
}

int mg_text_width_tracked(const mg_font_t *f, const char *s, float tracking)
{
    const int n = count_glyphs(s);
    return (int)((float)width_q4(f, s, NULL) / 16.0f + tracking * (float)(n > 0 ? n - 1 : 0) + 0.5f);
}

void mg_text_tracked(mg_gfx_t *g, const mg_font_t *f, float x, float y, const char *s, uint32_t color,
                     mg_align_t align, float tracking)
{
    if (!f || !s || !*s) {
        return;
    }
    if (align != MG_ALIGN_LEFT) {
        const float w = (float)mg_text_width_tracked(f, s, tracking);
        x -= align == MG_ALIGN_CENTER ? w * 0.5f : w;
    }
    draw_run_tracked(g, f, x, y + CAP_CENTER * (float)f->size, s, NULL, color, tracking);
}

void mg_text(mg_gfx_t *g, const mg_font_t *f, float x, float y, const char *s, uint32_t color, mg_align_t align)
{
    if (!f || !s || !*s) {
        return;
    }
    if (align != MG_ALIGN_LEFT) {
        const float w = (float)width_q4(f, s, NULL) / 16.0f;
        x -= align == MG_ALIGN_CENTER ? w * 0.5f : w;
    }
    draw_run(g, f, x, y + CAP_CENTER * (float)f->size, s, NULL, color);
}

int mg_text_wrap(mg_gfx_t *g, const mg_font_t *f, float x, float y, float w, float line_h,
                 const char *s, uint32_t color, bool draw)
{
    if (!f || !s || !*s) {
        return 0;
    }
    const int max_q4 = (int)(w * 16.0f);
    int lines = 0;
    while (*s) {
        while (*s == ' ') ++s;
        if (!*s) break;
        const char *line_end = s, *p = s;
        /* Extend word by word while the line still fits. */
        while (*p) {
            const char *word_end = p;
            while (*word_end && *word_end != ' ') ++word_end;
            if (width_q4(f, s, word_end) > max_q4 && line_end != s) {
                break;
            }
            line_end = word_end;
            p = word_end;
            while (*p == ' ') ++p;
            if (line_end == s) break;   /* single over-long word */
        }
        if (width_q4(f, s, line_end) > max_q4) {
            /* One word wider than the box (systematic names): cut it by characters. */
            const char *q = s, *fit = NULL;
            while (q < line_end) {
                const char *nx = q;
                (void)utf8_next(&nx);
                if (width_q4(f, s, nx) > max_q4 && fit) {
                    break;
                }
                fit = q = nx;
            }
            line_end = fit ? fit : line_end;
        }
        if (draw) {
            draw_run(g, f, x, y + (float)lines * line_h + CAP_CENTER * (float)f->size, s, line_end, color);
        }
        ++lines;
        s = line_end;
    }
    return lines;
}
