// SPDX-License-Identifier: Apache-2.0
/* Painting of the three screens (catalogue, molecule, Facts) on one canvas.
 * Positions and sizes follow the confirmed prototype; y values called
 * "baseline" are text baselines as in the prototype's canvas code. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "mol_app.h"

#define CAP 0.36f       /* mg_text centres capitals: baseline = y + CAP * size */

/* ---------- groupings ---------- */

static const char *const GROUPING_NAME[MOL_GROUPINGS] = {"Category", "Origin", "Size", "Elements"};
static const char *const SIZE_NAME[4] = {"Tiny ≤5", "Small 6–20", "Medium 21–40", "Large 41+"};
static const char *const ELEM_NAME[4] = {"Only C, H, O", "With nitrogen", "With S or P", "Inorganic"};
static const uint32_t ORIGIN_COLOR[4] = {0xE3A9B5, 0xB0D0A6, 0xA7C4DC, 0xE6C79C};
static const uint32_t SIZE_COLOR[4] = {0xA3D5CC, 0xA7C4DC, 0xC3B4E0, 0xE3A9B5};
static const uint32_t ELEM_COLOR[4] = {0xE5958E, 0x93A9E6, 0xE5D08E, 0xA3D5CC};
static const char *const VIEW_NAME[MOL_VIEW_COUNT] = {"Ball & stick", "Space filling", "Sticks", "Skeleton (no H)",
                                                      "2D formula"
                                                     };
static const char *const TAB_NAME[TAB_COUNT] = {"About", "Structure", "History"};
static const int LEGEND_ORDER[MOL_EL_COUNT] = {MOL_EL_C, MOL_EL_H, MOL_EL_N, MOL_EL_O, MOL_EL_S, MOL_EL_P};

const char *mol_grouping_name(int grouping)
{
    return GROUPING_NAME[grouping];
}

int mol_group_count(int grouping)
{
    return grouping == 0 ? MOL_CAT_COUNT : 4;
}

const char *mol_group_name(int grouping, int group)
{
    switch (grouping) {
    case 0: return MOL_CAT_NAME[group];
    case 1: return MOL_ORIGIN_NAME[group];
    case 2: return SIZE_NAME[group];
    default: return ELEM_NAME[group];
    }
}

uint32_t mol_group_color(int grouping, int group)
{
    switch (grouping) {
    case 0: return MOL_CAT_COLOR[group];
    case 1: return ORIGIN_COLOR[group];
    case 2: return SIZE_COLOR[group];
    default: return ELEM_COLOR[group];
    }
}

static int size_group(const mol_t *m)
{
    return m->atom_count <= 5 ? 0 : m->atom_count <= 20 ? 1 : m->atom_count <= 40 ? 2 : 3;
}

bool mol_in_group(const mol_t *m, int grouping, int group)
{
    if (group < 0) return true;
    switch (grouping) {
    case 0: return (m->cats >> group) & 1;
    case 1: return m->origin == group;
    case 2: return size_group(m) == group;
    default: return m->elem_group == group;
    }
}

uint32_t mol_cat_color(const mol_t *m)
{
    return MOL_CAT_COLOR[m->main_cat];
}

/* ---------- text helpers ---------- */

static const mg_font_t *F(int weight, int size)
{
    return mg_font(weight, size);
}

static void text_bl(mg_gfx_t *g, const mg_font_t *f, float x, float baseline, const char *s, uint32_t c, mg_align_t a)
{
    mg_text(g, f, x, baseline - CAP * (float)f->size, s, c, a);
}

static void label(mg_gfx_t *g, const char *s, float x, float baseline, uint32_t c, mg_align_t a)
{
    const mg_font_t *f = F(700, 11);
    mg_text_tracked(g, f, x, baseline - CAP * (float)f->size, s, c, a, 1.6f);
}

/* Shortens s with an ellipsis to fit max_w; returns s or buf. */
static const char *ellipsize(const mg_font_t *f, const char *s, int max_w, char *buf, size_t size)
{
    if (mg_text_width(f, s) <= max_w) return s;
    size_t n = strlen(s);
    if (n + 4 > size) n = size - 4;
    while (n > 1) {
        --n;
        while (n > 1 && ((unsigned char)s[n] & 0xC0) == 0x80) --n;   /* UTF-8 boundary */
        memcpy(buf, s, n);
        memcpy(buf + n, "…", 4);
        if (mg_text_width(f, buf) <= max_w) return buf;
    }
    return buf;
}

