#include "bobby_sensing.h"

#include <math.h>

#include "bobby_app.h"
#include "bobby_config.h"
#include "bobby_events.h"
#include "bobby_output.h"
#include "bsp/esp_mosaico.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mosaico_module_interact.h"

static const char *TAG = "BOBBY_SENSE";

static mosaico_interact_handle_t s_interact;
static float s_prev_mag = 1.0f;
static bobby_event_type_t s_last_gesture = BOBBY_EV_COUNT;
static TickType_t s_gesture_until = 0;
static bool s_flipped = false;
static bool s_prev_pir = false;
static bool s_prev_left = false;
static bool s_prev_right = false;
static TickType_t s_right_since = 0;
static bool s_right_held = false;
static uint8_t s_light_state = 0;
static TickType_t s_pir_next = 0;
static int32_t s_blow_frames = 0;
static int32_t s_blow_peak = 0;
static TickType_t s_blow_next = 0;
static volatile bool s_imu_ready = false;
static volatile bool s_interact_allowed = false;
static uint32_t s_audio_calls = 0;

static void emit_event(bobby_event_type_t type, float strength, uint8_t level, uint8_t zone,
                       uint8_t id, uint8_t action)
{
    bobby_event_t event = {
        .t_ms = bobby_now_ms(),
        .type = type,
        .strength = strength,
        .level = level,
        .zone = zone,
        .id = id,
        .action = action,
    };
    esp_err_t err = bobby_events_push(&event);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "event %s dropped: %s", bobby_event_type_name(type), esp_err_to_name(err));
    }
}

static void emit(bobby_event_type_t type, float strength, uint8_t level, uint8_t zone, uint8_t id)
{
    emit_event(type, strength, level, zone, id, BOBBY_ACTION_PRESS);
}

static void read_right_button(bool pressed, TickType_t now)
{
    if (pressed && !s_prev_right) {
        s_right_since = now;
        s_right_held = false;
    } else if (pressed && !s_right_held && now - s_right_since >= pdMS_TO_TICKS(BOBBY_RIGHT_HOLD_MS)) {
        emit_event(BOBBY_EV_BUTTON, 0.0f, 0, 0, BOBBY_BUTTON_RIGHT, BOBBY_ACTION_HOLD);
        s_right_held = true;
    } else if (!pressed && s_prev_right && !s_right_held) {
        emit_event(BOBBY_EV_BUTTON, 0.0f, 0, 0, BOBBY_BUTTON_RIGHT, BOBBY_ACTION_PRESS);
    }
}

void bobby_sensing_emit_touch(uint8_t zone)
{
    emit(BOBBY_EV_TOUCH, 0.0f, 0, zone, 0);
}

void bobby_sensing_on_audio(const int16_t *samples, size_t count)
{
    if (samples == NULL || count == 0 || bobby_stage_skipped(BOBBY_STAGE_AUDIO)) {
        return;
    }
    if (s_audio_calls == 0) {
        bobby_stage_begin(BOBBY_STAGE_AUDIO);
    }
    if (s_audio_calls < 200 && ++s_audio_calls == 200) {
        bobby_stage_end(BOBBY_STAGE_AUDIO);
    }
    uint32_t sum = 0;
    for (size_t i = 0; i < count; i++) {
        int32_t value = samples[i];
        sum += (uint32_t)(value * value);
    }
    int32_t rms = (int32_t)sqrtf((float)sum / (float)count);
    TickType_t now = xTaskGetTickCount();
    if (rms > BOBBY_BLOW_THRESHOLD_RMS) {
        s_blow_frames++;
        if (rms > s_blow_peak) {
            s_blow_peak = rms;
        }
        return;
    }
    if (s_blow_frames >= BOBBY_BLOW_MIN_FRAMES && now >= s_blow_next) {
        float strength = (float)(s_blow_peak - BOBBY_BLOW_THRESHOLD_RMS) / 12000.0f;
        if (strength > 1.0f) {
            strength = 1.0f;
        }
        if (strength < 0.1f) {
            strength = 0.1f;
        }
        emit(BOBBY_EV_BLOW, strength, 0, 0, 0);
        s_blow_next = now + pdMS_TO_TICKS(1000);
    }
    s_blow_frames = 0;
    s_blow_peak = 0;
}

