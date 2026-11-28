#include "bobby_ui.h"

#include <stdio.h>
#include <string.h>

#include "bobby_events.h"
#include "bobby_sensing.h"
#include "bsp/display.h"
#include "esp_log.h"
#include "lvgl.h"

#define SCREEN_SIZE 480
#define FACE_CX 240
#define FACE_CY 200
#define HEAD_R 148
#define EYE_DX 56
#define EYE_Y (FACE_CY - 14)
#define NOSE_Y (FACE_CY + 20)
#define MOUTH_Y (FACE_CY + 30)
#define TICK_MS 50
#define BLINK_MS 140
#define CHOMP_MS 260

#define COLOR_BG 0x0E1420
#define COLOR_SKIN 0xFFD6A5
#define COLOR_EAR 0xF7A8B8
#define COLOR_INK 0x2B1B16
#define COLOR_WHITE 0xFFFFFF
#define COLOR_CHEEK 0xF47C8E
#define COLOR_TONGUE 0xE35B5B
#define COLOR_SLEEP 0x9D85E8
#define COLOR_PAPER 0xFFF4E6
#define COLOR_TEXT 0xF5EDE3
#define COLOR_MUTED 0x8C93A8

static const char *TAG = "BOBBY_UI";

typedef struct {
    lv_layer_t *layer;
    int32_t x;
    int32_t y;
} pen_t;

static lv_obj_t *s_face_obj;
static lv_obj_t *s_message;
static lv_obj_t *s_status;
static bobby_face_t s_face = BOBBY_FACE_IDLE;
static bool s_blinking;
static bool s_chomp_open;
static uint32_t s_next_blink;
static uint32_t s_blink_end;
static uint32_t s_next_chomp;
static char s_alert[32] = "ok";
static char s_pet_time[16] = "";
static char s_extra[64] = "";

static void oval(const pen_t *pen, int32_t cx, int32_t cy, int32_t w, int32_t h, uint32_t color,
                 lv_opa_t opa)
{
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.radius = LV_RADIUS_CIRCLE;
    dsc.bg_color = lv_color_hex(color);
    dsc.bg_opa = opa;
    int32_t x1 = pen->x + cx - w / 2;
    int32_t y1 = pen->y + cy - h / 2;
    lv_area_t area = {x1, y1, x1 + w - 1, y1 + h - 1};
    lv_draw_rect(pen->layer, &dsc, &area);
}

static void disc(const pen_t *pen, int32_t cx, int32_t cy, int32_t r, uint32_t color)
{
    oval(pen, cx, cy, r * 2, r * 2, color, LV_OPA_COVER);
}

static void box(const pen_t *pen, int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t radius,
                uint32_t color, int32_t border)
{
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.radius = radius;
    dsc.bg_color = lv_color_hex(color);
    dsc.border_width = border;
    dsc.border_color = lv_color_hex(COLOR_INK);
    lv_area_t area = {pen->x + x1, pen->y + y1, pen->x + x2, pen->y + y2};
    lv_draw_rect(pen->layer, &dsc, &area);
}

static void arc(const pen_t *pen, int32_t cx, int32_t cy, int32_t r, int32_t width, int32_t start,
                int32_t end, uint32_t color)
{
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.center = (lv_point_t){pen->x + cx, pen->y + cy};
    dsc.radius = (uint16_t)r;
    dsc.width = width;
    dsc.start_angle = start;
    dsc.end_angle = end;
    dsc.rounded = 1;
    dsc.color = lv_color_hex(color);
    lv_draw_arc(pen->layer, &dsc);
}

static void line(const pen_t *pen, int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t width,
                 uint32_t color)
{
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.p1 = (lv_point_precise_t){pen->x + x1, pen->y + y1};
    dsc.p2 = (lv_point_precise_t){pen->x + x2, pen->y + y2};
    dsc.width = width;
    dsc.round_start = 1;
    dsc.round_end = 1;
    dsc.color = lv_color_hex(color);
    lv_draw_line(pen->layer, &dsc);
}

static void glyph(const pen_t *pen, int32_t x, int32_t y, const char *text, const lv_font_t *font)
{
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.text = text;
    dsc.font = font;
    dsc.color = lv_color_hex(COLOR_SLEEP);
    lv_area_t area = {pen->x + x, pen->y + y, pen->x + x + 50, pen->y + y + 50};
    lv_draw_label(pen->layer, &dsc, &area);
}

