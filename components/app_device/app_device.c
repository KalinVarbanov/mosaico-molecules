// SPDX-License-Identifier: Apache-2.0
#include "app_device.h"

#include <math.h>
#include <string.h>

#include "bsp/esp_mosaico.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "iot_button.h"
#include "nvs.h"

static const char *TAG = "app_device";

#define MOTOR_TASK_STACK 2560
#define MOTOR_TASK_PRIO 3       /* below the GSP render task: touches never wait */
#define MOTOR_QUEUE_LEN 2
#define TICK_STRENGTH 45        /* percent */
#define TICK_MS 12
#define IMU_TASK_STACK 3072
#define IMU_TASK_PRIO 3
#define IMU_PERIOD_MS 20        /* 50 Hz is plenty for a hand-held tilt */
#define IMU_LPF 0.25f           /* per-sample low-pass weight: ~70 ms time constant */
#define TILT_UNIT_RAD 0.5236f   /* 30 degrees = 1.0 */
#define NVS_NAMESPACE "molecules"
#define NVS_KEY "settings"
#define SETTINGS_VERSION 1

typedef struct {
    uint8_t version;
    uint8_t grouping;
    uint8_t view;
    uint8_t tilt;
} stored_settings_t;

/* Single instance, started once from app_main. The button callback (button
 * task), the IMU task and the UI task share only the press counter and the
 * filtered tilt, both guarded by a spinlock. */
static struct {
    QueueHandle_t motor_queue;
    portMUX_TYPE lock;
    uint32_t presses;
    float tilt_x, tilt_y;
    bool tilt_valid;
    bool started;
} device = {.lock = portMUX_INITIALIZER_UNLOCKED};

static void motor_task(void *arg)
{
    (void)arg;
    uint8_t token;
    for (;;) {
        if (xQueueReceive(device.motor_queue, &token, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (bsp_motor_set_strength(TICK_STRENGTH) != ESP_OK) {
            (void)bsp_motor_set(true);
        }
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
        (void)bsp_motor_set(false);
    }
}

/* Panel frame: x right, y up, z toward the viewer (BMI270 axes as mounted,
 * verified by the Attitude app). At rest the accelerometer reads the "up"
 * vector. Tilt x = right edge down, y = top edge down; both work in any
 * holding pose because the controller takes a reference pose on entry. */
static void imu_task(void *arg)
{
    (void)arg;
    float fx = 0, fy = 0, fz = 1;
    bool primed = false;
    uint32_t failures = 0;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(IMU_PERIOD_MS));
        float ax, ay, az;
        if (bsp_imu_get_accel(&ax, &ay, &az) != ESP_OK) {
            if (++failures == 50) ESP_LOGW(TAG, "IMU reads failing");
            continue;
        }
        failures = 0;
        if (!primed) {
            fx = ax;
            fy = ay;
            fz = az;
            primed = true;
        } else {
            fx += (ax - fx) * IMU_LPF;
            fy += (ay - fy) * IMU_LPF;
            fz += (az - fz) * IMU_LPF;
        }
        const float tx = atan2f(-fx, sqrtf(fy * fy + fz * fz)) / TILT_UNIT_RAD;
        const float ty = -atan2f(fy, fz) / TILT_UNIT_RAD;
        taskENTER_CRITICAL(&device.lock);
        device.tilt_x = tx;
        device.tilt_y = ty;
        device.tilt_valid = true;
        taskEXIT_CRITICAL(&device.lock);
    }
}

static void on_ai_click(void *button, void *ctx)
{
    (void)button;
    (void)ctx;
    taskENTER_CRITICAL(&device.lock);
    ++device.presses;
    taskEXIT_CRITICAL(&device.lock);
}

