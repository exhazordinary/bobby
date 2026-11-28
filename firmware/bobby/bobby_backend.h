#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bot_station.h"
#include "esp_err.h"

esp_err_t bobby_backend_init(void);
esp_err_t bobby_backend_start_conversation(bot_station_conversation_t *out,
                                           char *whip_url, size_t whip_url_size,
                                           char *whip_token, size_t whip_token_size);
esp_err_t bobby_backend_stop_conversation(const char *reason);
bool bobby_backend_has_active_conversation(void);
esp_err_t bobby_backend_post_photo(const uint8_t *jpeg, size_t len);
void bobby_backend_start_sync(void);