static void draw_head(const pen_t *pen)
{
    for (int side = -1; side <= 1; side += 2) {
        disc(pen, FACE_CX + side * 106, FACE_CY - 110, 46, COLOR_SKIN);
        disc(pen, FACE_CX + side * 102, FACE_CY - 104, 25, COLOR_EAR);
    }
    disc(pen, FACE_CX, FACE_CY, HEAD_R, COLOR_SKIN);
    lv_opa_t blush = s_face == BOBBY_FACE_HAPPY || s_face == BOBBY_FACE_EATING ? LV_OPA_80 : LV_OPA_50;
    oval(pen, FACE_CX - 96, FACE_CY + 32, 46, 26, COLOR_CHEEK, blush);
    oval(pen, FACE_CX + 96, FACE_CY + 32, 46, 26, COLOR_CHEEK, blush);
}

static void open_eye(const pen_t *pen, int32_t ex, int32_t ey, int32_t w, int32_t h)
{
    if (s_blinking) {
        oval(pen, ex, ey + 8, w + 6, 8, COLOR_INK, LV_OPA_COVER);
        return;
    }
    oval(pen, ex, ey, w, h, COLOR_INK, LV_OPA_COVER);
    disc(pen, ex + w / 5, ey - h / 5, w / 5, COLOR_WHITE);
    disc(pen, ex - w / 5, ey + h / 4, w / 10, COLOR_WHITE);
}

static void draw_eyes(const pen_t *pen)
{
    for (int side = -1; side <= 1; side += 2) {
        int32_t ex = FACE_CX + side * EYE_DX;
        switch (s_face) {
        case BOBBY_FACE_HAPPY:
        case BOBBY_FACE_EATING:
            arc(pen, ex, EYE_Y + 10, 20, 8, 200, 340, COLOR_INK);
            break;
        case BOBBY_FACE_SLEEPY:
            arc(pen, ex, EYE_Y - 6, 20, 8, 20, 160, COLOR_INK);
            break;
        case BOBBY_FACE_WORRIED:
            open_eye(pen, ex, EYE_Y + 4, 36, 46);
            line(pen, ex + side * 20, EYE_Y - 30, ex - side * 16, EYE_Y - 44, 7, COLOR_INK);
            break;
        case BOBBY_FACE_DIZZY:
            arc(pen, ex, EYE_Y, 20, 6, 0, 280, COLOR_INK);
            arc(pen, ex, EYE_Y, 9, 5, 180, 90, COLOR_INK);
            break;
        default:
            open_eye(pen, ex, EYE_Y, 40, 56);
            break;
        }
    }
}

static void cat_mouth(const pen_t *pen)
{
    arc(pen, FACE_CX - 10, MOUTH_Y, 10, 6, 0, 180, COLOR_INK);
    arc(pen, FACE_CX + 10, MOUTH_Y, 10, 6, 0, 180, COLOR_INK);
}

static void draw_mouth(const pen_t *pen)
{
    oval(pen, FACE_CX, NOSE_Y, 18, 11, COLOR_INK, LV_OPA_COVER);
    switch (s_face) {
    case BOBBY_FACE_HAPPY:
        disc(pen, FACE_CX, MOUTH_Y, 28, COLOR_INK);
        box(pen, FACE_CX - 30, MOUTH_Y - 30, FACE_CX + 30, MOUTH_Y - 1, 0, COLOR_SKIN, 0);
        disc(pen, FACE_CX, MOUTH_Y + 16, 12, COLOR_TONGUE);
        break;
    case BOBBY_FACE_SLEEPY:
        cat_mouth(pen);
        glyph(pen, FACE_CX + 158, FACE_CY - 60, "z", &lv_font_montserrat_28);
        glyph(pen, FACE_CX + 180, FACE_CY - 118, "Z", &lv_font_montserrat_40);
        break;
    case BOBBY_FACE_WORRIED:
        arc(pen, FACE_CX, MOUTH_Y + 24, 18, 7, 215, 325, COLOR_INK);
        break;
    case BOBBY_FACE_DIZZY:
        arc(pen, FACE_CX - 10, MOUTH_Y + 14, 10, 6, 180, 360, COLOR_INK);
        arc(pen, FACE_CX + 10, MOUTH_Y + 14, 10, 6, 0, 180, COLOR_INK);
        break;
    case BOBBY_FACE_EATING:
        if (s_chomp_open) {
            disc(pen, FACE_CX, MOUTH_Y + 6, 22, COLOR_INK);
            disc(pen, FACE_CX, MOUTH_Y + 16, 10, COLOR_TONGUE);
        } else {
            cat_mouth(pen);
        }
        break;
    default:
        cat_mouth(pen);
        break;
    }
}