/* Chemical formula with subscript digits; returns the width. */
static float formula(mg_gfx_t *g, const char *s, float x, float baseline, int size, uint32_t c, mg_align_t align,
                     bool draw)
{
    const mg_font_t *fb = F(400, size), *fs = F(400, (int)lroundf((float)size * 0.72f));
    char seg[2] = {0, 0};
    float w = 0;
    for (const char *p = s; *p; ++p) {
        seg[0] = *p;
        w += (float)mg_text_width(*p >= '0' && *p <= '9' ? fs : fb, seg);
    }
    if (!draw) return w;
    float pen = align == MG_ALIGN_CENTER ? x - w * 0.5f : align == MG_ALIGN_RIGHT ? x - w : x;
    for (const char *p = s; *p; ++p) {
        seg[0] = *p;
        const bool digit = *p >= '0' && *p <= '9';
        const mg_font_t *f = digit ? fs : fb;
        text_bl(g, f, pen, baseline + (digit ? (float)size * 0.22f : 0.0f), seg, c, MG_ALIGN_LEFT);
        pen += (float)mg_text_width(f, seg);
    }
    return w;
}

static void chevron(mg_gfx_t *g, float x, float y, float dir, uint32_t c)
{
    mg_capsule(g, x + 4 * dir, y - 8, x - 4 * dir, y, 2.4f, c, 255);
    mg_capsule(g, x - 4 * dir, y, x + 4 * dir, y + 8, 2.4f, c, 255);
}

static void circle_btn(mg_gfx_t *g, float x, float y)
{
    mg_circle(g, x, y, BTN_R, MOL_SURFACE2, 217);
    mg_ring(g, x, y, BTN_R, 1.0f, MOL_LINE, 255);
}

static void mode_icon(mg_gfx_t *g, float x, float y, int mode, uint32_t c)
{
    if (mode == MOL_VIEW_BALLS) {
        mg_capsule(g, x - 6, y + 5, x + 6, y - 5, 2.0f, c, 255);
        mg_circle(g, x - 6, y + 5, 4.2f, c, 255);
        mg_circle(g, x + 6, y - 5, 4.2f, c, 255);
    } else if (mode == MOL_VIEW_SPACE) {
        mg_circle(g, x - 4, y + 2, 7, c, 140);
        mg_circle(g, x + 4, y - 2, 7, c, 255);
    } else if (mode == MOL_VIEW_STICKS) {
        const float px[4] = {-9, -3, 3, 9}, py[4] = {4, -4, 4, -4};
        for (int i = 0; i < 3; ++i) mg_capsule(g, x + px[i], y + py[i], x + px[i + 1], y + py[i + 1], 3.0f, c, 255);
    } else if (mode == MOL_VIEW_SKELETON) {
        const float px[7] = {-9, -4, 4, 9, 4, -4, -9}, py[7] = {0, -6, -6, 0, 6, 6, 0};
        for (int i = 0; i < 6; ++i) mg_capsule(g, x + px[i], y + py[i], x + px[i + 1], y + py[i + 1], 3.0f, c, 255);
    } else {
        for (int k = 0; k < 6; ++k) {
            const float a0 = (float)k * 1.0472f + 0.5236f, a1 = a0 + 1.0472f;
            mg_capsule(g, x + cosf(a0) * 8, y + sinf(a0) * 8, x + cosf(a1) * 8, y + sinf(a1) * 8, 1.8f, c, 255);
        }
        mg_capsule(g, x + cosf(0.5236f) * 4.5f, y + sinf(0.5236f) * 4.5f, x, y + 4.5f, 1.8f, c, 255);
    }
}

/* ---------- catalogue ---------- */

void mol_ui_layout_chips(mol_app_t *s)
{
    const mg_font_t *f = F(500, 13);
    const int groups = mol_group_count(s->settings.grouping);
    float cx = 28 - s->chip_scroll;
    s->chip_count = groups + 1;
    for (int i = 0; i <= groups; ++i) {
        const char *name = i ? mol_group_name(s->settings.grouping, i - 1) : "All";
        int count = 0;
        for (unsigned k = 0; k < mol_catalog_count; ++k) {
            count += mol_in_group(&mol_catalog[k], s->settings.grouping, i - 1);
        }
        char num[8], tmp[48];
        snprintf(num, sizeof(num), "%d", count);
        snprintf(tmp, sizeof(tmp), "%s  ", name);
        const int w = mg_text_width(f, tmp) + mg_text_width(f, num) + (i ? 36 : 26);
        s->chips[i] = (chip_rect_t) {(int16_t)lroundf(cx), 77, (int16_t)w};
        cx += (float)w + 8;
    }
    s->chip_max = fmaxf(0.0f, cx + s->chip_scroll - (MOL_SCREEN - 28));
}

static uint16_t *tile_px(const mol_app_t *s, int index)
{
    return s->tile_pool + (size_t)index * TILE_W * TILE_H;
}

