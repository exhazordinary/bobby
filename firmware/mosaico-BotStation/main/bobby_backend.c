#include "bobby_backend.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bobby_config.h"
#include "bobby_events.h"
#include "bobby_output.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define BOBBY_URL_SIZE 256
#define BOBBY_BODY_SIZE 192

static const char *TAG = "BOBBY_HTTP";
static bool s_active;

static esp_err_t read_body(esp_http_client_handle_t client, char **out)
{
    char *buffer = calloc(1, BOBBY_JSON_BUFFER_SIZE + 1);
    if (buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }
    int total = 0;
    int got = 0;
    while (total < BOBBY_JSON_BUFFER_SIZE) {
        got = esp_http_client_read(client, buffer + total, BOBBY_JSON_BUFFER_SIZE - total);
        if (got <= 0) {
            break;
        }
        total += got;
    }
    if (got < 0) {
        free(buffer);
        return ESP_FAIL;
    }
    *out = buffer;
    return ESP_OK;
}

static esp_err_t write_all(esp_http_client_handle_t client, const char *body, int length)
{
    int sent = 0;
    while (sent < length) {
        int wrote = esp_http_client_write(client, body + sent, length - sent);
        if (wrote <= 0) {
            return ESP_FAIL;
        }
        sent += wrote;
    }
    return ESP_OK;
}

static esp_err_t post(const char *path, const char *content_type, const char *body, int length,
                      int timeout_ms, int *status, char **out)
{
    char url[BOBBY_URL_SIZE];
    int written = snprintf(url, sizeof(url), "%s%s", BOBBY_BASE_URL, path);
    if (written < 0 || written >= (int)sizeof(url)) {
        return ESP_ERR_INVALID_SIZE;
    }
    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = timeout_ms,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return ESP_ERR_NO_MEM;
    }
    esp_http_client_set_header(client, "Content-Type", content_type);
    esp_http_client_set_header(client, "X-Device-Key", BOBBY_DEVICE_KEY);
    esp_http_client_set_header(client, "X-Device-Id", BOBBY_DEVICE_ID);

    esp_err_t result = esp_http_client_open(client, length);
    if (result == ESP_OK) {
        result = write_all(client, body, length);
    }
    if (result == ESP_OK && esp_http_client_fetch_headers(client) < 0) {
        result = ESP_FAIL;
    }
    if (result == ESP_OK) {
        *status = esp_http_client_get_status_code(client);
        if (out != NULL) {
            result = read_body(client, out);
        }
    }
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return result;
}

static bool copy_field(const cJSON *object, const char *key, char *out, size_t size)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsString(item) || item->valuestring == NULL || item->valuestring[0] == '\0') {
        ESP_LOGE(TAG, "session response is missing %s", key);
        return false;
    }
    size_t length = strlen(item->valuestring);
    if (length >= size) {
        ESP_LOGE(TAG, "session response field %s is too long", key);
        return false;
    }
    memcpy(out, item->valuestring, length + 1);
    return true;
}

static bool parse_conversation(const char *response, bot_station_conversation_t *out,
                               char *whip_url, size_t whip_url_size,
                               char *whip_token, size_t whip_token_size)
{
    cJSON *root = cJSON_Parse(response);
    const cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
    const cJSON *rtc = cJSON_GetObjectItemCaseSensitive(data, "rtc");
    const cJSON *whip = cJSON_GetObjectItemCaseSensitive(data, "whip");
    memset(out, 0, sizeof(*out));
    bool parsed = root != NULL &&
        copy_field(data, "conversation_id", out->conversation_id, sizeof(out->conversation_id)) &&
        copy_field(data, "agent_id", out->agent_id, sizeof(out->agent_id)) &&
        copy_field(data, "agent_uid", out->agent_uid, sizeof(out->agent_uid)) &&
        copy_field(data, "channel", out->channel, sizeof(out->channel)) &&
        copy_field(rtc, "app_id", out->app_id, sizeof(out->app_id)) &&
        copy_field(rtc, "uid", out->uid, sizeof(out->uid)) &&
        copy_field(whip, "url", whip_url, whip_url_size) &&
        copy_field(whip, "token", whip_token, whip_token_size);
    cJSON_Delete(root);
    return parsed;
}

esp_err_t bobby_backend_start_conversation(bot_station_conversation_t *out,
                                           char *whip_url, size_t whip_url_size,
                                           char *whip_token, size_t whip_token_size)
{
    if (out == NULL || whip_url == NULL || whip_token == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    char body[BOBBY_BODY_SIZE];
    snprintf(body, sizeof(body), "{\"device_id\":\"%s\"}", BOBBY_DEVICE_ID);
    int status = 0;
    char *response = NULL;
    esp_err_t result = post(BOBBY_SESSION_START_PATH, "application/json", body, (int)strlen(body),
                            BOBBY_SESSION_TIMEOUT_MS, &status, &response);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "session start request failed: %s", esp_err_to_name(result));
        return result;
    }
    if (status != 201) {
        ESP_LOGE(TAG, "session start returned HTTP %d: %.200s", status, response);
        free(response);
        return ESP_FAIL;
    }
    bool parsed = parse_conversation(response, out, whip_url, whip_url_size,
                                     whip_token, whip_token_size);
    free(response);
    if (!parsed) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    s_active = true;
    ESP_LOGI(TAG, "session started: channel=%s uid=%s agent=%s", out->channel, out->uid,
             out->agent_id);
    return ESP_OK;
}