static void draw_envelope(const pen_t *pen)
{
    int32_t x1 = FACE_CX - 72;
    int32_t y1 = FACE_CY + 92;
    int32_t x2 = FACE_CX + 72;
    int32_t y2 = FACE_CY + 184;
    box(pen, x1, y1, x2, y2, 12, COLOR_PAPER, 4);
    line(pen, x1 + 10, y1 + 10, FACE_CX, y1 + 50, 5, COLOR_INK);
    line(pen, x2 - 10, y1 + 10, FACE_CX, y1 + 50, 5, COLOR_INK);
    disc(pen, FACE_CX, y1 + 52, 11, COLOR_CHEEK);
    disc(pen, x1 + 2, y1 + 50, 20, COLOR_SKIN);
    disc(pen, x2 - 2, y1 + 50, 20, COLOR_SKIN);
}

static void on_draw(lv_event_t *event)
{
    lv_area_t coords;
    lv_obj_get_coords(lv_event_get_target_obj(event), &coords);
    pen_t pen = {lv_event_get_layer(event), coords.x1, coords.y1};
    draw_head(&pen);
    draw_eyes(&pen);
    draw_mouth(&pen);
    if (s_face == BOBBY_FACE_ENVELOPE) {
        draw_envelope(&pen);
    }
}

static void invalidate_features(void)
{
    lv_area_t coords;
    lv_obj_get_coords(s_face_obj, &coords);
    lv_area_t area = {coords.x1 + FACE_CX - 90, coords.y1 + EYE_Y - 40, coords.x1 + FACE_CX + 90,
                      coords.y1 + MOUTH_Y + 40};
    lv_obj_invalidate_area(s_face_obj, &area);
}

static bool face_blinks(void)
{
    return s_face == BOBBY_FACE_IDLE || s_face == BOBBY_FACE_WORRIED || s_face == BOBBY_FACE_ENVELOPE;
}

static void on_tick(lv_timer_t *timer)
{
    (void)timer;
    if (s_face_obj == NULL || lv_obj_has_flag(s_face_obj, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }
    uint32_t now = lv_tick_get();
    if (s_blinking && now >= s_blink_end) {
        s_blinking = false;
        invalidate_features();
    } else if (!s_blinking && face_blinks() && now >= s_next_blink) {
        s_blinking = true;
        s_blink_end = now + BLINK_MS;
        s_next_blink = now + 2500 + lv_rand(0, 2500);
        invalidate_features();
    }
    if (s_face == BOBBY_FACE_EATING && now >= s_next_chomp) {
        s_chomp_open = !s_chomp_open;
        s_next_chomp = now + CHOMP_MS;
        invalidate_features();
    }
}

static void set_label(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static void render(void)
{
    lv_obj_remove_flag(s_face_obj, LV_OBJ_FLAG_HIDDEN);
    set_label(s_message, s_extra);
    bool alert = s_alert[0] != '\0' && strcmp(s_alert, "ok") != 0;
    set_label(s_status, alert ? s_alert : s_pet_time);
}

static void refresh(bool face_changed)
{
    if (s_face_obj == NULL) {
        return;
    }
    if (!bsp_display_lock(2000)) {
        return;
    }
    if (face_changed) {
        s_blinking = false;
        lv_obj_invalidate(s_face_obj);
    }
    render();
    bsp_display_unlock();
}

static void on_face_clicked(lv_event_t *event)
{
    lv_obj_t *target = lv_event_get_current_target(event);
    lv_indev_t *indev = lv_indev_active();
    uint8_t zone = BOBBY_ZONE_HEAD;
    if (s_face == BOBBY_FACE_ENVELOPE) {
        zone = BOBBY_ZONE_ENVELOPE;
    } else if (indev != NULL) {
        lv_point_t point;
        lv_area_t area;
        lv_indev_get_point(indev, &point);
        lv_obj_get_coords(target, &area);
        if (point.y > area.y1 + FACE_CY + HEAD_R / 2) {
            zone = BOBBY_ZONE_BODY;
        }
    }
    bobby_sensing_emit_touch(zone);
    if (zone == BOBBY_ZONE_ENVELOPE) {
        s_face = BOBBY_FACE_HAPPY;
        s_extra[0] = '\0';
        lv_obj_invalidate(s_face_obj);
        render();
    }
}

static void on_face_long_pressed(lv_event_t *event)
{
    (void)event;
    lv_obj_add_flag(s_face_obj, LV_OBJ_FLAG_HIDDEN);
}

bobby_face_t bobby_ui_face_from_name(const char *name)
{
    if (name == NULL) {
        return BOBBY_FACE_IDLE;
    }
    if (strcmp(name, "happy") == 0) {
        return BOBBY_FACE_HAPPY;
    }
    if (strcmp(name, "sleepy") == 0) {
        return BOBBY_FACE_SLEEPY;
    }
    if (strcmp(name, "worried") == 0) {
        return BOBBY_FACE_WORRIED;
    }
    if (strcmp(name, "dizzy") == 0) {
        return BOBBY_FACE_DIZZY;
    }
    if (strcmp(name, "eating") == 0) {
        return BOBBY_FACE_EATING;
    }
    if (strcmp(name, "love") == 0) {
        return BOBBY_FACE_HAPPY;
    }
    if (strcmp(name, "excited") == 0) {
        return BOBBY_FACE_HAPPY;
    }
    if (strcmp(name, "sad") == 0) {
        return BOBBY_FACE_WORRIED;
    }
    return BOBBY_FACE_IDLE;
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int32_t y)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_width(label, 448);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_label_set_text(label, "");
    lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, y);
    return label;
}