void mol_ui_bake_tile(mol_app_t *s, int index)
{
    const mol_t *m = &mol_catalog[index];
    mg_gfx_t g;
    mg_gfx_init(&g, tile_px(s, index), TILE_W, 0, 0, TILE_W, TILE_H);
    mg_fill(&g, MOL_BG);
    mg_rrect(&g, 0, 0, TILE_W, TILE_H, 20, MOL_SURFACE, 255);
    float R[9];
    mol_initial_orientation(m, R);
    mol_scene_build(&s->work, m, R, 70, 54, 50, m->atom_count > 24 ? MOL_VIEW_SKELETON : MOL_VIEW_BALLS);
    mg_gfx_t gm = g;
    mg_gfx_clip(&gm, 0, 0, TILE_W, 104);
    mol_scene_draw(&s->work, &gm, -1, -1);
    char buf[64];
    const mg_font_t *fn = F(700, 15);
    text_bl(&g, fn, 70, 119, ellipsize(fn, m->short_name, TILE_W - 18, buf, sizeof(buf)), MOL_TEXT, MG_ALIGN_CENTER);
    formula(&g, m->formula, 70, 136, 12, MOL_MUTED, MG_ALIGN_CENTER, true);
    for (int c = 0, j = 0; c < MOL_CAT_COUNT; ++c) {
        if ((m->cats >> c) & 1) {
            mg_circle(&g, 17 + (float)j * 9, 17, 3, MOL_CAT_COLOR[c], 255);
            ++j;
        }
    }
    s->tile_ready[index] = true;
}

static void draw_browse(mol_app_t *s, mg_gfx_t *g0)
{
    /* grid */
    mg_gfx_t g = *g0;
    mg_gfx_clip(&g, 0, GRID_TOP - 4, MOL_SCREEN, MOL_SCREEN);
    if (g.cx0 < g.cx1 && g.cy0 < g.cy1) {
        mg_fill(&g, MOL_BG);
        const int sx = (int)lroundf(s->swipe_x), sc = (int)lroundf(s->scroll);
        for (int i = 0; i < s->list_count; ++i) {
            const int c = i % TILE_COLS, r = i / TILE_COLS;
            const int x = GRID_LEFT + c * (TILE_W + TILE_GAP) + sx, y = GRID_TOP + r * (TILE_H + TILE_GAP) - sc;
            if (y >= g.cy1 || y + TILE_H <= g.cy0 || x >= g.cx1 || x + TILE_W <= g.cx0) continue;
            const int idx = s->list[i];
            if (!s->tile_ready[idx]) mol_ui_bake_tile(s, idx);
            mg_blit(&g, tile_px(s, idx), TILE_W, TILE_H, x, y);
        }
        mg_vfade(&g, MOL_SCREEN - 44, 44, MOL_BG, 0, 242);
        mg_vfade(&g, GRID_TOP - 4, 14, MOL_BG, 255, 0);
        if (s->max_scroll > 0) {
            const float vh = MOL_SCREEN - GRID_TOP - 90, th = fmaxf(30.0f, vh * vh / (vh + s->max_scroll));
            const float k = fminf(1.0f, fmaxf(0.0f, s->scroll / s->max_scroll));
            mg_rrect(&g, MOL_SCREEN - 10, GRID_TOP + 20 + (vh - th) * k, 3, th, 1.5f, 0x3A3B3D, 255);
        }
    }
    /* header */
    g = *g0;
    mg_gfx_clip(&g, 0, 0, MOL_SCREEN, GRID_TOP - 4);
    if (g.cy0 < g.cy1) {
        mg_fill(&g, MOL_BG);
        text_bl(&g, F(700, 28), 44, 58, "Molecules", MOL_TEXT, MG_ALIGN_LEFT);
        const mg_font_t *fp = F(600, 14);
        const char *pt = mol_grouping_name(s->settings.grouping);
        const float pw = (float)mg_text_width(fp, pt) + 44, px = 436 - pw;
        mg_rrect(&g, px, 30, pw, 36, 18, MOL_SURFACE2, 255);
        mg_rrect_stroke(&g, px, 30, pw, 36, 18, 1, MOL_LINE, 255);
        text_bl(&g, fp, px + 16, 53, pt, MOL_TEXT, MG_ALIGN_LEFT);
        mg_capsule(&g, px + pw - 24, 45, px + pw - 19.5f, 50, 1.8f, MOL_TEXT2, 255);
        mg_capsule(&g, px + pw - 19.5f, 50, px + pw - 15, 45, 1.8f, MOL_TEXT2, 255);
        /* chips */
        mg_gfx_t gc = g;
        mg_gfx_clip(&gc, 12, 74, MOL_SCREEN - 24, 34);
        const mg_font_t *f = F(500, 13);
        for (int i = 0; i < s->chip_count; ++i) {
            const chip_rect_t *r = &s->chips[i];
            if (r->x >= gc.cx1 || r->x + r->w <= gc.cx0) continue;
            const bool sel = s->group == i - 1;
            const uint32_t col = i ? mol_group_color(s->settings.grouping, i - 1) : MOL_TEXT;
            mg_rrect(&gc, r->x, r->y, r->w, 30, 15, sel ? mg_mix(MOL_BG, col, 0.14f) : MOL_SURFACE, 255);
            mg_rrect_stroke(&gc, r->x, r->y, r->w, 30, 15, 1, sel ? mg_mix(MOL_BG, col, 0.55f) : MOL_LINE, 255);
            const float tx = (float)r->x + (i ? 26 : 13);
            if (i) mg_circle(&gc, (float)r->x + 15, 92, 4, col, 255);
            char tmp[48], num[8];
            const char *name = i ? mol_group_name(s->settings.grouping, i - 1) : "All";
            snprintf(tmp, sizeof(tmp), "%s  ", name);
            int count = 0;
            for (unsigned k = 0; k < mol_catalog_count; ++k) {
                count += mol_in_group(&mol_catalog[k], s->settings.grouping, i - 1);
            }
            snprintf(num, sizeof(num), "%d", count);
            text_bl(&gc, f, tx, 96.5f, name, sel ? MOL_TEXT : MOL_TEXT2, MG_ALIGN_LEFT);
            text_bl(&gc, f, tx + (float)mg_text_width(f, tmp), 96.5f, num, sel ? MOL_TEXT2 : MOL_FAINT, MG_ALIGN_LEFT);
        }
    }
    /* toast */
    if (s->toast_t > 0) {
        g = *g0;
        const mg_font_t *f = F(500, 14);
        const float w = (float)mg_text_width(f, s->toast) + 32;
        mg_rrect(&g, 240 - w / 2, 98, w, 32, 16, MOL_SURFACE2, 245);
        mg_rrect_stroke(&g, 240 - w / 2, 98, w, 32, 16, 1, MOL_LINE, 255);
        text_bl(&g, f, 240, 119, s->toast, MOL_TEXT, MG_ALIGN_CENTER);
    }
}

