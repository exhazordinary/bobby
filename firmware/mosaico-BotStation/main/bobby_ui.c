#include "bobby_ui.h"

#include <stdio.h>
#include <string.h>

#include "bobby_events.h"
#include "bobby_sensing.h"
#include "bsp/display.h"
#include "esp_log.h"

#define TICK_MS 50
#define BLINK_MS 140
#define CHOMP_MS 260
#define WIGGLE_MS 900

#define COLOR_BODY 0xFFD3B0
#define COLOR_INK 0x3D2A2E
#define COLOR_WHITE 0xFFFFFF
#define COLOR_BLUSH 0xF39AAE
#define COLOR_TONGUE 0xE0637A
#define COLOR_SLEEP 0x8E6FD1
#define COLOR_PAPER 0xFFFDF8

static const char *TAG = "BOBBY_UI";

typedef struct {
    lv_layer_t *layer;
    int32_t x;
    int32_t y;
} pen_t;

typedef struct {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
} blob_part_t;

static const blob_part_t kBlob[] = {
    {0, -4, 116, 100},
    {-34, 34, 34, 30},
    {0, 38, 36, 30},
    {34, 34, 34, 30},
    {12, -52, 16, 16},
};

static lv_obj_t *s_badge;
static lv_timer_t *s_timer;
static bobby_face_t s_face = BOBBY_FACE_IDLE;
static bool s_blinking;
static bool s_chomp_open;
static uint32_t s_next_blink;
static uint32_t s_blink_end;
static uint32_t s_next_chomp;
static uint32_t s_wiggle_end;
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
    lv_area_t area = {pen->x + x, pen->y + y, pen->x + x + 30, pen->y + y + 30};
    lv_draw_label(pen->layer, &dsc, &area);
}

static bobby_face_t shown_face(void)
{
    if (s_face != BOBBY_FACE_ENVELOPE && lv_tick_get() < s_wiggle_end) {
        return BOBBY_FACE_HAPPY;
    }
    return s_face;
}

static void draw_body(const pen_t *pen, uint32_t outline, int32_t squish)
{
    size_t count = sizeof(kBlob) / sizeof(kBlob[0]);
    for (size_t i = 0; i < count; i++) {
        oval(pen, kBlob[i].x, kBlob[i].y, kBlob[i].w + 9 + squish, kBlob[i].h + 9 - squish, outline,
             LV_OPA_COVER);
    }
    for (size_t i = 0; i < count; i++) {
        oval(pen, kBlob[i].x, kBlob[i].y, kBlob[i].w + squish, kBlob[i].h - squish, COLOR_BODY,
             LV_OPA_COVER);
    }
}

static void open_eye(const pen_t *pen, int32_t ex, int32_t ey, int32_t w, int32_t h)
{
    if (s_blinking) {
        oval(pen, ex, ey + 3, w + 3, 4, COLOR_INK, LV_OPA_COVER);
        return;
    }
    oval(pen, ex, ey, w, h, COLOR_INK, LV_OPA_COVER);
    disc(pen, ex + w / 5, ey - h / 5, 3, COLOR_WHITE);
    disc(pen, ex - w / 5, ey + h / 4, 1, COLOR_WHITE);
}

