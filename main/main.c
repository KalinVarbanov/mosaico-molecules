// SPDX-License-Identifier: Apache-2.0
#include "app_device.h"
#include "app_display.h"
#include "app_molecules.h"
#include "esp_iris.h"
#include "esp_log.h"
#include "iris_ota_support.h"
#include "iris_screen_mirror.h"
#include "nvs_flash.h"
#include "ui_bundle.h"

static const char *TAG = "molecules";

/* Opt-in diagnostics: log frames/s and render times every 2 s. */
#define MOL_BENCHMARK 0

/* The composition root retains owned handles, never controller internals. */
static struct {
    esp_gsp_handle_t ui;
    app_molecules_handle_t controller;
    app_molecules_config_t config;
} application;

void app_main(void)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_iris_boot_probe());
    ESP_ERROR_CHECK(nvs_flash_init());
    /* Recovery must remain reachable even when the UI bundle cannot be loaded. */
    iris_ota_support_start();

    application.config.open_tab = -1;
    application.config.open_group = -1;
    application.config.benchmark = MOL_BENCHMARK;
    if (app_device_start(&application.config.settings, &application.config.hooks) != ESP_OK) {
        ESP_LOGE(TAG, "device adapters unavailable; Recovery RPC remains active");
        return;
    }

    esp_gsp_config_t config;
    const esp_err_t err = ui_bundle_open(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "GSP UI unavailable (0x%x); Recovery RPC remains active", err);
        return;
    }
    esp_gsp_esp_lcd_config_t display;
    const esp_err_t display_err = app_display_init(&display);
    if (display_err != ESP_OK) {
        ESP_LOGE(TAG, "Display unavailable (0x%x); Recovery RPC remains active", display_err);
        return;
    }
    ESP_ERROR_CHECK(iris_screen_mirror_init());
    ESP_ERROR_CHECK(esp_gsp_esp_lcd_start(&config, &display, &application.ui));
    ESP_ERROR_CHECK(iris_screen_mirror_attach(application.ui));
    const esp_gsp_err_t ui_err = app_molecules_create(application.ui, &application.config, &application.controller);
    if (ui_err != ESP_GSP_OK) {
        ESP_LOGE(TAG, "Molecules UI failed (%d); Recovery RPC remains active", (int)ui_err);
        return;
    }
    /* GSP retains the callback context; controller and UI live until reboot. */
    ESP_LOGI(TAG, "Molecules ready (grouping %u, view %u)", application.config.settings.grouping,
             application.config.settings.view);
}