/* ---------- molecule view ---------- */

void mol_ui_bake_view_layer(mol_app_t *s)
{
    mg_gfx_t g;
    mg_gfx_init(&g, s->view_layer, MOL_SCREEN, 0, 0, MOL_SCREEN, MOL_SCREEN);
    mg_fill(&g, MOL_BG);
    mg_radial(&g, 240, 245, 250, mg_mix(MOL_BG, mol_cat_color(&mol_catalog[s->mol]), 0.09f), MOL_BG);
}

static int atom_degree(const mol_t *m, int i)
{
    int d = 0;
    for (int k = 0; k < m->bond_count; ++k) d += m->bonds[k].a == i || m->bonds[k].b == i;
    return d;
}

static void bubble_texts(const mol_app_t *s, char *sub, size_t n, float *w)
{
    const mol_t *m = &mol_catalog[s->mol];
    const int el = m->atoms[s->sel].el, deg = atom_degree(m, s->sel);
    snprintf(sub, n, "%d in molecule · %d bond%s", m->element_count[el], deg, deg == 1 ? "" : "s");
    const int w1 = mg_text_width(F(700, 15), mol_element_name(el)), w2 = mg_text_width(F(400, 12), sub);
    *w = (float)(w1 > w2 ? w1 : w2) + 28;
}

mol_rect_t mol_ui_bubble_rect(const mol_app_t *s)
{
    if (s->sel < 0 || s->settings.view == MOL_VIEW_2D) return (mol_rect_t) {0, 0, 0, 0};
    char sub[48];
    float w;
    bubble_texts(s, sub, sizeof(sub), &w);
    const mol_proj_t *p = &s->scene.p[s->sel];
    const float bx = fminf(fmaxf(p->x - w / 2, 70), MOL_SCREEN - 70 - w);
    float by = p->y - 72;
    if (by < 92) by = p->y + 26;
    return (mol_rect_t) {(int16_t)(bx - 2), (int16_t)(by - 2), (int16_t)(w + 4), 52};
}

static void draw_bubble(mol_app_t *s, mg_gfx_t *g)
{
    const mol_rect_t r = mol_ui_bubble_rect(s);
    if (r.w <= 0) return;
    char sub[48];
    float w;
    bubble_texts(s, sub, sizeof(sub), &w);
    const float bx = r.x + 2, by = r.y + 2;
    const int el = mol_catalog[s->mol].atoms[s->sel].el;
    mg_rrect(g, bx, by, w, 48, 14, MOL_SURFACE2, 242);
    mg_rrect_stroke(g, bx, by, w, 48, 14, 1, mg_mix(MOL_BG, mol_element_color(el), 0.6f), 255);
    text_bl(g, F(700, 15), bx + 14, by + 21, mol_element_name(el), MOL_TEXT, MG_ALIGN_LEFT);
    text_bl(g, F(400, 12), bx + 14, by + 38, sub, MOL_MUTED, MG_ALIGN_LEFT);
}

