// SPDX-License-Identifier: Apache-2.0
#pragma once

/* Tiny anti-aliased RGB565 rasteriser (private to app_molecules), taken from
 * Periodic Table's pt_gfx and extended with shaded spheres and bonds. Pure C + libm.
 * A mg_gfx_t is a window onto a pixel buffer: all drawing takes screen
 * coordinates and is clipped to the window, so the same code bakes full-screen
 * layers and paints partial canvas regions. Colours are 0xRRGGBB. */

#include <stdbool.h>
#include <stdint.h>

#include "mg_fonts.h"

typedef struct {
    uint16_t *px;       /**< Pixel at screen (x0, y0). */
    int stride;         /**< In pixels. */
    int x0, y0;         /**< Screen position of px. */
    int cx0, cy0, cx1, cy1;   /**< Clip, screen coords, exclusive max. */
} mg_gfx_t;

typedef enum { MG_ALIGN_LEFT = 0, MG_ALIGN_CENTER, MG_ALIGN_RIGHT } mg_align_t;

void mg_gfx_init(mg_gfx_t *g, uint16_t *px, int stride, int x0, int y0, int w, int h);
/** Narrow the clip to the intersection with a rectangle. */
void mg_gfx_clip(mg_gfx_t *g, int x, int y, int w, int h);

static inline uint16_t mg_rgb565(uint32_t c)
{
    return (uint16_t)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
}
uint32_t mg_mix(uint32_t a, uint32_t b, float t);    /**< a*(1-t) + b*t */
float mg_luma(uint32_t c);                            /**< 0..1 */

void mg_fill(mg_gfx_t *g, uint32_t color);
void mg_fill_rect(mg_gfx_t *g, int x, int y, int w, int h, uint32_t color);
/** Filled rounded rectangle, alpha 0..255. */
void mg_rrect(mg_gfx_t *g, float x, float y, float w, float h, float r, uint32_t color, int alpha);
void mg_rrect_stroke(mg_gfx_t *g, float x, float y, float w, float h, float r, float lw, uint32_t color, int alpha);
void mg_circle(mg_gfx_t *g, float cx, float cy, float r, uint32_t color, int alpha);
void mg_ring(mg_gfx_t *g, float cx, float cy, float r, float lw, uint32_t color, int alpha);
/** Horizontal gradient through n stops (evenly spaced) inside a rounded bar. */
void mg_hgradient(mg_gfx_t *g, float x, float y, float w, float h, const uint32_t *stops, int n);
/** Radial glow: colour at (cx,cy) fading to bg at radius r, over the clip (Bayer-dithered per channel). */
void mg_radial(mg_gfx_t *g, float cx, float cy, float r, uint32_t inner, uint32_t bg);

/** Anti-aliased thick segment with round caps (a bond). */
void mg_capsule(mg_gfx_t *g, float x1, float y1, float x2, float y2, float width, uint32_t color, int alpha);
/** Shaded sphere lit from the upper left: highlight, body colour, dark rim. */
void mg_sphere(mg_gfx_t *g, float cx, float cy, float r, uint32_t base);
/** Copy a w x h RGB565 image (stride w) with its top-left at screen (x, y), clipped. */
void mg_blit(mg_gfx_t *g, const uint16_t *src, int w, int h, int x, int y);
/** Vertical fade: blend color over rows y..y+h with alpha going from a0 to a1. */
void mg_vfade(mg_gfx_t *g, int y, int h, uint32_t color, int a0, int a1);
/** Blend a colour over the whole clip (dim overlays). */
void mg_tint(mg_gfx_t *g, uint32_t color, int alpha);

/** Font for weight 400..800 and pixel size: exact match, else nearest size. */
const mg_font_t *mg_font(int weight, int size);
/** Text width in px (UTF-8). */
int mg_text_width(const mg_font_t *f, const char *s);
/** Draw UTF-8 text; y is the vertical centre of capital letters. */
void mg_text(mg_gfx_t *g, const mg_font_t *f, float x, float y, const char *s, uint32_t color, mg_align_t align);
/** Draw text with extra letter spacing in px (small caps labels). */
void mg_text_tracked(mg_gfx_t *g, const mg_font_t *f, float x, float y, const char *s, uint32_t color,
                     mg_align_t align, float tracking);
/** Width of tracked text in px. */
int mg_text_width_tracked(const mg_font_t *f, const char *s, float tracking);
/** Word-wrap into width; returns the number of lines (draws only when draw). */
int mg_text_wrap(mg_gfx_t *g, const mg_font_t *f, float x, float y, float w, float line_h,
                 const char *s, uint32_t color, bool draw);
