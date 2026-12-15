// SPDX-License-Identifier: Apache-2.0
/* Molecules controller: state machine, touch, animation timer, caches.
 * Painting lives in mol_ui.c, molecule geometry in mol_render.c. */
#include "app_molecules.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mol_app.h"

/* Canvas APIs take the raw bind id (GSP_MOLECULES_BIND_SCREEN). */
#define GSP_BUNDLE_ENABLE_RAW_IDS 1
#include "bundle_gsp.h"

#define FRAME_MS 16             /* animation timer */
#define SPIN_FRAME_MS 33        /* auto-spin and tilt redraw at most ~30 fps */
#define BOB_FRAME_MS 66         /* Facts handle bob */
#define SLOP_PX 8
#define DOUBLE_TAP_MS 300
#define SWIPE_GROUP_PX 60
#define SWIPE_TAB_PX 60
#define ROT_PER_PX 0.011f
#define IDLE_SPIN_S 2.5f
#define SPIN_RAD_S 0.4f
#define TILT_GAIN 2.0f          /* +-30 deg of the board -> +-60 deg of the molecule */
#define TILT_RAD 0.5236f        /* 30 deg: tilt unit */
#define TILT_SMOOTH 8.0f        /* low-pass, 1/s */
#define TILT_EPS 0.004f
#define SAVE_DELAY_MS 2000
#define BENCH_MS 2000
#define TOAST_S 1.6f

static void remember(mol_app_t *s, esp_gsp_err_t err)
{
    if (err != ESP_GSP_OK) s->last_error = err;
}

static uint32_t now(const mol_app_t *s)
{
    return s->hooks.now_ms(s->hooks.ctx);
}

static void repaint(mol_app_t *s)
{
    remember(s, esp_gsp_canvas_invalidate(s->ui, GSP_MOLECULES_BIND_SCREEN));
}

static void repaint_rect(mol_app_t *s, mol_rect_t r)
{
    int x0 = r.x < 0 ? 0 : r.x, y0 = r.y < 0 ? 0 : r.y;
    int x1 = r.x + r.w > MOL_SCREEN ? MOL_SCREEN : r.x + r.w, y1 = r.y + r.h > MOL_SCREEN ? MOL_SCREEN : r.y + r.h;
    if (r.w <= 0 || r.h <= 0 || x1 <= x0 || y1 <= y0) return;
    const gsp_rect_t d = {x0, y0, x1, y1};
    remember(s, esp_gsp_canvas_invalidate_dirty(s->ui, GSP_MOLECULES_BIND_SCREEN, d));
}