static void draw_face(const pen_t *pen, bobby_face_t face)
{
    lv_opa_t blush = face == BOBBY_FACE_HAPPY || face == BOBBY_FACE_EATING ? LV_OPA_90 : LV_OPA_60;
    oval(pen, -36, 8, 17, 9, COLOR_BLUSH, blush);
    oval(pen, 36, 8, 17, 9, COLOR_BLUSH, blush);
    for (int side = -1; side <= 1; side += 2) {
        int32_t ex = side * 21;
        switch (face) {
        case BOBBY_FACE_HAPPY:
        case BOBBY_FACE_EATING:
            arc(pen, ex, -4, 8, 4, 200, 340, COLOR_INK);
            break;
        case BOBBY_FACE_SLEEPY:
            arc(pen, ex, -12, 8, 4, 20, 160, COLOR_INK);
            break;
        case BOBBY_FACE_WORRIED:
            open_eye(pen, ex, -6, 13, 18);
            line(pen, ex + side * 9, -21, ex - side * 7, -27, 3, COLOR_INK);
            break;
        case BOBBY_FACE_DIZZY:
            arc(pen, ex, -8, 8, 3, 0, 280, COLOR_INK);
            arc(pen, ex, -8, 4, 3, 180, 90, COLOR_INK);
            break;
        default:
            open_eye(pen, ex, -8, 15, 21);
            break;
        }
    }
    switch (face) {
    case BOBBY_FACE_HAPPY:
        disc(pen, 0, 8, 11, COLOR_INK);
        box(pen, -12, -4, 12, 7, 0, COLOR_BODY, 0);
        disc(pen, 0, 14, 5, COLOR_TONGUE);
        break;
    case BOBBY_FACE_WORRIED:
        arc(pen, 0, 20, 7, 3, 215, 325, COLOR_INK);
        break;
    case BOBBY_FACE_DIZZY:
        arc(pen, -4, 12, 4, 3, 180, 360, COLOR_INK);
        arc(pen, 4, 12, 4, 3, 0, 180, COLOR_INK);
        break;
    case BOBBY_FACE_EATING:
        if (s_chomp_open) {
            disc(pen, 0, 12, 9, COLOR_INK);
            disc(pen, 0, 16, 4, COLOR_TONGUE);
            break;
        }
        arc(pen, -5, 8, 5, 3, 0, 180, COLOR_INK);
        arc(pen, 5, 8, 5, 3, 0, 180, COLOR_INK);
        break;
    default:
        arc(pen, -5, 8, 5, 3, 0, 180, COLOR_INK);
        arc(pen, 5, 8, 5, 3, 0, 180, COLOR_INK);
        break;
    }
    if (face == BOBBY_FACE_SLEEPY) {
        glyph(pen, 44, -66, "z", &lv_font_montserrat_20);
        glyph(pen, 56, -84, "Z", &lv_font_montserrat_28);
    }
}

static void draw_envelope(const pen_t *pen)
{
    box(pen, 28, 30, 68, 58, 5, COLOR_PAPER, 2);
    line(pen, 32, 34, 48, 46, 2, COLOR_INK);
    line(pen, 64, 34, 48, 46, 2, COLOR_INK);
    disc(pen, 48, 47, 4, COLOR_TONGUE);
}

void bobby_ui_draw_mascot(lv_layer_t *layer, int32_t x, int32_t y, uint32_t outline, int32_t bob)
{
    bobby_face_t face = shown_face();
    int32_t wiggle = lv_tick_get() < s_wiggle_end ? ((lv_tick_get() / 90) % 2 ? 4 : -4) : 0;
    pen_t pen = {layer, x + wiggle, y + bob / 2};
    draw_body(&pen, outline, bob / 3);
    draw_face(&pen, face);
    if (s_face == BOBBY_FACE_ENVELOPE) {
        draw_envelope(&pen);
    }
}

const char *bobby_ui_caption(void)
{
    if (s_extra[0] != '\0') {
        return s_extra;
    }
    if (s_alert[0] != '\0' && strcmp(s_alert, "ok") != 0) {
        return s_alert;
    }
    return "";
}

static void invalidate(void)
{
    if (s_badge != NULL) {
        lv_obj_invalidate(s_badge);
    }
}

static bool face_blinks(void)
{
    bobby_face_t face = shown_face();
    return face == BOBBY_FACE_IDLE || face == BOBBY_FACE_WORRIED || face == BOBBY_FACE_ENVELOPE;
}