static void draw_menu(mol_app_t *s, mg_gfx_t *g)
{
    mg_tint(g, 0x000000, 64);
    mg_rrect(g, MENU_X, MENU_Y, MENU_W, MENU_H, 18, MOL_SURFACE2, 255);
    mg_rrect_stroke(g, MENU_X, MENU_Y, MENU_W, MENU_H, 18, 1, 0x38393C, 255);
    label(g, "VIEW", MENU_X + 18, MENU_Y + 26, MOL_MUTED, MG_ALIGN_LEFT);
    for (int i = 0; i < MOL_VIEW_COUNT; ++i) {
        const float y = MENU_Y + 38 + (float)i * MENU_ROW;
        const bool sel = s->settings.view == i;
        if (sel) mg_rrect(g, MENU_X + 8, y, MENU_W - 16, MENU_ROW - 4, 11, mg_mix(MOL_SURFACE2, MOL_ACCENT, 0.14f), 255);
        mode_icon(g, MENU_X + 32, y + 18, i, sel ? MOL_ACCENT : MOL_TEXT2);
        text_bl(g, F(sel ? 600 : 500, 15), MENU_X + 56, y + 23, VIEW_NAME[i], sel ? MOL_TEXT : MOL_TEXT2, MG_ALIGN_LEFT);
    }
    const float ty = MENU_Y + 38 + MOL_VIEW_COUNT * MENU_ROW + 8;
    mg_fill_rect(g, MENU_X + 16, (int)ty - 4, MENU_W - 32, 1, MOL_LINE);
    text_bl(g, F(500, 15), MENU_X + 18, ty + 28, s->tilt_avail ? "Tilt to rotate" : "Tilt (no sensor)",
            s->tilt_avail ? MOL_TEXT : MOL_MUTED, MG_ALIGN_LEFT);
    const float sx = MENU_X + MENU_W - 62;
    const bool on = s->settings.tilt && s->tilt_avail;
    mg_rrect(g, sx, ty + 10, 44, 26, 13, on ? MOL_ACCENT : 0x3A3B40, 255);
    mg_circle(g, on ? sx + 31 : sx + 13, ty + 23, 10, on ? 0x2A2633 : 0x9A9890, 255);
}

static void draw_view_chrome(mol_app_t *s, mg_gfx_t *g)
{
    const mol_t *m = &mol_catalog[s->mol];
    char buf[64];
    const mg_font_t *ft = F(700, 24);
    text_bl(g, ft, 240, 52, ellipsize(ft, m->name, 290, buf, sizeof(buf)), MOL_TEXT, MG_ALIGN_CENTER);
    formula(g, m->formula, 240, 76, 15, MOL_TEXT2, MG_ALIGN_CENTER, true);
    circle_btn(g, BTN_BACK_X, BTN_BACK_Y);
    chevron(g, BTN_BACK_X - 1, BTN_BACK_Y, 1, MOL_TEXT);
    circle_btn(g, BTN_MENU_X, BTN_MENU_Y);
    mode_icon(g, BTN_MENU_X, BTN_MENU_Y, s->settings.view, MOL_TEXT);
    if (s->settings.tilt && s->tilt_avail && s->settings.view != MOL_VIEW_2D) {
        mg_circle(g, BTN_MENU_X + 17, BTN_MENU_Y - 17, 4, MOL_ACCENT, 255);
    }
    const uint32_t dimc = mg_mix(MOL_BG, MOL_TEXT, 0.4f);
    chevron(g, 24, 250, 1, dimc);
    chevron(g, 456, 250, -1, dimc);
    /* legend */
    const mg_font_t *fe = F(600, 13), *fn = F(400, 13);
    float ws[MOL_EL_COUNT], total = 0;
    int n = 0;
    for (int k = 0; k < MOL_EL_COUNT; ++k) {
        const int el = LEGEND_ORDER[k];
        if (!m->element_count[el]) continue;
        char t[16];
        snprintf(t, sizeof(t), "%s %d", mol_element_symbol(el), m->element_count[el]);
        ws[k] = (float)mg_text_width(F(500, 13), t) + 30;
        total += ws[k];
        ++n;
    }
    float x = 240 - (total + (float)(n - 1) * 6) / 2;
    for (int k = 0; k < MOL_EL_COUNT; ++k) {
        const int el = LEGEND_ORDER[k];
        if (!m->element_count[el]) continue;
        mg_rrect(g, x, 390, ws[k], 26, 13, MOL_SURFACE, 230);
        mg_circle(g, x + 13, 403, 5, mol_element_color(el), 255);
        const char *sym = mol_element_symbol(el);
        text_bl(g, fe, x + 23, 407.5f, sym, MOL_TEXT, MG_ALIGN_LEFT);
        char num[8], tmp[8];
        snprintf(num, sizeof(num), "%d", m->element_count[el]);
        snprintf(tmp, sizeof(tmp), "%s ", sym);
        text_bl(g, fn, x + 23 + (float)mg_text_width(fe, tmp), 407.5f, num, MOL_MUTED, MG_ALIGN_LEFT);
        x += ws[k] + 6;
    }
    /* Facts handle */
    const float bob = sinf(s->bob_t * 2.2f) * 2;
    mg_capsule(g, 233, 441 + bob, 240, 435 + bob, 2, MOL_TEXT2, 255);
    mg_capsule(g, 240, 435 + bob, 247, 441 + bob, 2, MOL_TEXT2, 255);
    label(g, "FACTS", 241, 460, MOL_TEXT2, MG_ALIGN_CENTER);
}

