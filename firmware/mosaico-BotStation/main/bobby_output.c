#include "bobby_output.h"

#include <stdio.h>
#include <string.h>

#include "bobby_camera.h"
#include "bobby_ui.h"
#include "bsp/motor.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "BOBBY_OUT";

typedef enum {
    HAPTIC_BOUNCE = 0,
    HAPTIC_PURR,
    HAPTIC_HEARTBEAT
} haptic_pattern_t;

typedef struct {
    uint16_t on_ms;
    uint16_t off_ms;
    uint8_t strength;
} haptic_step_t;

static const haptic_step_t kBounce[] = {{90, 140, 70}, {70, 600, 40}};
static const haptic_step_t kPurr[] = {{40, 40, 25}, {40, 40, 25}, {40, 300, 25}};
static const haptic_step_t kHeartbeat[] = {{70, 130, 60}, {70, 800, 45}};

typedef enum {
    LED_MOOD = 0,
    LED_MESSAGE,
    LED_CHECKIN
} led_pattern_t;

static QueueHandle_t s_haptic_queue;
static QueueHandle_t s_led_queue;
static mosaico_interact_handle_t s_interact;
static mosaico_interact_rgb_t s_mood = {255, 160, 0};
static volatile led_pattern_t s_led_pattern = LED_MOOD;

static const char *get_string(const cJSON *obj, const char *key)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsString(item) ? item->valuestring : NULL;
}

