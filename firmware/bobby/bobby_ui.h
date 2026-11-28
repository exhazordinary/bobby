#pragma once

#include "esp_err.h"

typedef enum {
    BOBBY_FACE_IDLE = 0,
    BOBBY_FACE_HAPPY,
    BOBBY_FACE_SLEEPY,
    BOBBY_FACE_WORRIED,
    BOBBY_FACE_DIZZY,
    BOBBY_FACE_EATING,
    BOBBY_FACE_ENVELOPE,
    BOBBY_FACE_COUNT
} bobby_face_t;

esp_err_t bobby_ui_init(void);
void bobby_ui_set_face(bobby_face_t face);
void bobby_ui_set_status(const char *alert, const char *pet_time);
void bobby_ui_show(const char *text);
bobby_face_t bobby_ui_face_from_name(const char *name);
