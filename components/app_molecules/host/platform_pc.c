// SPDX-License-Identifier: Apache-2.0
/* PC simulator adapter. Environment variables seed states for tests and store
 * images:
 *   MOL_SIM_GROUPING=0..3  catalogue grouping (Category, Origin, Size, Elements)
 *   MOL_SIM_GROUP=<n>      selected chip (-1 = All)
 *   MOL_SIM_VIEW=0..4      view style (Ball & stick ... 2D formula)
 *   MOL_SIM_OPEN=<key>     start on this molecule (e.g. caffeine)
 *   MOL_SIM_TAB=0..2       open this Facts tab with MOL_SIM_OPEN
 *   MOL_SIM_TILT=x,y       simulated board tilt (1.0 = 30 degrees); no IMU when unset
 *   MOL_SIM_BENCH=1        print frames/s and render times to stderr */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

#include "app_molecules.h"
#include "gsp_sim_bridge.h"

static struct {
    app_molecules_handle_t controller;
    float tilt_x, tilt_y;
} backend;

static uint32_t now_ms(void *ctx)
{
    (void)ctx;
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (uint32_t)(c.QuadPart * 1000 / f.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
#endif
}

static bool read_tilt(float *x, float *y, void *ctx)
{
    (void)ctx;
    *x = backend.tilt_x;
    *y = backend.tilt_y;
    return true;
}

static void save(const app_molecules_settings_t *st, void *ctx)
{
    (void)ctx;
    fprintf(stderr, "molecules_backend: save grouping=%u view=%u tilt=%d\n", st->grouping, st->view, st->tilt);
}

static void log_line(const char *line, void *ctx)
{
    (void)ctx;
    fprintf(stderr, "molecules_backend: %s\n", line);
}

static int env_int(const char *name, int fallback)
{
    const char *v = getenv(name);
    return v && *v ? atoi(v) : fallback;
}

esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    const char *open = getenv("MOL_SIM_OPEN");
    const char *tilt = getenv("MOL_SIM_TILT");
    app_molecules_config_t config = {
        .settings = {.grouping = (uint8_t)env_int("MOL_SIM_GROUPING", 0), .view = (uint8_t)env_int("MOL_SIM_VIEW", 0),
                     .tilt = true},
        .hooks = {.now_ms = now_ms, .save_settings = save, .log = log_line},
        .benchmark = env_int("MOL_SIM_BENCH", 0) != 0,
        .open_key = open && *open ? open : NULL,
        .open_tab = (int8_t)env_int("MOL_SIM_TAB", -1),
        .open_group = (int8_t)env_int("MOL_SIM_GROUP", -1),
    };
    if (tilt && *tilt && sscanf(tilt, "%f,%f", &backend.tilt_x, &backend.tilt_y) == 2) {
        config.hooks.read_tilt = read_tilt;
    }
    return app_molecules_create(ui, &config, &backend.controller);
}

void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    (void)ui;
    if (backend.controller && app_molecules_destroy(&backend.controller) != ESP_GSP_OK) {
        fprintf(stderr, "molecules_backend: cleanup failed\n");
    }
}