static void read_imu(void)
{
    float ax = 0.0f;
    float ay = 0.0f;
    float az = 0.0f;
    if (bsp_imu_get_accel(&ax, &ay, &az) != ESP_OK) {
        return;
    }
    float mag = sqrtf(ax * ax + ay * ay + az * az);
    bobby_event_type_t gesture = BOBBY_EV_COUNT;

    if (fabsf(mag - s_prev_mag) >= BOBBY_SHAKE_DELTA_G || mag >= (1.0f + BOBBY_SHAKE_DELTA_G)) {
        gesture = BOBBY_EV_SHAKE;
    } else if (az <= BOBBY_FLIP_Z_G) {
        gesture = BOBBY_EV_FACE_DOWN;
        s_flipped = true;
    } else if (s_flipped && az >= 0.85f) {
        gesture = BOBBY_EV_FACE_UP;
        s_flipped = false;
    } else if ((fabsf(ax) >= BOBBY_TILT_XY_G || fabsf(ay) >= BOBBY_TILT_XY_G) && fabsf(az) < 0.85f) {
        gesture = BOBBY_EV_TILT;
    } else {
        float gx = 0.0f;
        float gy = 0.0f;
        float gz = 0.0f;
        if (bsp_imu_get_gyro(&gx, &gy, &gz) == ESP_OK &&
            fabsf(gx) + fabsf(gy) + fabsf(gz) < 8.0f) {
            gesture = BOBBY_EV_HELD;
        }
    }
    s_prev_mag = mag;

    TickType_t now = xTaskGetTickCount();
    if (gesture != BOBBY_EV_COUNT && gesture != s_last_gesture && now >= s_gesture_until) {
        emit(gesture, 0.0f, 0, 0, 0);
        s_last_gesture = gesture;
        s_gesture_until = now + pdMS_TO_TICKS(BOBBY_GESTURE_COOLDOWN_MS);
    } else if (gesture == BOBBY_EV_COUNT) {
        s_last_gesture = BOBBY_EV_COUNT;
    }
}

static void read_interact(void)
{
    if (!s_interact_allowed) {
        return;
    }
    if (s_interact == NULL) {
        mosaico_interact_config_t config = MOSAICO_INTERACT_DEFAULT_CONFIG();
        if (mosaico_interact_open(&config, &s_interact) == ESP_OK) {
            bobby_output_set_interact(s_interact);
            ESP_LOGI(TAG, "Interaction module ready");
        }
        return;
    }

    mosaico_interact_inputs_t inputs;
    if (mosaico_interact_read_inputs(s_interact, &inputs) != ESP_OK) {
        return;
    }
    TickType_t now = xTaskGetTickCount();

    if (inputs.left_pressed && !s_prev_left) {
        emit(BOBBY_EV_BUTTON, 0.0f, 0, 0, BOBBY_BUTTON_LEFT);
    }
    read_right_button(inputs.right_pressed, now);
    if (inputs.motion_detected && !s_prev_pir && now >= s_pir_next) {
        emit(BOBBY_EV_PIR, 0.0f, 0, 0, 0);
        s_pir_next = now + pdMS_TO_TICKS(BOBBY_PIR_WAVE_COOLDOWN_MS);
    }
    if (inputs.light_level >= BOBBY_LIGHT_ON_LEVEL && s_light_state != 1) {
        emit(BOBBY_EV_LIGHT, 0.0f, inputs.light_level, 0, 0);
        s_light_state = 1;
    } else if (inputs.light_level <= BOBBY_LIGHT_OFF_LEVEL && s_light_state != 2) {
        emit(BOBBY_EV_LIGHT, 0.0f, inputs.light_level, 0, 0);
        s_light_state = 2;
    }
    s_prev_left = inputs.left_pressed;
    s_prev_right = inputs.right_pressed;
    s_prev_pir = inputs.motion_detected;
}

static void sensing_task(void *arg)
{
    (void)arg;
    uint32_t tick = 0;
    TickType_t last_wake = xTaskGetTickCount();
    for (;;) {
        if (s_imu_ready) {
            read_imu();
        }
        if (tick % 3U == 0) {
            read_interact();
        }
        tick++;
        xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(BOBBY_SENSE_PERIOD_MS));
    }
}

esp_err_t bobby_sensing_start_imu(void)
{
    const bsp_imu_config_t config = BSP_IMU_CONFIG_DEFAULT();
    esp_err_t err = bsp_imu_init();
    if (err == ESP_OK) {
        err = bsp_imu_start(&config);
    }
    s_imu_ready = err == ESP_OK;
    return err;
}

esp_err_t bobby_sensing_start_interact(void)
{
    s_interact_allowed = true;
    return ESP_OK;
}

esp_err_t bobby_sensing_start(void)
{
    if (xTaskCreate(sensing_task, "bobby_sense", 4096, NULL, 4, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