static void draw_view(mol_app_t *s, mg_gfx_t *g)
{
    mg_blit(g, s->view_layer, MOL_SCREEN, MOL_SCREEN, 0, 0);
    const mol_t *m = &mol_catalog[s->mol];
    if (s->settings.view == MOL_VIEW_2D) {
        mol_draw_2d(&s->work, g, m, 240, 236, 380, 270, 46, MOL_TEXT2);
    } else {
        const int dim = s->sel >= 0 ? m->atoms[s->sel].el : -1;
        mol_scene_draw(&s->scene, g, s->sel, dim);
        draw_bubble(s, g);
    }
    draw_view_chrome(s, g);
    if (s->menu) draw_menu(s, g);
}

/* ---------- Facts page ---------- */

typedef struct {
    mol_app_t *s;
    mg_gfx_t *g;        /* NULL while measuring */
    const mol_t *m;
    float y;
} lay_t;

static void para(lay_t *L, int weight, int size, uint32_t c, const char *text, float lh, float x, float w)
{
    const mg_font_t *f = F(weight, size);
    const int lines = mg_text_wrap(L->g, f, x, L->y + lh * 0.72f - CAP * (float)f->size, w, lh, text, c, L->g != NULL);
    L->y += (float)lines * lh;
}

static void head(lay_t *L, const char *s)
{
    L->y += 18;
    if (L->g) label(L->g, s, PX, L->y + 10, MOL_MUTED, MG_ALIGN_LEFT);
    L->y += 24;
}

static void chip_row(lay_t *L, const char *const *names, const uint32_t *cols, const bool *warn, int n)
{
    const mg_font_t *f = F(500, 12);
    float cx = PX, cy = L->y;
    for (int i = 0; i < n; ++i) {
        const float w = (float)mg_text_width(f, names[i]) + 24;
        if (cx + w > PX + PW) {
            cx = PX;
            cy += 32;
        }
        if (L->g) {
            mg_rrect(L->g, cx, cy, w, 26, 13, mg_mix(MOL_BG, cols[i], 0.12f), 255);
            mg_rrect_stroke(L->g, cx, cy, w, 26, 13, 1, mg_mix(MOL_BG, cols[i], warn[i] ? 0.7f : 0.4f), 255);
            text_bl(L->g, f, cx + 12, cy + 17.5f, names[i], cols[i], MG_ALIGN_LEFT);
        }
        cx += w + 6;
    }
    L->y = cy + 30;
}

static void row(lay_t *L, const char *left, const char *right, bool first, int el)
{
    if (L->g) {
        if (!first) mg_fill_rect(L->g, PX, (int)L->y, PW, 1, MOL_LINE);
        if (el >= 0) {
            mg_sphere(L->g, PX + 10, L->y + 20, 9, mol_element_color(el));
            text_bl(L->g, F(400, 16), PX + 30, L->y + 26, left, MOL_TEXT, MG_ALIGN_LEFT);
        } else {
            text_bl(L->g, F(400, 16), PX, L->y + 26, left, MOL_TEXT, MG_ALIGN_LEFT);
        }
        text_bl(L->g, F(600, 16), PX + PW, L->y + 26, right, MOL_TEXT2, MG_ALIGN_RIGHT);
    }
    L->y += 40;
}

static void tab_about(lay_t *L)
{
    const mol_t *m = L->m;
    para(L, 500, 18, MOL_TEXT, m->does, 26, PX, PW);
    L->y += 14;
    const char *names[MOL_CAT_COUNT + 2];
    uint32_t cols[MOL_CAT_COUNT + 2];
    bool warn[MOL_CAT_COUNT + 2];
    int n = 0;
    for (int c = 0; c < MOL_CAT_COUNT; ++c) {
        if ((m->cats >> c) & 1) {
            names[n] = MOL_CAT_NAME[c];
            cols[n] = MOL_CAT_COLOR[c];
            warn[n++] = false;
        }
    }
    names[n] = MOL_ORIGIN_NAME[m->origin];
    cols[n] = MOL_TEXT2;
    warn[n++] = false;
    if (m->controlled) {
        names[n] = "Controlled substance";
        cols[n] = MOL_WARN;
        warn[n++] = true;
    }
    chip_row(L, names, cols, warn, n);
    head(L, "FOUND IN");
    para(L, 400, 16, MOL_TEXT2, m->found, 23, PX, PW);
    head(L, "DID YOU KNOW?");
    const uint32_t cat = mol_cat_color(m);
    for (int i = 0; i < MOL_FACT_COUNT; ++i) {
        if (L->g) {
            char num[4];
            snprintf(num, sizeof(num), "%d", i + 1);
            mg_circle(L->g, PX + 12, L->y + 12, 12, mg_mix(MOL_BG, cat, 0.16f), 255);
            text_bl(L->g, F(700, 12), PX + 12, L->y + 16.5f, num, cat, MG_ALIGN_CENTER);
        }
        para(L, 400, 16, MOL_TEXT2, m->facts[i], 23, PX + 36, PW - 36);
        L->y += 10;
    }
}

