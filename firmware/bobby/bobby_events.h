#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef enum {
    BOBBY_EV_BLOW = 0,
    BOBBY_EV_SHAKE,
    BOBBY_EV_TILT,
    BOBBY_EV_FACE_DOWN,
    BOBBY_EV_FACE_UP,
    BOBBY_EV_HELD,
    BOBBY_EV_TOUCH,
    BOBBY_EV_PIR,
    BOBBY_EV_LIGHT,
    BOBBY_EV_BUTTON,
    BOBBY_EV_PHOTO_TAKEN,
    BOBBY_EV_COUNT
} bobby_event_type_t;

typedef enum {
    BOBBY_ZONE_HEAD = 1,
    BOBBY_ZONE_BODY,
    BOBBY_ZONE_ENVELOPE,
    BOBBY_ZONE_CAKE
} bobby_zone_t;

typedef enum {
    BOBBY_BUTTON_LEFT = 1,
    BOBBY_BUTTON_RIGHT
} bobby_button_t;

typedef enum {
    BOBBY_ACTION_PRESS = 0,
    BOBBY_ACTION_HOLD
} bobby_action_t;

typedef struct {
    int64_t t_ms;
    bobby_event_type_t type;
    float strength;
    uint8_t level;
    uint8_t zone;
    uint8_t id;
    uint8_t action;
} bobby_event_t;

esp_err_t bobby_events_init(void);
esp_err_t bobby_events_push(const bobby_event_t *event);
esp_err_t bobby_events_pop(bobby_event_t *event);
size_t bobby_events_count(void);
uint32_t bobby_events_dropped_count(void);
const char *bobby_event_type_name(bobby_event_type_t type);
int64_t bobby_now_ms(void);