esp_err_t bobby_ui_init(void)
{
    if (s_face_obj != NULL) {
        return ESP_OK;
    }
    if (!bsp_display_lock(2000)) {
        return ESP_ERR_TIMEOUT;
    }
    lv_mem_monitor_t mem;
    lv_mem_monitor(&mem);
    ESP_LOGI(TAG, "LVGL heap before Bobby UI: free=%u biggest=%u", (unsigned)mem.free_size,
             (unsigned)mem.free_biggest_size);
    s_face_obj = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(s_face_obj);
    lv_obj_set_size(s_face_obj, SCREEN_SIZE, SCREEN_SIZE);
    lv_obj_set_pos(s_face_obj, 0, 0);
    lv_obj_set_style_bg_color(s_face_obj, lv_color_hex(COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_face_obj, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_face_obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_face_obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_face_obj, on_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(s_face_obj, on_face_clicked, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(s_face_obj, on_face_long_pressed, LV_EVENT_LONG_PRESSED, NULL);
    s_message = make_label(s_face_obj, &lv_font_montserrat_28, COLOR_TEXT, -44);
    s_status = make_label(s_face_obj, &lv_font_montserrat_20, COLOR_MUTED, -12);
    s_next_blink = lv_tick_get() + 1500;
    lv_timer_create(on_tick, TICK_MS, NULL);
    render();
    lv_mem_monitor(&mem);
    ESP_LOGI(TAG, "LVGL heap after Bobby UI: free=%u", (unsigned)mem.free_size);
    bsp_display_unlock();
    ESP_LOGI(TAG, "Bobby face ready");
    return ESP_OK;
}

void bobby_ui_set_face(bobby_face_t face)
{
    if (face < 0 || face >= BOBBY_FACE_COUNT) {
        return;
    }
    bool changed = face != s_face;
    s_face = face;
    refresh(changed);
}

void bobby_ui_set_status(const char *alert, const char *pet_time)
{
    if (alert != NULL) {
        snprintf(s_alert, sizeof(s_alert), "%s", alert);
    }
    if (pet_time != NULL) {
        snprintf(s_pet_time, sizeof(s_pet_time), "%s", pet_time);
    }
    refresh(false);
}

void bobby_ui_show(const char *text)
{
    if (text != NULL) {
        snprintf(s_extra, sizeof(s_extra), "%s", text);
    } else {
        s_extra[0] = '\0';
    }
    refresh(false);
}