static void card(lay_t *L, float x, float y, float w, const char *lab, const char *val, const char *note)
{
    if (!L->g) return;
    mg_rrect(L->g, x, y, w, 72, 16, MOL_SURFACE, 255);
    label(L->g, lab, x + 14, y + 22, MOL_MUTED, MG_ALIGN_LEFT);
    const mg_font_t *fv = F(700, 20), *fn = F(400, 12);
    text_bl(L->g, fv, x + 14, y + 49, val, MOL_TEXT, MG_ALIGN_LEFT);
    char tmp[24], buf[64];
    snprintf(tmp, sizeof(tmp), "%s ", val);
    const int vw = mg_text_width(fv, tmp);
    text_bl(L->g, fn, x + 14 + (float)vw, y + 49, ellipsize(fn, note, (int)w - 26 - vw, buf, sizeof(buf)), MOL_MUTED,
            MG_ALIGN_LEFT);
}

static void tab_structure(lay_t *L)
{
    const mol_t *m = L->m;
    const mol_structure_t *st = &m->st;
    if (L->g) {
        mg_rrect(L->g, PX, L->y, PW, 200, 18, MOL_SURFACE, 255);
        mg_gfx_t gp = *L->g;
        mg_gfx_clip(&gp, PX + 4, (int)L->y + 4, PW - 8, 192);
        mol_draw_2d(&L->s->work, &gp, m, 240, L->y + 108, PW - 30, 160, 32, MOL_TEXT2);
        label(L->g, "2D FORMULA", PX + 16, L->y + 24, MOL_FAINT, MG_ALIGN_LEFT);
    }
    L->y += 212;
    const float cw = (PW - 10) / 2.0f;
    const char *cards[6][3] = {
        {"MOLAR MASS", st->mass, "g/mol"}, {"ATOMS", st->atoms, st->atoms_note},
        {"BONDS", st->bonds, st->bonds_note}, {"RINGS", st->rings, st->rings_note},
        {"STEREOCENTRES", st->stereo, st->stereo_note}, {"ROTATABLE BONDS", st->rot, st->rot_note},
    };
    for (int i = 0; i < 6; ++i) {
        card(L, PX + (float)(i % 2) * (cw + 10), L->y + (float)(i >> 1) * 82, cw, cards[i][0], cards[i][1], cards[i][2]);
    }
    L->y += 3 * 82 - 10;
    if (st->shape) {
        head(L, "SHAPE");
        para(L, 400, 16, MOL_TEXT2, st->shape, 23, PX, PW);
    }
    if (st->group_count) {
        head(L, "FUNCTIONAL GROUPS");
        for (int i = 0; i < st->group_count; ++i) {
            char r[8];
            snprintf(r, sizeof(r), "× %d", st->groups[i].count);
            row(L, st->groups[i].label, r, i == 0, -1);
        }
    }
    head(L, "FAT OR WATER?");
    para(L, 400, 16, MOL_TEXT2, st->fat_water, 23, PX, PW);
    para(L, 400, 14, MOL_MUTED, st->hbonds, 22, PX, PW);
    head(L, "ATOMS");
    for (int k = 0, first = 1; k < MOL_EL_COUNT; ++k) {
        const int el = LEGEND_ORDER[k];
        if (!m->element_count[el]) continue;
        char r[8];
        snprintf(r, sizeof(r), "× %d", m->element_count[el]);
        row(L, mol_element_name(el), r, first, el);
        first = 0;
    }
    head(L, "SYSTEMATIC NAME");
    para(L, 400, 14, MOL_TEXT2, m->iupac && *m->iupac ? m->iupac : "—", 21, PX, PW);
    L->y += 10;
    para(L, 400, 12, MOL_FAINT, m->source, 18, PX, PW);
}

static void tab_history(lay_t *L)
{
    const mol_t *m = L->m;
    if (L->g) label(L->g, "DISCOVERED", PX, L->y + 10, MOL_MUTED, MG_ALIGN_LEFT);
    L->y += 20;
    if (L->g) text_bl(L->g, F(700, 44), PX, L->y + 44, m->hist_year, mol_cat_color(m), MG_ALIGN_LEFT);
    L->y += 62;
    para(L, 500, 18, MOL_TEXT, m->hist, 27, PX, PW);
}

