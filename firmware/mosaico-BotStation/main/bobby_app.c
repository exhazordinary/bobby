#include "bobby_app.h"

#include <stdatomic.h>

#include "bobby_backend.h"
#include "bobby_camera.h"
#include "bobby_events.h"
#include "bobby_output.h"
#include "bobby_sensing.h"
#include "bobby_ui.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define GUARD_MAGIC 0xB0BB1E01u

static const char *TAG = "BOBBY_APP";

static RTC_NOINIT_ATTR uint32_t s_magic;
static RTC_NOINIT_ATTR uint32_t s_pending;
static RTC_NOINIT_ATTR uint32_t s_skip;

static void load_guard(void)
{
    esp_reset_reason_t reason = esp_reset_reason();
    bool crashed = reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
                   reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
    if (s_magic != GUARD_MAGIC) {
        s_magic = GUARD_MAGIC;
        s_skip = 0;
    } else if (crashed && s_pending != 0) {
        s_skip |= s_pending;
        ESP_LOGE(TAG, "previous boot hung in stages 0x%02lx; skipping them now",
                 (unsigned long)s_pending);
    }
    s_pending = 0;
    ESP_LOGI(TAG, "reset reason %d, skipped stages 0x%02lx", (int)reason, (unsigned long)s_skip);
}

void bobby_stage_begin(bobby_stage_t stage)
{
    s_pending |= (uint32_t)stage;
}

void bobby_stage_end(bobby_stage_t stage)
{
    s_pending &= ~(uint32_t)stage;
}

bool bobby_stage_skipped(bobby_stage_t stage)
{
    return (s_skip & (uint32_t)stage) != 0;
}

#define SETTLE_MS 1500
#define INTERACT_SETTLE_MS 4000

static void run_stage(bobby_stage_t stage, esp_err_t (*init)(void), const char *name,
                      uint32_t settle_ms)
{
    if (bobby_stage_skipped(stage)) {
        ESP_LOGW(TAG, "%s skipped after an earlier hang", name);
        return;
    }
    ESP_LOGI(TAG, "starting %s", name);
    bobby_stage_begin(stage);
    esp_err_t err = init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "%s init failed: %s", name, esp_err_to_name(err));
    }
    vTaskDelay(pdMS_TO_TICKS(settle_ms));
    bobby_stage_end(stage);
    ESP_LOGI(TAG, "%s settled", name);
}

static void boot_task(void *arg)
{
    (void)arg;
    run_stage(BOBBY_STAGE_UI, bobby_ui_init, "UI", SETTLE_MS);
    run_stage(BOBBY_STAGE_OUTPUT, bobby_output_init, "output", SETTLE_MS);
    run_stage(BOBBY_STAGE_IMU, bobby_sensing_start_imu, "IMU", SETTLE_MS);
    run_stage(BOBBY_STAGE_INTERACT, bobby_sensing_start_interact, "interaction module",
              INTERACT_SETTLE_MS);
    bobby_backend_start_sync();
    ESP_LOGI(TAG, "Bobby glue started");
    vTaskDelete(NULL);
}

esp_err_t bobby_app_start(void)
{
    load_guard();
    esp_err_t err = bobby_events_init();
    if (err == ESP_OK) {
        err = bobby_backend_init();
    }
    if (err == ESP_OK) {
        err = bobby_sensing_start();
    }
    if (err == ESP_OK) {
        err = bobby_camera_init();
    }
    if (err != ESP_OK) {
        return err;
    }
    if (xTaskCreate(boot_task, "bobby_boot", 4096, NULL, 3, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
