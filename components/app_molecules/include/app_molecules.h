// SPDX-License-Identifier: Apache-2.0
#pragma once

/* Molecules UI controller: portable (no IDF/FreeRTOS/BSP). It owns one
 * full-screen GSP canvas and draws everything itself. Contracts: ../README.md. */

#include <stdbool.h>
#include <stdint.h>

#include "esp_gsp.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct app_molecules *app_molecules_handle_t;

/** Persistent user state (stored by the platform). */
typedef struct {
    uint8_t grouping;       /**< 0 Category, 1 Origin, 2 Size, 3 Elements */
    uint8_t view;           /**< 0 Ball & stick, 1 Space filling, 2 Sticks, 3 Skeleton, 4 2D formula */
    bool tilt;              /**< Tilt the board to rotate the molecule. */
} app_molecules_settings_t;

/** Platform hooks; all run on the GSP render task and must return quickly. */
typedef struct {
    /** Milliseconds since an arbitrary epoch (animation clock). Required. */
    uint32_t (*now_ms)(void *ctx);
    /** Return true once per press of the hardware back (AI) button. Optional. */
    bool (*poll_back)(void *ctx);
    /** Board tilt, filtered: x = right edge down, y = top edge down; 1.0 = 30 degrees.
     *  Return false when no IMU is available. Optional. */
    bool (*read_tilt)(float *x, float *y, void *ctx);
    /** Store settings; called ~2 s after the last change. Optional. */
    void (*save_settings)(const app_molecules_settings_t *settings, void *ctx);
    /** Short haptic tick (molecule or tab change). Optional. */
    void (*tick)(void *ctx);
    /** Diagnostics line (benchmark only). Optional. */
    void (*log)(const char *line, void *ctx);
    void *ctx;
} app_molecules_hooks_t;

typedef struct {
    app_molecules_settings_t settings;
    app_molecules_hooks_t hooks;
    bool benchmark;         /**< Log frames/s and render times every 2 s through hooks.log. */
    const char *open_key;   /**< Start on this molecule (store shots, tests); NULL = catalogue. */
    int8_t open_tab;        /**< With open_key: -1 molecule view, 0..2 Facts tab (About, Structure, History). */
    int8_t open_group;      /**< Catalogue chip selected at start (-1 = All). */
} app_molecules_config_t;

/** Create the controller on ui (scene with the "screen" canvas bind). */
esp_gsp_err_t app_molecules_create(esp_gsp_handle_t ui, const app_molecules_config_t *config,
                                   app_molecules_handle_t *out);

/** Detach callbacks and free; quiesce GSP first. */
esp_gsp_err_t app_molecules_destroy(app_molecules_handle_t *handle);

#ifdef __cplusplus
}
#endif
