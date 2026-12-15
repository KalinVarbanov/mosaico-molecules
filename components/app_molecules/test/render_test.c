// SPDX-License-Identifier: Apache-2.0
/* Host render check: paints every screen into PPM files, times the work and
 * checks every catalogue string against the glyph sets of the fonts that draw it.
 * Build and run (MSYS2 gcc; esp_gsp.h only provides types):
 *   gcc -O2 -Wall -Wextra -I../include -I.. -I../../app_moldata/include -I<esp-gsp>/include
 *       render_test.c ../mol_ui.c ../mol_render.c ../mg_gfx.c ../mg_fonts_data.c
 *       ../../app_moldata/mol_data.c -lm -o render_test
 *   ./render_test <out_dir> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mol_app.h"

static uint16_t frame[MOL_SCREEN * MOL_SCREEN];
static mol_app_t app;
static int failures;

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
        const unsigned char rgb[3] = {(unsigned char)((c >> 8) & 0xF8), (unsigned char)((c >> 3) & 0xFC),
                                      (unsigned char)((c << 3) & 0xF8)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void draw(void)
{
    mg_gfx_t g;
    mg_gfx_init(&g, frame, MOL_SCREEN, 0, 0, MOL_SCREEN, MOL_SCREEN);
    mol_ui_draw(&app, &g);
}

/* ---- glyph lint ---- */

static uint32_t utf8(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = *p++;
    if (c >= 0xE0) {
        c = ((c & 15) << 12) | ((uint32_t)(p[0] & 63) << 6) | (p[1] & 63);
        p += 2;
    } else if (c >= 0xC0) {
        c = ((c & 31) << 6) | (p[0] & 63);
        p += 1;
    }
    *s = (const char *)p;
    return c;
}

static void lint(const char *what, const char *s, int weight, int size)
{
    if (!s) return;
    const mg_font_t *f = mg_font(weight, size);
    for (const char *p = s; *p;) {
        const uint32_t cp = utf8(&p);
        int lo = 0, hi = f->count - 1, found = 0;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            if (f->glyphs[mid].codepoint == cp) {
                found = 1;
                break;
            }
            if (f->glyphs[mid].codepoint < cp) lo = mid + 1;
            else hi = mid - 1;
        }
        if (!found) {
            printf("MISSING glyph U+%04X in %s (%d/%d): %s\n", (unsigned)cp, what, weight, size, s);
            ++failures;
            return;
        }
    }
}

static void lint_catalog(void)
{
    for (unsigned i = 0; i < mol_catalog_count; ++i) {
        const mol_t *m = &mol_catalog[i];
        lint("tile name", m->short_name, 700, 15);
        lint("title", m->name, 700, 24);
        lint("page title", m->name, 700, 20);
        lint("does", m->does, 500, 18);
        lint("found", m->found, 400, 16);
        for (int k = 0; k < MOL_FACT_COUNT; ++k) lint("fact", m->facts[k], 400, 16);
        lint("iupac", m->iupac, 400, 14);
        lint("year", m->hist_year, 700, 44);
        lint("history", m->hist, 500, 18);
        lint("shape", m->st.shape, 400, 16);
        lint("fat", m->st.fat_water, 400, 16);
        lint("hbonds", m->st.hbonds, 400, 14);
        lint("card", m->st.rings_note, 400, 12);
        for (int k = 0; k < m->st.group_count; ++k) lint("group", m->st.groups[k].label, 400, 16);
        if (m->atom_count > MOL_MAX_ATOMS || m->bond_count > MOL_MAX_BONDS || m->atom2_count > MOL_MAX_ATOMS) {
            printf("TOO BIG %s\n", m->key);
            ++failures;
        }
    }
    for (int gr = 0; gr < MOL_GROUPINGS; ++gr) {
        for (int k = 0; k < mol_group_count(gr); ++k) lint("chip", mol_group_name(gr, k), 500, 13);
    }
}

static int find(const char *key)
{
    for (unsigned i = 0; i < mol_catalog_count; ++i) {
        if (!strcmp(mol_catalog[i].key, key)) return (int)i;
    }
    return 0;
}

static void open_view(int index, int view)
{
    app.screen = SCR_VIEW;
    app.mol = index;
    app.settings.view = (uint8_t)view;
    app.page = 0;
    app.sel = -1;
    app.menu = false;
    mol_ui_bake_view_layer(&app);
    mol_initial_orientation(&mol_catalog[index], app.R);
    if (view != MOL_VIEW_2D) {
        mol_scene_build(&app.scene, &mol_catalog[index], app.R, VIEW_CX, VIEW_CY, VIEW_FIT, view);
    }
}

