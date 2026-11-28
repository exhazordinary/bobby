#include "bobby_camera.h"

#include <stdlib.h>

#include "bobby_backend.h"
#include "bobby_ui.h"
#include "driver/jpeg_encode.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mosaico_module_camera.h"

#define SETTLE_FRAMES 10
#define JPEG_QUALITY 80
#define JPEG_TIMEOUT_MS 1000
#define RESULT_SHOW_MS 2500

static const char *TAG = "BOBBY_CAM";

static TaskHandle_t s_task;
static mosaico_camera_handle_t s_camera;
static jpeg_encoder_handle_t s_encoder;
static uint8_t *s_jpeg;
static size_t s_jpeg_capacity;

static esp_err_t prepare(void)
{
    if (s_camera == NULL) {
        mosaico_camera_config_t config = MOSAICO_CAMERA_DEFAULT_CONFIG();
        config.pixel_format = V4L2_PIX_FMT_UYVY;
        esp_err_t err = mosaico_camera_new(&config, &s_camera);
        if (err != ESP_OK) {
            s_camera = NULL;
            return err;
        }
    }
    if (s_encoder == NULL) {
        const jpeg_encode_engine_cfg_t engine = {.timeout_ms = JPEG_TIMEOUT_MS};
        esp_err_t err = jpeg_new_encoder_engine(&engine, &s_encoder);
        if (err != ESP_OK) {
            s_encoder = NULL;
            return err;
        }
    }
    return ESP_OK;
}

static esp_err_t ensure_buffer(void)
{
    if (s_jpeg != NULL) {
        return ESP_OK;
    }
    mosaico_camera_info_t info = {0};
    esp_err_t err = mosaico_camera_get_info(s_camera, &info);
    if (err != ESP_OK) {
        return err;
    }
    const jpeg_encode_memory_alloc_cfg_t memory = {.buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER};
    s_jpeg = jpeg_alloc_encoder_mem(info.frame_buffer_size, &memory, &s_jpeg_capacity);
    return s_jpeg != NULL ? ESP_OK : ESP_ERR_NO_MEM;
}

static esp_err_t encode_frame(uint32_t *out_size)
{
    mosaico_camera_frame_t frame = {0};
    esp_err_t err = mosaico_camera_get_frame(s_camera, &frame);
    if (err != ESP_OK) {
        return err;
    }
    err = ESP_ERR_NOT_SUPPORTED;
    if (frame.pixel_format == V4L2_PIX_FMT_UYVY && frame.size > 0) {
        const jpeg_encode_cfg_t config = {
            .height = frame.height,
            .width = frame.width,
            .src_type = JPEG_ENCODE_IN_FORMAT_YUV422,
            .sub_sample = JPEG_DOWN_SAMPLING_YUV422,
            .image_quality = JPEG_QUALITY,
        };
        err = jpeg_encoder_process(s_encoder, &config, frame.data, frame.size, s_jpeg,
                                   s_jpeg_capacity, out_size);
        ESP_LOGI(TAG, "frame %lux%lu encoded to %lu bytes", (unsigned long)frame.width,
                 (unsigned long)frame.height, (unsigned long)*out_size);
    }
    esp_err_t returned = mosaico_camera_return_frame(s_camera, &frame);
    return err != ESP_OK ? err : returned;
}

static esp_err_t capture(uint32_t *out_size)
{
    esp_err_t err = prepare();
    if (err != ESP_OK) {
        return err;
    }
    err = mosaico_camera_open(s_camera);
    if (err != ESP_OK) {
        return err;
    }
    err = ensure_buffer();
    if (err == ESP_OK) {
        err = mosaico_camera_start_stream(s_camera);
        if (err == ESP_OK) {
            err = mosaico_camera_discard_frames(s_camera, SETTLE_FRAMES);
            if (err == ESP_OK) {
                err = encode_frame(out_size);
            }
            esp_err_t stopped = mosaico_camera_stop_stream(s_camera);
            if (stopped != ESP_OK) {
                ESP_LOGW(TAG, "stop stream: %s", esp_err_to_name(stopped));
            }
        }
    }
    esp_err_t closed = mosaico_camera_close(s_camera);
    if (closed != ESP_OK) {
        ESP_LOGW(TAG, "close camera: %s", esp_err_to_name(closed));
    }
    return err;
}

static void camera_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        uint32_t size = 0;
        esp_err_t err = capture(&size);
        if (err == ESP_OK) {
            err = bobby_backend_post_photo(s_jpeg, size);
        }
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "photo uploaded (%lu bytes)", (unsigned long)size);
            bobby_ui_show("PHOTO SENT!");
        } else {
            ESP_LOGW(TAG, "photo failed: %s", esp_err_to_name(err));
            bobby_ui_show("CAMERA OOPS");
        }
        vTaskDelay(pdMS_TO_TICKS(RESULT_SHOW_MS));
        bobby_ui_show("");
        ulTaskNotifyTake(pdTRUE, 0);
    }
}

esp_err_t bobby_camera_init(void)
{
    if (s_task != NULL) {
        return ESP_OK;
    }
    if (xTaskCreate(camera_task, "bobby_cam", 8192, NULL, 3, &s_task) != pdPASS) {
        s_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void bobby_camera_request(void)
{
    if (s_task != NULL) {
        xTaskNotifyGive(s_task);
    }
}
