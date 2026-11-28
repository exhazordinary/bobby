#include "bobby_app.h"

#include "bobby_backend.h"
#include "bobby_events.h"
#include "bobby_output.h"
#include "bobby_sensing.h"
#include "bobby_ui.h"
#include "esp_log.h"

static const char *TAG = "BOBBY_APP";

esp_err_t bobby_app_start(void)
{
    esp_err_t err = bobby_events_init();
    if (err != ESP_OK) {
        return err;
    }
    err = bobby_ui_init();
    if (err != ESP_OK) {
        return err;
    }
    err = bobby_output_init();
    if (err != ESP_OK) {
        return err;
    }
    err = bobby_backend_init();
    if (err != ESP_OK) {
        return err;
    }
    err = bobby_sensing_start();
    if (err != ESP_OK) {
        return err;
    }
    bobby_backend_start_sync();
    ESP_LOGI(TAG, "Bobby glue started");
    return ESP_OK;
}
