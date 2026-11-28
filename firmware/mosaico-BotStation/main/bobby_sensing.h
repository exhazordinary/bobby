#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t bobby_sensing_start(void);
esp_err_t bobby_sensing_start_imu(void);
esp_err_t bobby_sensing_start_interact(void);
void bobby_sensing_on_audio(const int16_t *samples, size_t count);
void bobby_sensing_emit_touch(uint8_t zone);