static void haptic_task(void *arg)
{
    (void)arg;
    for (;;) {
        int requested;
        if (xQueueReceive(s_haptic_queue, &requested, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        const haptic_step_t *steps = kBounce;
        size_t count = sizeof(kBounce) / sizeof(kBounce[0]);
        if (requested == HAPTIC_PURR) {
            steps = kPurr;
            count = sizeof(kPurr) / sizeof(kPurr[0]);
        } else if (requested == HAPTIC_HEARTBEAT) {
            steps = kHeartbeat;
            count = sizeof(kHeartbeat) / sizeof(kHeartbeat[0]);
        }
        for (size_t i = 0; i < count; i++) {
            bsp_motor_set_strength(steps[i].strength);
            bsp_motor_set(true);
            vTaskDelay(pdMS_TO_TICKS(steps[i].on_ms));
            bsp_motor_set(false);
            vTaskDelay(pdMS_TO_TICKS(steps[i].off_ms));
        }
    }
}

static void led_task(void *arg)
{
    (void)arg;
    uint32_t tick = 0;
    const mosaico_interact_rgb_t off = {0, 0, 0};
    const mosaico_interact_rgb_t blue = {40, 120, 255};
    const mosaico_interact_rgb_t amber = {255, 160, 0};
    for (;;) {
        int requested;
        if (xQueueReceive(s_led_queue, &requested, 0) == pdTRUE) {
            s_led_pattern = (led_pattern_t)requested;
        }
        if (s_interact != NULL) {
            mosaico_interact_rgb_t color = s_mood;
            if (s_led_pattern == LED_MESSAGE) {
                color = (tick % 2U) ? off : blue;
            } else if (s_led_pattern == LED_CHECKIN) {
                color = (tick % 2U) ? off : amber;
            }
            mosaico_interact_led_fill(s_interact, color);
        }
        tick++;
        vTaskDelay(pdMS_TO_TICKS(150));
    }
}

esp_err_t bobby_output_init(void)
{
    if (s_haptic_queue != NULL) {
        return ESP_OK;
    }
    esp_err_t motor_err = bsp_motor_init();
    if (motor_err != ESP_OK) {
        ESP_LOGW(TAG, "Motor init: %s", esp_err_to_name(motor_err));
    }
    s_haptic_queue = xQueueCreate(4, sizeof(int));
    s_led_queue = xQueueCreate(4, sizeof(int));
    if (s_haptic_queue == NULL || s_led_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }
    xTaskCreate(haptic_task, "bobby_haptic", 3072, NULL, 4, NULL);
    xTaskCreate(led_task, "bobby_led", 3072, NULL, 4, NULL);
    return ESP_OK;
}

void bobby_output_set_interact(mosaico_interact_handle_t handle)
{
    s_interact = handle;
}

static bool get_bool(const cJSON *obj, const char *key)
{
    return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(obj, key));
}

void bobby_output_set_status(const cJSON *status)
{
    if (!cJSON_IsObject(status)) {
        return;
    }
    const char *alert = get_string(status, "alert");
    const cJSON *pending = cJSON_GetObjectItemCaseSensitive(status, "pending");
    int pattern = LED_MOOD;
    if (get_bool(pending, "message")) {
        pattern = LED_MESSAGE;
    } else if (get_bool(pending, "checkin") || (alert != NULL && strcmp(alert, "ok") != 0)) {
        pattern = LED_CHECKIN;
    }
    if (s_led_queue != NULL && pattern != (int)s_led_pattern) {
        xQueueSend(s_led_queue, &pattern, 0);
    }
    bobby_ui_set_status(alert, get_string(status, "pet_time"));
}

void bobby_output_handle_command(const cJSON *cmd)
{
    if (!cJSON_IsObject(cmd)) {
        return;
    }
    const char *type = get_string(cmd, "type");
    if (type == NULL) {
        return;
    }
    ESP_LOGI(TAG, "command=%s", type);

    if (strcmp(type, "emote") == 0) {
        bobby_ui_set_face(bobby_ui_face_from_name(get_string(cmd, "name")));
    } else if (strcmp(type, "leds") == 0) {
        const char *pattern = get_string(cmd, "pattern");
        const cJSON *color = cJSON_GetObjectItemCaseSensitive(cmd, "color");
        if (cJSON_IsArray(color) && cJSON_GetArraySize(color) >= 3) {
            s_mood.r = (uint8_t)cJSON_GetArrayItem(color, 0)->valueint;
            s_mood.g = (uint8_t)cJSON_GetArrayItem(color, 1)->valueint;
            s_mood.b = (uint8_t)cJSON_GetArrayItem(color, 2)->valueint;
        }
        int requested = (pattern != NULL && strcmp(pattern, "pulse") == 0) ? LED_CHECKIN : LED_MOOD;
        xQueueSend(s_led_queue, &requested, 0);
    } else if (strcmp(type, "haptic") == 0) {
        const char *pattern = get_string(cmd, "pattern");
        int requested = HAPTIC_BOUNCE;
        if (pattern != NULL && strcmp(pattern, "PURR") == 0) {
            requested = HAPTIC_PURR;
        } else if (pattern != NULL && strcmp(pattern, "HEARTBEAT") == 0) {
            requested = HAPTIC_HEARTBEAT;
        }
        xQueueSend(s_haptic_queue, &requested, 0);
    } else if (strcmp(type, "deliver") == 0) {
        const char *from = get_string(cmd, "from");
        bobby_ui_set_face(BOBBY_FACE_ENVELOPE);
        bobby_ui_show(from != NULL ? from : "MESSAGE");
    } else if (strcmp(type, "incoming_call") == 0) {
        const char *from = get_string(cmd, "from");
        bobby_ui_show(from != NULL ? from : "INCOMING CALL");
    } else if (strcmp(type, "call_ended") == 0) {
        bobby_ui_show("");
        bobby_ui_set_face(BOBBY_FACE_IDLE);
    } else if (strcmp(type, "birthday") == 0) {
        bobby_ui_set_face(BOBBY_FACE_HAPPY);
        bobby_ui_show("HAPPY BIRTHDAY - BLOW!");
    } else if (strcmp(type, "take_photo") == 0) {
        bobby_ui_set_face(BOBBY_FACE_HAPPY);
        bobby_ui_show("SAY CHEESE!");
        bobby_camera_request();
    } else {
        ESP_LOGW(TAG, "unknown command=%s", type);
    }
}