int mol_ui_layout_tab(mol_app_t *s, int tab, uint16_t *px, int h)
{
    mg_gfx_t g;
    lay_t L = {.s = s, .g = NULL, .m = &mol_catalog[s->mol], .y = 10};
    if (px) {
        mg_gfx_init(&g, px, PW, PX, 0, PW, h);
        mg_fill(&g, MOL_BG);
        L.g = &g;
    }
    if (tab == 0) tab_about(&L);
    else if (tab == 1) tab_structure(&L);
    else tab_history(&L);
    return (int)ceilf(L.y + 90);
}

static void draw_page(mol_app_t *s, mg_gfx_t *g0, int off)
{
    mg_gfx_t g = *g0;
    mg_gfx_clip(&g, 0, off, MOL_SCREEN, MOL_SCREEN);
    if (g.cy0 >= g.cy1) return;
    /* content */
    mg_gfx_t gc = g;
    mg_gfx_clip(&gc, 0, off + PTOP - 4, MOL_SCREEN, MOL_SCREEN);
    if (gc.cy0 < gc.cy1) {
        mg_fill(&gc, MOL_BG);
        for (int d = -1; d <= 1; ++d) {
            const int tab = s->tab + d;
            if (tab < 0 || tab >= TAB_COUNT || !s->tab_px[tab]) continue;
            const int ox = (int)lroundf(s->tab_x) + d * MOL_SCREEN;
            if (ox <= -MOL_SCREEN || ox >= MOL_SCREEN) continue;
            mg_blit(&gc, s->tab_px[tab], PW, s->tab_h[tab], PX + ox, off + PTOP - (int)lroundf(s->pscroll[tab]));
        }
        mg_vfade(&gc, off + PTOP - 4, 16, MOL_BG, 255, 0);
        mg_vfade(&gc, off + MOL_SCREEN - 40, 40, MOL_BG, 0, 242);
    }
    /* header */
    mg_gfx_t gh = g;
    mg_gfx_clip(&gh, 0, off, MOL_SCREEN, PTOP - 4);
    if (gh.cy0 < gh.cy1) {
        mg_fill(&gh, MOL_BG);
        const float y = (float)off;
        circle_btn(&gh, BTN_BACK_X, y + BTN_BACK_Y);
        mg_capsule(&gh, BTN_BACK_X - 8, y + BTN_BACK_Y - 3, BTN_BACK_X, y + BTN_BACK_Y + 5, 2.4f, MOL_TEXT, 255);
        mg_capsule(&gh, BTN_BACK_X, y + BTN_BACK_Y + 5, BTN_BACK_X + 8, y + BTN_BACK_Y - 3, 2.4f, MOL_TEXT, 255);
        const mol_t *m = &mol_catalog[s->mol];
        char buf[64];
        const mg_font_t *ft = F(700, 20);
        text_bl(&gh, ft, 240, y + 50, ellipsize(ft, m->name, 290, buf, sizeof(buf)), MOL_TEXT, MG_ALIGN_CENTER);
        formula(&gh, m->formula, 240, y + 72, 13, MOL_MUTED, MG_ALIGN_CENTER, true);
        const float tw = SEG_W / 3.0f;
        mg_rrect(&gh, SEG_X, y + SEG_Y, SEG_W, SEG_H, 18, MOL_SURFACE, 255);
        const float k = fmaxf(0.0f, fminf(2.0f, (float)s->tab - s->tab_x / MOL_SCREEN));
        mg_rrect(&gh, SEG_X + 3 + k * tw, y + SEG_Y + 3, tw - 6, SEG_H - 6, 15, MOL_SURFACE2, 255);
        mg_rrect_stroke(&gh, SEG_X + 3 + k * tw, y + SEG_Y + 3, tw - 6, SEG_H - 6, 15, 1, 0x313236, 255);
        for (int i = 0; i < TAB_COUNT; ++i) {
            text_bl(&gh, F(i == s->tab ? 600 : 500, 14), SEG_X + tw * (float)i + tw / 2, y + SEG_Y + 23, TAB_NAME[i],
                    i == s->tab ? MOL_TEXT : MOL_MUTED, MG_ALIGN_CENTER);
        }
    }
}

void mol_ui_draw(mol_app_t *s, mg_gfx_t *g)
{
    if (s->screen == SCR_BROWSE) {
        draw_browse(s, g);
        return;
    }
    const int off = (int)lroundf((1.0f - s->page) * MOL_SCREEN);
    if (off > 0) {
        mg_gfx_t gv = *g;
        mg_gfx_clip(&gv, 0, 0, MOL_SCREEN, off);
        if (gv.cy0 < gv.cy1) draw_view(s, &gv);
    }
    if (off < MOL_SCREEN) draw_page(s, g, off);
}
