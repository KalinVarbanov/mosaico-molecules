// SPDX-License-Identifier: Apache-2.0
#pragma once

/* Controller state shared by app_molecules.c (logic, input, timer) and
 * mol_ui.c (painting). Private to the component. */

#include <stdbool.h>
#include <stdint.h>

#include "app_molecules.h"
#include "mg_gfx.h"
#include "mol_data.h"
#include "mol_render.h"
#include "mol_style.h"

#define MOL_MAX_CATALOG 64
#define MOL_GROUPINGS 4
#define MOL_MAX_CHIPS 7

/* Catalogue grid */
#define GRID_TOP 114
#define GRID_LEFT 20
#define TILE_W 140
#define TILE_H 146
#define TILE_GAP 10
#define TILE_COLS 3

/* Molecule view */
#define VIEW_CX 240
#define VIEW_CY 240
#define VIEW_FIT 180
#define BTN_BACK_X 54
#define BTN_BACK_Y 54
#define BTN_MENU_X 426
#define BTN_MENU_Y 54
#define BTN_R 24
#define MENU_X 216
#define MENU_Y 86
#define MENU_W 224
#define MENU_ROW 40
#define MENU_H (MOL_VIEW_COUNT * MENU_ROW + 16 + 30 + 54)

/* Facts page */
#define PX 38
#define PW (MOL_SCREEN - 2 * PX)
#define PTOP 134
#define TAB_COUNT 3
#define TAB_MAX_H 4000
#define SEG_X 70
#define SEG_W 340
#define SEG_Y 88
#define SEG_H 36

typedef enum { SCR_BROWSE = 0, SCR_VIEW } scr_t;

typedef enum {
    DRAG_NONE = 0, DRAG_PENDING, DRAG_IGNORE, DRAG_SCROLL, DRAG_CHIPS, DRAG_SWIPE,
    DRAG_ROTATE, DRAG_POPEN, DRAG_PCLOSE, DRAG_PSCROLL, DRAG_TAB
} drag_t;

typedef struct {
    int16_t x, y, w;
} chip_rect_t;

struct app_molecules {
    esp_gsp_handle_t ui;
    app_molecules_hooks_t hooks;
    void *timer;
    bool benchmark;
    esp_gsp_err_t last_error;
    app_molecules_settings_t settings;

    /* catalogue */
    int group;                          /* chip: -1 = All */
    uint8_t list[MOL_MAX_CATALOG];
    int list_count;
    float scroll, scroll_v, max_scroll, swipe_x, chip_scroll, chip_max;
    chip_rect_t chips[MOL_MAX_CHIPS + 1];
    int chip_count;
    uint16_t *tile_pool;                /* catalogue tiles, TILE_W x TILE_H each */
    bool tile_ready[MOL_MAX_CATALOG];
    char toast[48];
    float toast_t;

    /* molecule view */
    scr_t screen;
    int mol;
    float R[9], R0[9];
    float vx, vy, idle, trans;
    int sel;
    bool menu;
    bool tilt_avail;
    float tilt_raw[2], tilt_ref[2], tilt_s[2], tilt_built[2];
    mol_scene_t scene;                  /* the view (3D) */
    mol_scene_t work;                   /* thumbnails and 2D formulas */
    mol_rect_t submitted;               /* bounds of the last scene sent to the screen */
    bool scene_dirty;
    uint16_t *view_layer;               /* background + category glow */
    float bob_t;
    uint32_t bob_ms, spin_ms;

    /* facts page */
    float page, page_target;
    int tab;
    float tab_x;
    float pscroll[TAB_COUNT], pv;
    uint16_t *tab_px[TAB_COUNT];
    int tab_h[TAB_COUNT];

    /* touch */
    drag_t drag;
    int32_t x0, y0, x, y;
    uint32_t t_last, last_tap;
    bool moved;

    /* timing, persistence, diagnostics */
    uint32_t last_ms;
    bool save_pending;
    uint32_t save_at;
    uint32_t frames, bench_at, draw_ms_max, draw_ms_sum, bakes, bake_ms_max;
};

typedef struct app_molecules mol_app_t;

/* ---- mol_ui.c ---- */
const char *mol_grouping_name(int grouping);
int mol_group_count(int grouping);
const char *mol_group_name(int grouping, int group);
uint32_t mol_group_color(int grouping, int group);
bool mol_in_group(const mol_t *m, int grouping, int group);
uint32_t mol_cat_color(const mol_t *m);

void mol_ui_layout_chips(mol_app_t *s);
void mol_ui_bake_tile(mol_app_t *s, int index);
void mol_ui_bake_view_layer(mol_app_t *s);
/** Lay out (and paint when px != NULL) a Facts tab; returns its height. */
int mol_ui_layout_tab(mol_app_t *s, int tab, uint16_t *px, int h);
mol_rect_t mol_ui_bubble_rect(const mol_app_t *s);
void mol_ui_draw(mol_app_t *s, mg_gfx_t *g);