static uint32_t hook_now_ms(void *ctx)
{
    (void)ctx;
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static bool hook_poll_back(void *ctx)
{
    (void)ctx;
    taskENTER_CRITICAL(&device.lock);
    const bool pressed = device.presses > 0;
    device.presses = 0;
    taskEXIT_CRITICAL(&device.lock);
    return pressed;
}

static bool hook_read_tilt(float *x, float *y, void *ctx)
{
    (void)ctx;
    taskENTER_CRITICAL(&device.lock);
    const bool valid = device.tilt_valid;
    *x = device.tilt_x;
    *y = device.tilt_y;
    taskEXIT_CRITICAL(&device.lock);
    return valid;
}

static void hook_tick(void *ctx)
{
    (void)ctx;
    const uint8_t token = 1;
    (void)xQueueSend(device.motor_queue, &token, 0);    /* drop when busy */
}

static void hook_save(const app_molecules_settings_t *settings, void *ctx)
{
    (void)ctx;
    const stored_settings_t st = {SETTINGS_VERSION, settings->grouping, settings->view, settings->tilt ? 1 : 0};
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, NVS_KEY, &st, sizeof(st));
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "settings not saved (%s)", esp_err_to_name(err));
    }
}

static void hook_log(const char *line, void *ctx)
{
    (void)ctx;
    ESP_LOGI(TAG, "%s", line);
}

static void load_settings(app_molecules_settings_t *out)
{
    out->grouping = 0;
    out->view = 0;
    out->tilt = true;
    stored_settings_t st;
    size_t size = sizeof(st);
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) {
        return;
    }
    if (nvs_get_blob(nvs, NVS_KEY, &st, &size) == ESP_OK && size == sizeof(st) && st.version == SETTINGS_VERSION) {
        out->grouping = st.grouping;
        out->view = st.view;
        out->tilt = st.tilt != 0;
    }
    nvs_close(nvs);
}

static void start_imu(app_molecules_hooks_t *hooks)
{
    if (bsp_imu_init() != ESP_OK) {
        ESP_LOGW(TAG, "IMU unavailable: tilt disabled");
        return;
    }
    bsp_imu_config_t config = BSP_IMU_CONFIG_DEFAULT();
    config.accel_odr = BMI2_ACC_ODR_100HZ;
    config.accel_range = BMI2_ACC_RANGE_4G;
    if (bsp_imu_start(&config) != ESP_OK ||
            xTaskCreate(imu_task, "imu", IMU_TASK_STACK, NULL, IMU_TASK_PRIO, NULL) != pdPASS) {
        ESP_LOGW(TAG, "IMU start failed: tilt disabled");
        return;
    }
    hooks->read_tilt = hook_read_tilt;
}

esp_err_t app_device_start(app_molecules_settings_t *settings, app_molecules_hooks_t *hooks)
{
    ESP_RETURN_ON_FALSE(settings && hooks, ESP_ERR_INVALID_ARG, TAG, "null argument");
    ESP_RETURN_ON_FALSE(!device.started, ESP_ERR_INVALID_STATE, TAG, "started twice");
    device.started = true;
    memset(hooks, 0, sizeof(*hooks));
    hooks->now_ms = hook_now_ms;
    hooks->save_settings = hook_save;
    hooks->log = hook_log;
    load_settings(settings);

    if (bsp_motor_init() == ESP_OK) {
        device.motor_queue = xQueueCreate(MOTOR_QUEUE_LEN, sizeof(uint8_t));
        if (device.motor_queue &&
                xTaskCreate(motor_task, "motor", MOTOR_TASK_STACK, NULL, MOTOR_TASK_PRIO, NULL) != pdPASS) {
            vQueueDelete(device.motor_queue);
            device.motor_queue = NULL;
        }
    }
    if (device.motor_queue) {
        hooks->tick = hook_tick;
    } else {
        ESP_LOGW(TAG, "vibration motor unavailable");
    }

    button_handle_t buttons[BSP_BUTTON_NUM] = {0};
    int count = 0;
    if (bsp_iot_button_create(buttons, &count, BSP_BUTTON_NUM) == ESP_OK && count > BSP_BUTTON_AI &&
            iot_button_register_cb(buttons[BSP_BUTTON_AI], BUTTON_SINGLE_CLICK, NULL, on_ai_click, NULL) == ESP_OK) {
        hooks->poll_back = hook_poll_back;
    } else {
        ESP_LOGW(TAG, "AI button unavailable");
    }
    start_imu(hooks);
    return ESP_OK;
}
