// SPDX-License-Identifier: Apache-2.0
/* Renders the screens used by the store images with the app's own renderer
 * and screen code. Output: 480x480 PPM files in <out_dir>. See README.md. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mol_app.h"

static uint16_t frame[MOL_SCREEN * MOL_SCREEN];
static mol_app_t app;

static void save(const char *dir, const char *name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(1);
    }
    fprintf(f, "P6 %d %d 255\n", MOL_SCREEN, MOL_SCREEN);
    for (int i = 0; i < MOL_SCREEN * MOL_SCREEN; ++i) {
        const uint16_t c = frame[i];
        const unsigned char rgb[3] = {(unsigned char)(((c >> 11) & 31) * 255 / 31),
                                      (unsigned char)(((c >> 5) & 63) * 255 / 63), (unsigned char)((c & 31) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void draw(const char *dir, const char *name)
{
    mg_gfx_t g;
    mg_gfx_init(&g, frame, MOL_SCREEN, 0, 0, MOL_SCREEN, MOL_SCREEN);
    mol_ui_draw(&app, &g);
    save(dir, name);
}

static int find(const char *key)
{
    for (unsigned i = 0; i < mol_catalog_count; ++i) {
        if (!strcmp(mol_catalog[i].key, key)) return (int)i;
    }
    fprintf(stderr, "unknown molecule %s\n", key);
    exit(1);
}

static void browse(int grouping, int group)
{
    app.screen = SCR_BROWSE;
    app.settings.grouping = (uint8_t)grouping;
    app.group = group;
    app.list_count = 0;
    for (unsigned i = 0; i < mol_catalog_count; ++i) {
        if (mol_in_group(&mol_catalog[i], grouping, group)) app.list[app.list_count++] = (uint8_t)i;
    }
    mol_ui_layout_chips(&app);
    app.scroll = 0;
    app.max_scroll = 1000;
}

/* Molecule view; (ax, ay) turn the default pose like a drag or a tilt would (radians). */
static void view(const char *key, int v, float ax, float ay)
{
    const int i = find(key);
    float R0[9], rx[9], ry[9], t[9];
    app.screen = SCR_VIEW;
    app.mol = i;
    app.settings.view = (uint8_t)v;
    app.page = 0;
    app.sel = -1;
    app.menu = false;
    mol_ui_bake_view_layer(&app);
    mol_initial_orientation(&mol_catalog[i], R0);
    mol_mat_rx(ax, rx);
    mol_mat_ry(ay, ry);
    mol_mat_mul(rx, ry, t);
    mol_mat_mul(t, R0, app.R);
    if (v != MOL_VIEW_2D) {
        mol_scene_build(&app.scene, &mol_catalog[i], app.R, VIEW_CX, VIEW_CY, VIEW_FIT, v);
    }
}

static void pages(const char *dir, const char *key)
{
    char name[64];
    app.mol = find(key);
    for (int t = 0; t < TAB_COUNT; ++t) {
        free(app.tab_px[t]);
        app.tab_h[t] = mol_ui_layout_tab(&app, t, NULL, 0);
        app.tab_px[t] = malloc((size_t)PW * app.tab_h[t] * 2);
        mol_ui_layout_tab(&app, t, app.tab_px[t], app.tab_h[t]);
        app.pscroll[t] = 0;
    }
    app.screen = SCR_VIEW;
    app.page = 1;
    for (int t = 0; t < TAB_COUNT; ++t) {
        app.tab = t;
        snprintf(name, sizeof(name), "page_%s_%d", key, t);
        draw(dir, name);
    }
    app.page = 0;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    char name[64];
    app.view_layer = malloc((size_t)MOL_SCREEN * MOL_SCREEN * 2);
    app.tile_pool = malloc((size_t)mol_catalog_count * TILE_W * TILE_H * 2);
    app.sel = -1;
    for (unsigned i = 0; i < mol_catalog_count; ++i) mol_ui_bake_tile(&app, (int)i);

    browse(0, -1);
    draw(dir, "browse_all");
    for (int gr = 0; gr < MOL_GROUPINGS; ++gr) {
        for (int k = 0; k < mol_group_count(gr); ++k) {
            browse(gr, k);
            snprintf(name, sizeof(name), "browse_%d_%d", gr, k);
            draw(dir, name);
        }
    }

    /* every view of a few molecules */
    static const char *const VIEWS[] = {"caffeine", "serotonin", "capsaicin", "lsd", "dopamine"};
    for (size_t k = 0; k < sizeof(VIEWS) / sizeof(VIEWS[0]); ++k) {
        for (int v = 0; v < MOL_VIEW_COUNT; ++v) {
            view(VIEWS[k], v, 0, 0);
            snprintf(name, sizeof(name), "view_%s_%d", VIEWS[k], v);
            draw(dir, name);
        }
    }
    /* heroes in the default ball-and-stick view */
    static const char *const HEROES[] = {"adrenaline", "thc", "atp", "cholesterol", "nicotine", "testosterone",
                                         "aspirin", "glucose", "ethanol", "water", "morphine", "psilocybin"
                                        };
    for (size_t k = 0; k < sizeof(HEROES) / sizeof(HEROES[0]); ++k) {
        view(HEROES[k], MOL_VIEW_BALLS, 0, 0);
        snprintf(name, sizeof(name), "hero_%s", HEROES[k]);
        draw(dir, name);
    }
    /* one molecule turned three ways (drag / tilt) */
    static const float TURN[][2] = {{0.55f, -0.6f}, {0.0f, 0.0f}, {0.7f, 0.9f}};
    for (int k = 0; k < 3; ++k) {
        view("serotonin", MOL_VIEW_BALLS, TURN[k][0], TURN[k][1]);
        snprintf(name, sizeof(name), "turn_%d", k);
        draw(dir, name);
    }
    /* tapped atom: nitrogen of nicotine */
    view("nicotine", MOL_VIEW_BALLS, 0, 0);
    for (int a = 0; a < mol_catalog[app.mol].atom_count; ++a) {
        if (mol_catalog[app.mol].atoms[a].el == 2) {   /* HCNOSP: 2 = N */
            app.sel = a;
            break;
        }
    }
    draw(dir, "select_nicotine");
    app.sel = -1;
    /* view menu */
    view("caffeine", MOL_VIEW_SPACE, 0, 0);
    app.menu = true;
    app.tilt_avail = true;
    app.settings.tilt = true;
    draw(dir, "menu_caffeine");
    app.menu = false;

    static const char *const PAGES[] = {"caffeine", "aspirin", "penicillin", "lsd", "nicotine", "thc"};
    for (size_t k = 0; k < sizeof(PAGES) / sizeof(PAGES[0]); ++k) pages(dir, PAGES[k]);
    return 0;
}