static mol_rect_t rect_union(mol_rect_t a, mol_rect_t b)
{
    if (a.w <= 0) return b;
    if (b.w <= 0) return a;
    const int x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
    const int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    const int y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    return (mol_rect_t) {(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
}

static void settings_changed(mol_app_t *s)
{
    s->save_pending = true;
    s->save_at = now(s) + SAVE_DELAY_MS;
}

static void haptic(mol_app_t *s)
{
    if (s->hooks.tick) s->hooks.tick(s->hooks.ctx);
}

/* ---------- catalogue ---------- */

static int cmp_name(const void *a, const void *b)
{
    const mol_t *ma = &mol_catalog[*(const uint8_t *)a], *mb = &mol_catalog[*(const uint8_t *)b];
    const char *p = ma->short_name, *q = mb->short_name;
    while (*p && *q) {
        int cp = *p >= 'a' && *p <= 'z' ? *p - 32 : *p, cq = *q >= 'a' && *q <= 'z' ? *q - 32 : *q;
        if (cp != cq) return cp - cq;
        ++p;
        ++q;
    }
    return (unsigned char)*p - (unsigned char)*q;
}

static int cmp_size(const void *a, const void *b)
{
    const int d = mol_catalog[*(const uint8_t *)a].atom_count - mol_catalog[*(const uint8_t *)b].atom_count;
    return d ? d : cmp_name(a, b);
}

static void build_list(mol_app_t *s)
{
    s->list_count = 0;
    for (unsigned i = 0; i < mol_catalog_count && i < MOL_MAX_CATALOG; ++i) {
        if (mol_in_group(&mol_catalog[i], s->settings.grouping, s->group)) s->list[s->list_count++] = (uint8_t)i;
    }
    qsort(s->list, (size_t)s->list_count, 1, s->settings.grouping == 2 && s->group >= 0 ? cmp_size : cmp_name);
    const int rows = (s->list_count + TILE_COLS - 1) / TILE_COLS;
    s->max_scroll = fmaxf(0.0f, (float)(rows * (TILE_H + TILE_GAP) + 46 - (MOL_SCREEN - GRID_TOP)));
    mol_ui_layout_chips(s);
}

static void ensure_chip_visible(mol_app_t *s)
{
    mol_ui_layout_chips(s);
    const chip_rect_t *r = &s->chips[s->group + 1];
    if (r->x < 28) s->chip_scroll += (float)(r->x - 28);
    else if (r->x + r->w > MOL_SCREEN - 28) s->chip_scroll += (float)(r->x + r->w - (MOL_SCREEN - 28));
    s->chip_scroll = fminf(fmaxf(0.0f, s->chip_scroll), s->chip_max);
    mol_ui_layout_chips(s);
}

static void step_group(mol_app_t *s, int d)
{
    const int n = mol_group_count(s->settings.grouping);
    s->group = ((s->group + 1 + d + n + 1) % (n + 1)) - 1;
    s->swipe_x = (float)(-d * 160);
    s->scroll = s->scroll_v = 0;
    build_list(s);
    ensure_chip_visible(s);
    haptic(s);
    repaint(s);
}

static void toast(mol_app_t *s, const char *text)
{
    snprintf(s->toast, sizeof(s->toast), "%s", text);
    s->toast_t = TOAST_S;
}

/* ---------- molecule view ---------- */

static void free_tabs(mol_app_t *s)
{
    for (int i = 0; i < TAB_COUNT; ++i) {
        free(s->tab_px[i]);
        s->tab_px[i] = NULL;
        s->tab_h[i] = 0;
    }
}

static void ensure_tab(mol_app_t *s, int tab)
{
    if (tab < 0 || tab >= TAB_COUNT || s->tab_px[tab]) return;
    const uint32_t t0 = now(s);
    int h = mol_ui_layout_tab(s, tab, NULL, 0);
    if (h > TAB_MAX_H) h = TAB_MAX_H;
    s->tab_px[tab] = malloc((size_t)PW * (size_t)h * sizeof(uint16_t));
    if (!s->tab_px[tab]) {
        remember(s, ESP_GSP_ERR_NO_MEM);
        return;
    }
    s->tab_h[tab] = h;
    (void)mol_ui_layout_tab(s, tab, s->tab_px[tab], h);
    const uint32_t ms = now(s) - t0;
    ++s->bakes;
    if (ms > s->bake_ms_max) s->bake_ms_max = ms;
}

static float page_max(const mol_app_t *s, int tab)
{
    return fmaxf(0.0f, (float)(s->tab_h[tab] - (MOL_SCREEN - PTOP)));
}

static void tilt_matrix(const mol_app_t *s, float out[9])
{
    float a[9], b[9];
    mol_mat_rx(-s->tilt_s[1] * TILT_GAIN * TILT_RAD, a);
    mol_mat_ry(s->tilt_s[0] * TILT_GAIN * TILT_RAD, b);
    mol_mat_mul(a, b, out);
}

static bool tilt_active(const mol_app_t *s)
{
    return s->settings.tilt && s->tilt_avail && s->settings.view != MOL_VIEW_2D;
}

/* Rebuild the 3D scene and repaint where it was and where it is now. */
static void rebuild_scene(mol_app_t *s)
{
    s->scene_dirty = false;
    if (s->settings.view == MOL_VIEW_2D) return;
    float R[9];
    memcpy(R, s->R, sizeof(R));
    if (tilt_active(s)) {
        float T[9];
        tilt_matrix(s, T);
        mol_mat_mul(T, s->R, R);
    }
    const float scale = 0.75f + 0.25f * fminf(1.0f, s->trans);
    const mol_rect_t before = rect_union(s->submitted, mol_ui_bubble_rect(s));
    mol_scene_build(&s->scene, &mol_catalog[s->mol], R, VIEW_CX, VIEW_CY, VIEW_FIT * scale, s->settings.view);
    s->tilt_built[0] = s->tilt_s[0];
    s->tilt_built[1] = s->tilt_s[1];
    s->submitted = s->scene.bounds;
    if (s->page < 0.999f) {
        repaint_rect(s, rect_union(before, rect_union(s->scene.bounds, mol_ui_bubble_rect(s))));
    }
}

static void open_mol(mol_app_t *s, int index)
{
    s->mol = index;
    mol_initial_orientation(&mol_catalog[index], s->R0);
    memcpy(s->R, s->R0, sizeof(s->R));
    s->vx = s->vy = s->idle = 0;
    s->trans = 0;
    s->sel = -1;
    s->menu = false;
    s->page = s->page_target = 0;
    s->tab = 0;
    s->tab_x = 0;
    s->pv = 0;
    memset(s->pscroll, 0, sizeof(s->pscroll));
    s->tilt_ref[0] = s->tilt_raw[0];
    s->tilt_ref[1] = s->tilt_raw[1];
    s->tilt_s[0] = s->tilt_s[1] = 0;
    s->screen = SCR_VIEW;
    free_tabs(s);
    mol_ui_bake_view_layer(s);
    s->submitted = (mol_rect_t) {0, 0, 0, 0};
    rebuild_scene(s);
    repaint(s);
}

static void step_mol(mol_app_t *s, int d)
{
    int i = 0;
    while (i < s->list_count && s->list[i] != s->mol) ++i;
    if (i >= s->list_count) i = 0;
    open_mol(s, s->list[(i + d + s->list_count) % s->list_count]);
    s->trans = 0.4f;
    haptic(s);
}

static void open_page(mol_app_t *s)
{
    ensure_tab(s, s->tab);
    s->page_target = 1;
    s->menu = false;
}

static void back(mol_app_t *s)
{
    if (s->screen != SCR_VIEW) return;
    if (s->menu) {
        s->menu = false;
        repaint(s);
    } else if (s->page_target > 0.5f) {
        s->page_target = 0;
    } else {
        s->screen = SCR_BROWSE;
        free_tabs(s);
        repaint(s);
    }
}

static void set_view(mol_app_t *s, int view)
{
    s->settings.view = (uint8_t)view;
    s->sel = -1;
    s->menu = false;
    settings_changed(s);
    rebuild_scene(s);
    repaint(s);
}

/* ---------- taps ---------- */

static bool in_circle(int x, int y, float cx, float cy, float r)
{
    const float dx = (float)x - cx, dy = (float)y - cy;
    return dx * dx + dy * dy <= (r + 6) * (r + 6);
}

static bool in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x <= rx + rw && y >= ry && y <= ry + rh;
}

static void tap_browse(mol_app_t *s, int x, int y)
{
    const char *pt = mol_grouping_name(s->settings.grouping);
    const int pw = mg_text_width(mg_font(600, 14), pt) + 44, px = 436 - pw;
    if (in_rect(x, y, px - 6, 24, pw + 12, 48)) {
        s->settings.grouping = (uint8_t)((s->settings.grouping + 1) % MOL_GROUPINGS);
        s->group = -1;
        s->scroll = s->scroll_v = s->chip_scroll = 0;
        build_list(s);
        char t[48];
        snprintf(t, sizeof(t), "Grouped by %s", mol_grouping_name(s->settings.grouping));
        toast(s, t);
        settings_changed(s);
        haptic(s);
        repaint(s);
        return;
    }
    for (int i = 0; i < s->chip_count; ++i) {
        const chip_rect_t *r = &s->chips[i];
        if (in_rect(x, y, r->x, r->y - 4, r->w, 38)) {
            s->group = i - 1;
            s->scroll = s->scroll_v = 0;
            build_list(s);
            ensure_chip_visible(s);
            haptic(s);
            repaint(s);
            return;
        }
    }
    if (y <= GRID_TOP - 4) return;
    const int gx = x - GRID_LEFT - (int)lroundf(s->swipe_x), gy = y - GRID_TOP + (int)lroundf(s->scroll);
    if (gx < 0 || gy < 0) return;
    const int c = gx / (TILE_W + TILE_GAP), r = gy / (TILE_H + TILE_GAP);
    if (c >= TILE_COLS || gx % (TILE_W + TILE_GAP) >= TILE_W || gy % (TILE_H + TILE_GAP) >= TILE_H) return;
    const int i = r * TILE_COLS + c;
    if (i < s->list_count) {
        haptic(s);
        open_mol(s, s->list[i]);
    }
}

static void tap_view(mol_app_t *s, int x, int y)
{
    if (s->menu) {
        const int r0 = MENU_Y + 38;
        if (in_rect(x, y, MENU_X, r0, MENU_W, MOL_VIEW_COUNT * MENU_ROW)) {
            set_view(s, (y - r0) / MENU_ROW);
            return;
        }
        const int ty = MENU_Y + 38 + MOL_VIEW_COUNT * MENU_ROW + 8;
        if (in_rect(x, y, MENU_X, ty, MENU_W, 46) && s->tilt_avail) {
            s->settings.tilt = !s->settings.tilt;
            s->tilt_ref[0] = s->tilt_raw[0];
            s->tilt_ref[1] = s->tilt_raw[1];
            s->tilt_s[0] = s->tilt_s[1] = 0;
            settings_changed(s);
            rebuild_scene(s);
            repaint(s);
            return;
        }
        s->menu = false;
        repaint(s);
        return;
    }
    if (in_circle(x, y, BTN_BACK_X, BTN_BACK_Y, BTN_R)) {
        back(s);
        return;
    }
    if (in_circle(x, y, BTN_MENU_X, BTN_MENU_Y, BTN_R)) {
        s->menu = true;
        repaint(s);
        return;
    }
    if (in_circle(x, y, 22, 250, 22)) {
        step_mol(s, -1);
        return;
    }
    if (in_circle(x, y, 458, 250, 22)) {
        step_mol(s, 1);
        return;
    }
    if (y > 425 && abs(x - 240) < 70) {
        open_page(s);
        return;
    }
    const uint32_t t = now(s);
    if (t - s->last_tap < DOUBLE_TAP_MS) {
        memcpy(s->R, s->R0, sizeof(s->R));
        s->vx = s->vy = 0;
        s->sel = -1;
        s->tilt_ref[0] = s->tilt_raw[0];
        s->tilt_ref[1] = s->tilt_raw[1];
        s->tilt_s[0] = s->tilt_s[1] = 0;
        s->last_tap = 0;
        rebuild_scene(s);
        return;
    }
    s->last_tap = t;
    if (s->settings.view == MOL_VIEW_2D) return;
    const int hit = mol_scene_hit(&s->scene, x, y);
    const mol_rect_t old = mol_ui_bubble_rect(s);
    s->sel = hit == s->sel ? -1 : hit;
    if (s->sel >= 0) haptic(s);
    /* Dimming changes every atom colour. */
    repaint_rect(s, rect_union(old, rect_union(s->scene.bounds, mol_ui_bubble_rect(s))));
}

static void tap_page(mol_app_t *s, int x, int y)
{
    if (in_circle(x, y, BTN_BACK_X, BTN_BACK_Y, BTN_R)) {
        back(s);
        return;
    }
    const float tw = SEG_W / 3.0f;
    for (int i = 0; i < TAB_COUNT; ++i) {
        if (in_rect(x, y, SEG_X + (int)(tw * (float)i), SEG_Y - 6, (int)tw, SEG_H + 12) && i != s->tab) {
            s->tab = i;
            s->tab_x = 0;
            s->pv = 0;
            ensure_tab(s, i);
            haptic(s);
            repaint(s);
            return;
        }
    }
}

/* ---------- touch ---------- */

static bool page_open(const mol_app_t *s)
{
    return s->screen == SCR_VIEW && s->page_target > 0.5f && s->page > 0.99f;
}

static void rotate_by(mol_app_t *s, float dx, float dy, float dtm)
{
    if (s->settings.view == MOL_VIEW_2D) return;
    const float ax = dx * ROT_PER_PX, ay = dy * ROT_PER_PX;
    float a[9], b[9], c[9];
    mol_mat_ry(ax, a);
    mol_mat_rx(ay, b);
    mol_mat_mul(a, b, c);
    mol_mat_mul(c, s->R, s->R);
    mol_mat_ortho(s->R);
    s->vx = fmaxf(-0.25f, fminf(0.25f, ax * 16 / dtm));
    s->vy = fmaxf(-0.25f, fminf(0.25f, ay * 16 / dtm));
    s->scene_dirty = true;
}

static void on_pointer(esp_gsp_handle_t ui, int32_t x, int32_t y, bool pressed, void *ctx)
{
    mol_app_t *s = ctx;
    (void)ui;
    const uint32_t t = now(s);
    if (pressed && s->drag == DRAG_NONE) {
        s->drag = DRAG_PENDING;
        s->x0 = s->x = x;
        s->y0 = s->y = y;
        s->t_last = t;
        s->moved = false;
        s->vx = s->vy = s->scroll_v = s->pv = 0;
        s->idle = 0;
        return;
    }
    if (s->drag == DRAG_NONE) return;
    if (pressed) {
        if (x == s->x && y == s->y) return;
        const float dtm = fmaxf(1.0f, (float)(t - s->t_last));
        const float dx = (float)(x - s->x), dy = (float)(y - s->y);
        if (!s->moved && (abs(x - s->x0) > SLOP_PX || abs(y - s->y0) > SLOP_PX)) {
            s->moved = true;
            const bool hor = abs(x - s->x0) > abs(y - s->y0);
            if (s->screen == SCR_BROWSE) {
                s->drag = s->y0 >= 72 && s->y0 <= 110 ? DRAG_CHIPS : s->y0 < GRID_TOP - 4 ? DRAG_IGNORE
                          : hor ? DRAG_SWIPE : DRAG_SCROLL;
            } else if (page_open(s)) {
                s->drag = hor ? DRAG_TAB : (y > s->y0 && s->pscroll[s->tab] <= 0) ? DRAG_PCLOSE : DRAG_PSCROLL;
            } else if (s->menu || s->page_target > 0.5f) {
                s->drag = DRAG_IGNORE;
            } else if (s->y0 > 420 && !hor && y < s->y0) {
                s->drag = DRAG_POPEN;
                ensure_tab(s, s->tab);
            } else {
                s->drag = DRAG_ROTATE;
            }
        }
        switch (s->drag) {
        case DRAG_SCROLL:
            s->scroll -= dy;
            s->scroll_v = -dy / dtm * 1000;
            repaint_rect(s, (mol_rect_t) {0, GRID_TOP - 4, MOL_SCREEN, MOL_SCREEN - GRID_TOP + 4});
            break;
        case DRAG_CHIPS:
            s->chip_scroll = fminf(fmaxf(0.0f, s->chip_scroll - dx), s->chip_max);
            mol_ui_layout_chips(s);
            repaint_rect(s, (mol_rect_t) {0, 72, MOL_SCREEN, 40});
            break;
        case DRAG_SWIPE:
            s->swipe_x += dx;
            repaint_rect(s, (mol_rect_t) {0, GRID_TOP - 4, MOL_SCREEN, MOL_SCREEN - GRID_TOP + 4});
            break;
        case DRAG_ROTATE:
            rotate_by(s, dx, dy, dtm);
            break;
        case DRAG_POPEN:
            s->page = fminf(1.0f, fmaxf(0.0f, (float)(s->y0 - y) / 300.0f));
            repaint(s);
            break;
        case DRAG_PCLOSE:
            s->page = fminf(1.0f, fmaxf(0.0f, 1.0f - (float)(y - s->y0) / 300.0f));
            repaint(s);
            break;
        case DRAG_PSCROLL:
            s->pscroll[s->tab] -= dy;
            s->pv = -dy / dtm * 1000;
            repaint_rect(s, (mol_rect_t) {0, PTOP - 4, MOL_SCREEN, MOL_SCREEN - PTOP + 4});
            break;
        case DRAG_TAB:
            s->tab_x += dx;
            if ((s->tab == 0 && s->tab_x > 0) || (s->tab == TAB_COUNT - 1 && s->tab_x < 0)) s->tab_x -= dx * 0.7f;
            ensure_tab(s, s->tab_x < 0 ? s->tab + 1 : s->tab - 1);
            repaint(s);
            break;
        default:
            break;
        }
        s->x = x;
        s->y = y;
        s->t_last = t;
        return;
    }
    /* release */
    const drag_t mode = s->drag;
    s->drag = DRAG_NONE;
    if (t - s->t_last > 90) s->vx = s->vy = s->scroll_v = s->pv = 0;
    s->idle = 0;
    if (s->screen == SCR_BROWSE) {
        if (mode == DRAG_SWIPE) {
            if (fabsf(s->swipe_x) > SWIPE_GROUP_PX) step_group(s, s->swipe_x < 0 ? 1 : -1);
        } else if (!s->moved) {
            tap_browse(s, s->x, s->y);
        }
    } else if (mode == DRAG_POPEN) {
        s->page_target = s->page > 0.25f ? 1.0f : 0.0f;
    } else if (mode == DRAG_PCLOSE) {
        s->page_target = s->page < 0.8f ? 0.0f : 1.0f;
    } else if (mode == DRAG_TAB) {
        if (fabsf(s->tab_x) > SWIPE_TAB_PX) {
            const int d = s->tab_x < 0 ? 1 : -1;
            const int nt = s->tab + d < 0 ? 0 : s->tab + d >= TAB_COUNT ? TAB_COUNT - 1 : s->tab + d;
            if (nt != s->tab) {
                s->tab_x += (float)(d * MOL_SCREEN);
                s->tab = nt;
                s->pv = 0;
                ensure_tab(s, nt);
                haptic(s);
            }
        }
    } else if (!s->moved) {
        if (page_open(s)) tap_page(s, s->x, s->y);
        else tap_view(s, s->x, s->y);
    }
}

/* ---------- timer ---------- */

static float spring(float v, float lo, float hi, float dt)
{
    const float k = powf(0.001f, dt);
    return v < lo ? lo + (v - lo) * k : v > hi ? hi + (v - hi) * k : v;
}

static void tick_browse(mol_app_t *s, float dt)
{
    if (s->drag != DRAG_NONE) return;
    const float sc = s->scroll, sw = s->swipe_x;
    s->scroll += s->scroll_v * dt;
    s->scroll_v *= powf(0.03f, dt);
    if (fabsf(s->scroll_v) < 4) s->scroll_v = 0;
    s->scroll = spring(s->scroll, 0, s->max_scroll, dt);
    if (s->scroll < 0 && s->scroll > -0.4f) s->scroll = 0;
    if (s->scroll > s->max_scroll && s->scroll < s->max_scroll + 0.4f) s->scroll = s->max_scroll;
    s->swipe_x *= powf(0.0005f, dt);
    if (fabsf(s->swipe_x) < 0.4f) s->swipe_x = 0;
    if (s->scroll != sc || s->swipe_x != sw) {
        repaint_rect(s, (mol_rect_t) {0, GRID_TOP - 4, MOL_SCREEN, MOL_SCREEN - GRID_TOP + 4});
        return;
    }
    /* Idle: bake one missing tile of the current list per tick. */
    for (int i = 0; i < s->list_count; ++i) {
        if (!s->tile_ready[s->list[i]]) {
            const uint32_t t0 = now(s);
            mol_ui_bake_tile(s, s->list[i]);
            const uint32_t ms = now(s) - t0;
            ++s->bakes;
            if (ms > s->bake_ms_max) s->bake_ms_max = ms;
            break;
        }
    }
}

static void tick_view(mol_app_t *s, float dt, uint32_t t)
{
    /* tilt */
    if (tilt_active(s)) {
        const float tx = s->tilt_raw[0] - s->tilt_ref[0], ty = s->tilt_raw[1] - s->tilt_ref[1];
        const float k = fminf(1.0f, dt * TILT_SMOOTH);
        if (fabsf(tx - s->tilt_s[0]) + fabsf(ty - s->tilt_s[1]) > TILT_EPS) s->idle = 0;
        s->tilt_s[0] += (tx - s->tilt_s[0]) * k;
        s->tilt_s[1] += (ty - s->tilt_s[1]) * k;
        if (fabsf(s->tilt_s[0] - s->tilt_built[0]) + fabsf(s->tilt_s[1] - s->tilt_built[1]) > TILT_EPS) {
            s->scene_dirty = true;
        }
    }
    /* entry zoom */
    if (s->trans < 1) {
        s->trans = fminf(1.0f, s->trans + dt * 4);
        s->scene_dirty = true;
    }
    /* Facts page slide */
    if (s->drag != DRAG_POPEN && s->drag != DRAG_PCLOSE && s->page != s->page_target) {
        s->page += (s->page_target - s->page) * fminf(1.0f, dt * 12);
        if (fabsf(s->page - s->page_target) < 0.002f) s->page = s->page_target;
        if (s->page_target > 0.5f) ensure_tab(s, s->tab);
        repaint(s);
        if (s->page < 0.999f && s->page_target < 0.5f) s->scene_dirty = true;
    }
    if (page_open(s) && s->drag == DRAG_NONE) {
        const int tb = s->tab;
        const float ps = s->pscroll[tb], tx = s->tab_x;
        s->pscroll[tb] += s->pv * dt;
        s->pv *= powf(0.03f, dt);
        if (fabsf(s->pv) < 4) s->pv = 0;
        const float hi = page_max(s, tb);
        s->pscroll[tb] = spring(s->pscroll[tb], 0, hi, dt);
        if (s->pscroll[tb] < 0 && s->pscroll[tb] > -0.4f) s->pscroll[tb] = 0;
        if (s->pscroll[tb] > hi && s->pscroll[tb] < hi + 0.4f) s->pscroll[tb] = hi;
        s->tab_x *= powf(0.0005f, dt);
        if (fabsf(s->tab_x) < 0.4f) s->tab_x = 0;
        if (s->tab_x != tx) repaint(s);
        else if (s->pscroll[tb] != ps) repaint_rect(s, (mol_rect_t) {0, PTOP - 4, MOL_SCREEN, MOL_SCREEN - PTOP + 4});
        else {
            for (int i = 0; i < TAB_COUNT; ++i) {
                if (!s->tab_px[i]) {
                    ensure_tab(s, i);     /* idle prebake of the other tabs */
                    break;
                }
            }
        }
    }
    if (s->page > 0.001f) return;
    /* rotation: inertia, then auto-spin after a pause */
    if (s->drag != DRAG_ROTATE && !s->menu && s->settings.view != MOL_VIEW_2D) {
        s->idle += dt;
        if (fabsf(s->vx) + fabsf(s->vy) > 0.0002f) {
            float a[9], b[9], c[9];
            mol_mat_ry(s->vx, a);
            mol_mat_rx(s->vy, b);
            mol_mat_mul(a, b, c);
            mol_mat_mul(c, s->R, s->R);
            mol_mat_ortho(s->R);
            s->vx *= powf(0.05f, dt);
            s->vy *= powf(0.05f, dt);
            s->scene_dirty = true;
        } else if (s->idle > IDLE_SPIN_S) {
            const float k = fminf(1.0f, (s->idle - IDLE_SPIN_S) / 1.5f);
            float a[9];
            mol_mat_ry(SPIN_RAD_S * dt * k, a);
            mol_mat_mul(a, s->R, s->R);
            mol_mat_ortho(s->R);
            s->scene_dirty = true;
        }
    }
    if (s->scene_dirty && (s->drag == DRAG_ROTATE || s->trans < 1 || t - s->spin_ms >= SPIN_FRAME_MS)) {
        s->spin_ms = t;
        rebuild_scene(s);
    }
    /* Facts handle bob */
    if (!s->menu && t - s->bob_ms >= BOB_FRAME_MS) {
        s->bob_ms = t;
        repaint_rect(s, (mol_rect_t) {226, 428, 28, 20});
    }
}

static void frame_tick(esp_gsp_handle_t ui, void *ctx)
{
    mol_app_t *s = ctx;
    (void)ui;
    const uint32_t t = now(s);
    float dt = (float)(t - s->last_ms) / 1000.0f;
    s->last_ms = t;
    if (dt > 0.1f) dt = 0.1f;
    s->bob_t += dt;

    if (s->hooks.poll_back && s->hooks.poll_back(s->hooks.ctx)) back(s);
    if (s->hooks.read_tilt) {
        float x, y;
        if (s->hooks.read_tilt(&x, &y, s->hooks.ctx)) {
            if (!s->tilt_avail) {
                s->tilt_ref[0] = x;
                s->tilt_ref[1] = y;
            }
            s->tilt_avail = true;
            s->tilt_raw[0] = x;
            s->tilt_raw[1] = y;
        }
    }
    if (s->toast_t > 0) {
        s->toast_t -= dt;
        if (s->toast_t <= 0) repaint_rect(s, (mol_rect_t) {0, 96, MOL_SCREEN, 36});
    }
    if (s->screen == SCR_BROWSE) tick_browse(s, dt);
    else tick_view(s, dt, t);

    if (s->save_pending && (int32_t)(t - s->save_at) >= 0) {
        s->save_pending = false;
        if (s->hooks.save_settings) s->hooks.save_settings(&s->settings, s->hooks.ctx);
    }
    if (s->benchmark && (int32_t)(t - s->bench_at) >= 0) {
        if (s->hooks.log) {
            char line[128];
            snprintf(line, sizeof(line), "fps=%.1f draw_avg=%.1fms draw_max=%ums bakes=%u bake_max=%ums err=%d",
                     (double)s->frames * 1000.0 / BENCH_MS,
                     s->frames ? (double)s->draw_ms_sum / s->frames : 0.0, (unsigned)s->draw_ms_max,
                     (unsigned)s->bakes, (unsigned)s->bake_ms_max, (int)s->last_error);
            s->hooks.log(line, s->hooks.ctx);
        }
        s->frames = s->bakes = s->bake_ms_max = s->draw_ms_max = s->draw_ms_sum = 0;
        s->bench_at = t + BENCH_MS;
    }
}

static void draw_screen(const esp_gsp_canvas_surface_t *surface, void *ctx)
{
    mol_app_t *s = ctx;
    if (surface->pixel_format != ESP_GSP_CANVAS_PIXEL_RGB565) return;
    const uint32_t t0 = s->benchmark ? now(s) : 0;
    mg_gfx_t g;
    mg_gfx_init(&g, surface->pixels, (int)(surface->stride_bytes / 2), surface->x, surface->y, surface->width,
                surface->height);
    mol_ui_draw(s, &g);
    if (s->benchmark) {
        const uint32_t ms = now(s) - t0;
        ++s->frames;
        s->draw_ms_sum += ms;
        if (ms > s->draw_ms_max) s->draw_ms_max = ms;
    }
}

/* ---------- lifecycle ---------- */

static void release(mol_app_t *s)
{
    if (!s) return;
    free_tabs(s);
    free(s->view_layer);
    free(s->tile_pool);
    free(s);
}

esp_gsp_err_t app_molecules_create(esp_gsp_handle_t ui, const app_molecules_config_t *config,
                                   app_molecules_handle_t *out)
{
    if (!ui || !config || !out || !config->hooks.now_ms || mol_catalog_count > MOL_MAX_CATALOG) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out = NULL;
    mol_app_t *s = calloc(1, sizeof(*s));
    if (!s) return ESP_GSP_ERR_NO_MEM;
    s->ui = ui;
    s->hooks = config->hooks;
    s->benchmark = config->benchmark;
    s->settings = config->settings;
    if (s->settings.grouping >= MOL_GROUPINGS) s->settings.grouping = 0;
    if (s->settings.view >= MOL_VIEW_COUNT) s->settings.view = 0;
    s->sel = -1;
    s->view_layer = malloc((size_t)MOL_SCREEN * MOL_SCREEN * sizeof(uint16_t));
    s->tile_pool = malloc((size_t)mol_catalog_count * TILE_W * TILE_H * sizeof(uint16_t));
    if (!s->view_layer || !s->tile_pool) {
        release(s);
        return ESP_GSP_ERR_NO_MEM;
    }
    s->group = config->open_group >= -1 && config->open_group < mol_group_count(s->settings.grouping)
               ? config->open_group : -1;
    build_list(s);
    ensure_chip_visible(s);
    s->last_ms = s->bench_at = now(s);
    if (config->open_key) {
        for (unsigned i = 0; i < mol_catalog_count; ++i) {
            if (strcmp(mol_catalog[i].key, config->open_key) == 0) {
                open_mol(s, (int)i);
                s->trans = 1;
                rebuild_scene(s);
                if (config->open_tab >= 0 && config->open_tab < TAB_COUNT) {
                    s->tab = config->open_tab;
                    ensure_tab(s, s->tab);
                    s->page = s->page_target = 1;
                }
                break;
            }
        }
    }
    /* State is complete before the canvas can call back. */
    esp_gsp_err_t err = esp_gsp_canvas_set_draw_cb(ui, GSP_MOLECULES_BIND_SCREEN, draw_screen, s);
    if (err == ESP_GSP_OK) {
        s->timer = esp_gsp_timer_create(ui, FRAME_MS, frame_tick, s);
        err = s->timer ? ESP_GSP_OK : ESP_GSP_ERR_NO_MEM;
    }
    if (err == ESP_GSP_OK) err = esp_gsp_set_pointer_observer(ui, on_pointer, s);
    if (err != ESP_GSP_OK) {
        if (s->timer) (void)esp_gsp_timer_delete(ui, s->timer);
        (void)esp_gsp_canvas_stop(ui, GSP_MOLECULES_BIND_SCREEN);
        (void)esp_gsp_flush(ui, 250);
        release(s);
        return err;
    }
    repaint(s);
    *out = s;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_molecules_destroy(app_molecules_handle_t *handle)
{
    if (!handle || !*handle) return ESP_GSP_ERR_INVALID_ARG;
    mol_app_t *s = *handle;
    (void)esp_gsp_set_pointer_observer(s->ui, NULL, NULL);
    if (s->timer) (void)esp_gsp_timer_delete(s->ui, s->timer);
    (void)esp_gsp_canvas_stop(s->ui, GSP_MOLECULES_BIND_SCREEN);
    (void)esp_gsp_flush(s->ui, 250);
    release(s);
    *handle = NULL;
    return ESP_GSP_OK;
}
