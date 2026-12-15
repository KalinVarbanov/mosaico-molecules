// SPDX-License-Identifier: Apache-2.0
#pragma once

/* Device side of Molecules: AI (back) button, haptic ticks, BMI270 tilt,
 * clock, settings in NVS. Fills app_molecules hooks. */

#include "app_molecules.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Start the motor task, AI button and IMU task, load stored settings
 *  (defaults when absent) and fill hooks. Missing parts only log a warning. */
esp_err_t app_device_start(app_molecules_settings_t *settings, app_molecules_hooks_t *hooks);

#ifdef __cplusplus
}
#endif