static void bake_tabs(void)
{
    for (int t = 0; t < TAB_COUNT; ++t) {
        free(app.tab_px[t]);
        app.tab_h[t] = mol_ui_layout_tab(&app, t, NULL, 0);
        app.tab_px[t] = malloc((size_t)PW * app.tab_h[t] * 2);
        mol_ui_layout_tab(&app, t, app.tab_px[t], app.tab_h[t]);
    }
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    char name[96];
    lint_catalog();

    app.view_layer = malloc((size_t)MOL_SCREEN * MOL_SCREEN * 2);
    app.tile_pool = malloc((size_t)mol_catalog_count * TILE_W * TILE_H * 2);
    app.sel = -1;

    /* tiles */
    double t0 = now_ms(), worst = 0;
    for (unsigned i = 0; i < mol_catalog_count; ++i) {
        const double a = now_ms();
        mol_ui_bake_tile(&app, (int)i);
        worst = fmax(worst, now_ms() - a);
    }
    printf("tiles: %u in %.1f ms (worst %.2f ms)\n", mol_catalog_count, now_ms() - t0, worst);

    /* catalogue in every grouping */
    for (int gr = 0; gr < MOL_GROUPINGS; ++gr) {
        app.screen = SCR_BROWSE;
        app.settings.grouping = (uint8_t)gr;
        app.group = gr == 0 ? -1 : 0;
        app.list_count = 0;
        for (unsigned i = 0; i < mol_catalog_count; ++i) {
            if (mol_in_group(&mol_catalog[i], gr, app.group)) app.list[app.list_count++] = (uint8_t)i;
        }
        mol_ui_layout_chips(&app);
        app.max_scroll = 1000;
        t0 = now_ms();
        draw();
        printf("browse grouping %d: %.2f ms\n", gr, now_ms() - t0);
        snprintf(name, sizeof(name), "browse_%d", gr);
        save(dir, name);
    }
    snprintf(app.toast, sizeof(app.toast), "Grouped by Elements");
    app.toast_t = 1;
    draw();
    save(dir, "browse_toast");
    app.toast_t = 0;

    /* every molecule: each 3D view timed, pages measured */
    double view_worst[MOL_VIEW_COUNT] = {0};
    const char *worst_key[MOL_VIEW_COUNT] = {0};
    int tallest = 0;
    for (unsigned i = 0; i < mol_catalog_count; ++i) {
        for (int v = 0; v < MOL_VIEW_COUNT; ++v) {
            open_view((int)i, v);
            t0 = now_ms();
            draw();
            const double ms = now_ms() - t0;
            if (ms > view_worst[v]) {
                view_worst[v] = ms;
                worst_key[v] = mol_catalog[i].key;
            }
        }
        app.mol = (int)i;
        for (int t = 0; t < TAB_COUNT; ++t) {
            const int h = mol_ui_layout_tab(&app, t, NULL, 0);
            if (h > tallest) tallest = h;
            if (h > TAB_MAX_H) {
                printf("TAB TOO TALL %s %d: %d\n", mol_catalog[i].key, t, h);
                ++failures;
            }
        }
    }
    for (int v = 0; v < MOL_VIEW_COUNT; ++v) {
        printf("view %d worst full frame: %.2f ms (%s)\n", v, view_worst[v], worst_key[v]);
    }
    printf("tallest tab: %d px\n", tallest);

    static const char *const shots[] = {"adrenaline", "caffeine", "lsd", "water", "ethanol", "atp", "cholesterol",
                                        "co2", "penicillin", "thc"
                                       };
    for (size_t k = 0; k < sizeof(shots) / sizeof(shots[0]); ++k) {
        const int i = find(shots[k]);
        for (int v = 0; v < MOL_VIEW_COUNT; ++v) {
            if (v != 0 && k > 3) continue;
            open_view(i, v);
            draw();
            snprintf(name, sizeof(name), "view_%s_%d", shots[k], v);
            save(dir, name);
        }
        app.mol = i;
        bake_tabs();
        app.page = 1;
        for (int t = 0; t < TAB_COUNT; ++t) {
            app.tab = t;
            app.pscroll[t] = 0;
            draw();
            snprintf(name, sizeof(name), "page_%s_%d", shots[k], t);
            save(dir, name);
        }
        app.tab = 1;
        app.pscroll[1] = fmaxf(0, app.tab_h[1] - (MOL_SCREEN - PTOP));
        draw();
        snprintf(name, sizeof(name), "page_%s_1_end", shots[k]);
        save(dir, name);
        app.pscroll[1] = 0;
    }
    /* selection bubble, menu, half-open page */
    const int ad = find("adrenaline");
    open_view(ad, 0);
    app.sel = 0;
    draw();
    save(dir, "view_select");
    app.sel = -1;
    app.menu = true;
    app.tilt_avail = true;
    app.settings.tilt = true;
    draw();
    save(dir, "view_menu");
    app.menu = false;
    app.mol = ad;
    bake_tabs();
    app.tab = 0;
    app.page = 0.5f;
    draw();
    save(dir, "view_page_half");

    printf("%s (%d problems)\n", failures ? "FAIL" : "OK", failures);
    return failures ? 1 : 0;
}
