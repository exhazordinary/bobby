#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef enum {
    BOBBY_STAGE_UI = 1u << 0,
    BOBBY_STAGE_OUTPUT = 1u << 1,
    BOBBY_STAGE_IMU = 1u << 2,
    BOBBY_STAGE_INTERACT = 1u << 3,
    BOBBY_STAGE_AUDIO = 1u << 4,
} bobby_stage_t;

esp_err_t bobby_app_start(void);
void bobby_stage_begin(bobby_stage_t stage);
void bobby_stage_end(bobby_stage_t stage);
bool bobby_stage_skipped(bobby_stage_t stage);
