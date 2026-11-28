#include "bobby_events.h"

#include "bobby_config.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

static const char *const kNames[BOBBY_EV_COUNT] = {
    "blow", "shake", "tilt", "face_down", "face_up", "held",
    "touch", "pir", "light", "button", "photo_taken"
};

static QueueHandle_t s_queue;
static uint32_t s_dropped;

int64_t bobby_now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

esp_err_t bobby_events_init(void)
{
    if (s_queue != NULL) {
        return ESP_OK;
    }
    s_queue = xQueueCreate(BOBBY_EVENT_QUEUE_LEN, sizeof(bobby_event_t));
    return s_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t bobby_events_push(const bobby_event_t *event)
{
    if (s_queue == NULL || event == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xQueueSend(s_queue, event, 0) != pdTRUE) {
        bobby_event_t dropped;
        if (xQueueReceive(s_queue, &dropped, 0) == pdTRUE) {
            s_dropped++;
        }
        if (xQueueSend(s_queue, event, 0) != pdTRUE) {
            return ESP_FAIL;
        }
    }
    return ESP_OK;
}

esp_err_t bobby_events_pop(bobby_event_t *event)
{
    if (s_queue == NULL || event == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return xQueueReceive(s_queue, event, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

size_t bobby_events_count(void)
{
    return s_queue == NULL ? 0 : uxQueueMessagesWaiting(s_queue);
}

uint32_t bobby_events_dropped_count(void)
{
    return s_dropped;
}

const char *bobby_event_type_name(bobby_event_type_t type)
{
    if (type < 0 || type >= BOBBY_EV_COUNT) {
        return "unknown";
    }
    return kNames[type];
}