esp_err_t bobby_backend_stop_conversation(const char *reason)
{
    char body[BOBBY_BODY_SIZE];
    snprintf(body, sizeof(body), "{\"device_id\":\"%s\",\"reason\":\"%s\"}", BOBBY_DEVICE_ID,
             reason != NULL ? reason : "user_requested");
    int status = 0;
    esp_err_t result = post(BOBBY_SESSION_STOP_PATH, "application/json", body, (int)strlen(body),
                            BOBBY_HTTP_TIMEOUT_MS, &status, NULL);
    s_active = false;
    if (result != ESP_OK) {
        return result;
    }
    return status == 204 || status == 404 ? ESP_OK : ESP_FAIL;
}

bool bobby_backend_has_active_conversation(void)
{
    return s_active;
}

esp_err_t bobby_backend_post_photo(const uint8_t *jpeg, size_t len)
{
    if (jpeg == NULL || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    int status = 0;
    esp_err_t result = post(BOBBY_PHOTO_PATH, "image/jpeg", (const char *)jpeg, (int)len,
                            BOBBY_SESSION_TIMEOUT_MS, &status, NULL);
    if (result == ESP_OK && status != 201) {
        ESP_LOGW(TAG, "photo upload returned HTTP %d", status);
        result = ESP_FAIL;
    }
    return result;
}

static const char *zone_name(uint8_t zone)
{
    switch (zone) {
    case BOBBY_ZONE_BODY:
        return "body";
    case BOBBY_ZONE_ENVELOPE:
        return "envelope";
    case BOBBY_ZONE_CAKE:
        return "cake";
    default:
        return "head";
    }
}

static cJSON *event_json(const bobby_event_t *event)
{
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "type", bobby_event_type_name(event->type));
    switch (event->type) {
    case BOBBY_EV_BLOW:
        cJSON_AddNumberToObject(item, "strength", (double)event->strength);
        break;
    case BOBBY_EV_LIGHT:
        cJSON_AddStringToObject(item, "state", event->level >= BOBBY_LIGHT_ON_LEVEL ? "on" : "off");
        break;
    case BOBBY_EV_TOUCH:
        cJSON_AddStringToObject(item, "zone", zone_name(event->zone));
        break;
    case BOBBY_EV_BUTTON:
        cJSON_AddStringToObject(item, "id", event->id == BOBBY_BUTTON_LEFT ? "left" : "right");
        cJSON_AddStringToObject(item, "action",
                                event->action == BOBBY_ACTION_HOLD ? "hold" : "press");
        break;
    default:
        break;
    }
    return item;
}

static void apply_response(const char *response)
{
    cJSON *parsed = cJSON_Parse(response);
    if (!cJSON_IsObject(parsed)) {
        ESP_LOGW(TAG, "sync response is not JSON");
        cJSON_Delete(parsed);
        return;
    }
    const cJSON *commands = cJSON_GetObjectItemCaseSensitive(parsed, "commands");
    if (cJSON_IsArray(commands)) {
        const cJSON *command = NULL;
        cJSON_ArrayForEach(command, commands) {
            bobby_output_handle_command(command);
        }
    }
    bobby_output_set_status(cJSON_GetObjectItemCaseSensitive(parsed, "status"));
    cJSON_Delete(parsed);
}

static void sync_task(void *arg)
{
    (void)arg;
    static bobby_event_t pending[BOBBY_EVENT_QUEUE_LEN];
    for (;;) {
        size_t count = 0;
        cJSON *root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "device_id", BOBBY_DEVICE_ID);
        cJSON *events = cJSON_AddArrayToObject(root, "events");
        while (count < BOBBY_EVENT_QUEUE_LEN && bobby_events_pop(&pending[count]) == ESP_OK) {
            cJSON_AddItemToArray(events, event_json(&pending[count]));
            count++;
        }
        char *body = cJSON_PrintUnformatted(root);
        cJSON_Delete(root);

        int status = 0;
        char *response = NULL;
        esp_err_t result = ESP_ERR_NO_MEM;
        if (body != NULL) {
            result = post(BOBBY_SYNC_PATH, "application/json", body, (int)strlen(body),
                          BOBBY_HTTP_TIMEOUT_MS, &status, &response);
            free(body);
        }
        bool retry = result != ESP_OK || status >= 500;
        if (result == ESP_OK && status == 200) {
            apply_response(response);
        } else if (retry) {
            ESP_LOGW(TAG, "sync failed (%s, HTTP %d); keeping %u events",
                     esp_err_to_name(result), status, (unsigned)count);
            for (size_t i = 0; i < count; i++) {
                bobby_events_push(&pending[i]);
            }
        } else {
            ESP_LOGE(TAG, "sync rejected with HTTP %d; dropping %u events: %.200s", status,
                     (unsigned)count, response != NULL ? response : "");
        }
        free(response);
        vTaskDelay(pdMS_TO_TICKS(BOBBY_SYNC_PERIOD_MS));
    }
}

esp_err_t bobby_backend_init(void)
{
    if (BOBBY_BASE_URL[0] == '\0' || BOBBY_DEVICE_KEY[0] == '\0') {
        ESP_LOGE(TAG, "set CONFIG_MYBOT_BOBBY_BACKEND_URL and CONFIG_MYBOT_BOBBY_DEVICE_KEY");
        return ESP_ERR_INVALID_STATE;
    }
    return ESP_OK;
}

void bobby_backend_start_sync(void)
{
    if (xTaskCreate(sync_task, "bobby_sync", 8192, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "could not start the sync task");
    }
}