static void on_tick(lv_timer_t *timer)
{
    (void)timer;
    uint32_t now = lv_tick_get();
    if (s_blinking && now >= s_blink_end) {
        s_blinking = false;
        invalidate();
    } else if (!s_blinking && face_blinks() && now >= s_next_blink) {
        s_blinking = true;
        s_blink_end = now + BLINK_MS;
        s_next_blink = now + 2500 + lv_rand(0, 2500);
        invalidate();
    }
    if (s_face == BOBBY_FACE_EATING && now >= s_next_chomp) {
        s_chomp_open = !s_chomp_open;
        s_next_chomp = now + CHOMP_MS;
        invalidate();
    }
    if (s_wiggle_end != 0) {
        if (now >= s_wiggle_end) {
            s_wiggle_end = 0;
        }
        invalidate();
    }
}

static void on_badge_clicked(lv_event_t *event)
{
    lv_obj_t *target = lv_event_get_current_target(event);
    uint8_t zone = BOBBY_ZONE_HEAD;
    if (s_face == BOBBY_FACE_ENVELOPE) {
        zone = BOBBY_ZONE_ENVELOPE;
    } else {
        lv_indev_t *indev = lv_indev_active();
        if (indev != NULL) {
            lv_point_t point;
            lv_area_t area;
            lv_indev_get_point(indev, &point);
            lv_obj_get_coords(target, &area);
            if (point.y > area.y1 + lv_area_get_height(&area) / 2) {
                zone = BOBBY_ZONE_BODY;
            }
        }
    }
    bobby_sensing_emit_touch(zone);
    if (zone == BOBBY_ZONE_ENVELOPE) {
        s_face = BOBBY_FACE_HAPPY;
        s_extra[0] = '\0';
    }
    s_wiggle_end = lv_tick_get() + WIGGLE_MS;
    invalidate();
}

void bobby_ui_attach(lv_obj_t *badge)
{
    s_badge = badge;
    lv_obj_add_flag(badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(badge, on_badge_clicked, LV_EVENT_CLICKED, NULL);
    if (s_timer == NULL) {
        s_next_blink = lv_tick_get() + 1500;
        s_timer = lv_timer_create(on_tick, TICK_MS, NULL);
    }
}

bobby_face_t bobby_ui_face_from_name(const char *name)
{
    if (name == NULL) {
        return BOBBY_FACE_IDLE;
    }
    if (strcmp(name, "happy") == 0 || strcmp(name, "love") == 0 || strcmp(name, "excited") == 0) {
        return BOBBY_FACE_HAPPY;
    }
    if (strcmp(name, "sleepy") == 0) {
        return BOBBY_FACE_SLEEPY;
    }
    if (strcmp(name, "worried") == 0 || strcmp(name, "sad") == 0) {
        return BOBBY_FACE_WORRIED;
    }
    if (strcmp(name, "dizzy") == 0) {
        return BOBBY_FACE_DIZZY;
    }
    if (strcmp(name, "eating") == 0) {
        return BOBBY_FACE_EATING;
    }
    return BOBBY_FACE_IDLE;
}

esp_err_t bobby_ui_init(void)
{
    ESP_LOGI(TAG, "Bobby mascot %s", s_badge != NULL ? "ready" : "waiting for the voice screen");
    return ESP_OK;
}

void bobby_ui_set_face(bobby_face_t face)
{
    if (face < 0 || face >= BOBBY_FACE_COUNT || !bsp_display_lock(2000)) {
        return;
    }
    if (face != s_face) {
        s_face = face;
        s_blinking = false;
        invalidate();
    }
    bsp_display_unlock();
}

void bobby_ui_set_status(const char *alert, const char *pet_time)
{
    if (!bsp_display_lock(2000)) {
        return;
    }
    if (alert != NULL) {
        snprintf(s_alert, sizeof(s_alert), "%s", alert);
    }
    if (pet_time != NULL) {
        snprintf(s_pet_time, sizeof(s_pet_time), "%s", pet_time);
    }
    bsp_display_unlock();
}

void bobby_ui_show(const char *text)
{
    if (!bsp_display_lock(2000)) {
        return;
    }
    snprintf(s_extra, sizeof(s_extra), "%s", text != NULL ? text : "");
    bsp_display_unlock();
}
