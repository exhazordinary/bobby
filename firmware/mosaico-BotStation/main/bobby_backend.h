#pragma once

#include <stddef.h>
#include <stdint.h>

#include "bot_station.h"
#include "esp_err.h"

esp_err_t bobby_backend_init(void);
esp_err_t bobby_backend_start_conversation(bot_station_conversation_t *out);
esp_err_t bobby_backend_post_photo(const uint8_t *jpeg, size_t len);
void bobby_backend_start_sync(void);
