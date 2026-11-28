#pragma once

#include <stddef.h>

#include "cJSON.h"
#include "esp_err.h"
#include "mosaico_module_interact.h"

esp_err_t bobby_output_init(void);
void bobby_output_handle_command(const cJSON *cmd);
void bobby_output_set_status(const cJSON *status);
void bobby_output_set_interact(mosaico_interact_handle_t handle);
