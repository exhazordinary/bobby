#include "bobby_backend.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bobby_config.h"
#include "bobby_events.h"
#include "bobby_output.h"
#include "cJSON.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "BOBBY_HTTP";

static esp_err_t post(const char *path, const char *content_type, const char *body, int body_len, char **out)
{
    char url[256];
    int written = snprintf(url, sizeof(url), "%s%s", BOBBY_BASE_URL, path);
    if (written < 0 || written >= (int)sizeof(url)) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = BOBBY_HTTP_TIMEOUT_MS,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = esp_http_client_set_header(client, "Content-Type", content_type);
    if (err == ESP_OK) {
        err = esp_http_client_set_header(client, "X-Device-Id", BOBBY_DEVICE_ID);
    }
    if (err == ESP_OK) {
        err = esp_http_client_set_post_field(client, body, body_len);
    }
    if (err == ESP_OK) {
        err = esp_http_client_perform(client);
    }
    int status = esp_http_client_get_status_code(client);
    if (err == ESP_OK && (status < 200 || status >= 300)) {
        ESP_LOGW(TAG, "HTTP %d at %s", status, path);
        err = ESP_FAIL;
    }
    if (err != ESP_OK) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return err;
    }

    size_t cap = 1024;
    size_t len = 0;
    char *buffer = malloc(cap);
    if (buffer == NULL) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return ESP_ERR_NO_MEM;
    }
    for (;;) {
        if (len + 1 >= cap) {
            cap *= 2;
            char *tmp = realloc(buffer, cap);
            if (tmp == NULL) {
                free(buffer);
                esp_http_client_close(client);
                esp_http_client_cleanup(client);
                return ESP_ERR_NO_MEM;
            }
            buffer = tmp;
        }
        int got = esp_http_client_read(client, buffer + len, (int)(cap - len - 1));
        if (got <= 0) {
            break;
        }
        len += (size_t)got;
    }
    buffer[len] = '\0';
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    *out = buffer;
    return ESP_OK;
}

static void copy_string(const cJSON *root, const char *key, char *dst, size_t n)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);
    if (cJSON_IsString(item) && item->valuestring != NULL) {
        snprintf(dst, n, "%s", item->valuestring);
    }
}

esp_err_t bobby_backend_start_conversation(bot_station_conversation_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const char *body = "{\"device_id\":\"bobby-01\"}";
    char *response = NULL;
    esp_err_t err = post(BOBBY_SESSION_START_PATH, "application/json", body, (int)strlen(body), &response);
    if (err != ESP_OK) {
        return err;
    }
    cJSON *root = cJSON_Parse(response);
    free(response);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return ESP_FAIL;
    }
    copy_string(root, "app_id", out->app_id, sizeof(out->app_id));
    copy_string(root, "channel", out->channel, sizeof(out->channel));
    copy_string(root, "uid", out->uid, sizeof(out->uid));
    copy_string(root, "agent_uid", out->agent_uid, sizeof(out->agent_uid));
    copy_string(root, "agent_id", out->agent_id, sizeof(out->agent_id));
    copy_string(root, "conversation_id", out->conversation_id, sizeof(out->conversation_id));
    bool ready = out->app_id[0] != '\0' && out->channel[0] != '\0' &&
                 out->uid[0] != '\0' && out->agent_uid[0] != '\0';
    cJSON_Delete(root);
    return ready ? ESP_OK : ESP_ERR_NOT_FOUND;
}

esp_err_t bobby_backend_post_photo(const uint8_t *jpeg, size_t len)
{
    if (jpeg == NULL || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    char *response = NULL;
    esp_err_t err = post(BOBBY_PHOTO_PATH, "image/jpeg", (const char *)jpeg, (int)len, &response);
    free(response);
    return err;
}

static void sync_task(void *arg)
{
    (void)arg;
    for (;;) {
        bobby_event_t pending[BOBBY_EVENT_QUEUE_LEN];
        size_t count = 0;
        cJSON *root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "device_id", BOBBY_DEVICE_ID);
        cJSON *events = cJSON_AddArrayToObject(root, "events");
        while (count < BOBBY_EVENT_QUEUE_LEN && bobby_events_pop(&pending[count]) == ESP_OK) {
            bobby_event_t *event = &pending[count];
            cJSON *item = cJSON_CreateObject();
            cJSON_AddNumberToObject(item, "t", (double)event->t_ms);
            cJSON_AddStringToObject(item, "type", bobby_event_type_name(event->type));
            if (event->type == BOBBY_EV_BLOW) {
                cJSON_AddNumberToObject(item, "strength", (double)event->strength);
            }
            if (event->type == BOBBY_EV_LIGHT) {
                cJSON_AddNumberToObject(item, "level", (double)event->level);
            }
            if (event->type == BOBBY_EV_TOUCH) {
                cJSON_AddStringToObject(item, "zone", event->zone == 1 ? "head" : "body");
            }
            if (event->type == BOBBY_EV_BUTTON) {
                cJSON_AddStringToObject(item, "id", event->id == 1 ? "left" : "right");
            }
            cJSON_AddItemToArray(events, item);
            count++;
        }

        char *body = cJSON_PrintUnformatted(root);
        cJSON_Delete(root);
        char *response = NULL;
        esp_err_t err = ESP_ERR_NO_MEM;
        if (body != NULL) {
            err = post(BOBBY_SYNC_PATH, "application/json", body, (int)strlen(body), &response);
            free(body);
        }
        if (err != ESP_OK) {
            for (size_t i = 0; i < count; i++) {
                bobby_events_push(&pending[i]);
            }
            ESP_LOGW(TAG, "sync failed: %s", esp_err_to_name(err));
        } else {
            cJSON *parsed = cJSON_Parse(response);
            if (cJSON_IsObject(parsed)) {
                const cJSON *commands = cJSON_GetObjectItemCaseSensitive(parsed, "commands");
                const cJSON *status = cJSON_GetObjectItemCaseSensitive(parsed, "status");
                if (cJSON_IsArray(commands)) {
                    const cJSON *command = NULL;
                    cJSON_ArrayForEach(command, commands) {
                        bobby_output_handle_command(command);
                    }
                }
                bobby_output_set_status(status);
            }
            cJSON_Delete(parsed);
        }
        free(response);
        vTaskDelay(pdMS_TO_TICKS(BOBBY_SYNC_PERIOD_MS));
    }
}

esp_err_t bobby_backend_init(void)
{
    return ESP_OK;
}

void bobby_backend_start_sync(void)
{
    xTaskCreate(sync_task, "bobby_sync", 8192, NULL, 5, NULL);
}
