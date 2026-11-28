#include "bobby_ui.h"

#include <stdio.h>
#include <string.h>

#include "bobby_events.h"
#include "bobby_sensing.h"
#include "bsp/display.h"
#include "esp_log.h"
#include "lvgl.h"

#define GRID_SIZE 16
#define CELL_SIZE 24
#define FACE_BG 0x0E1420

static const char *TAG = "BOBBY_UI";

static const char *const kFaceText[BOBBY_FACE_COUNT] = {
    "BOBBY", "BOBBY HAPPY", "BOBBY SLEEPY", "BOBBY WORRIED",
    "BOBBY DIZZY", "BOBBY EATING", "BOBBY MESSAGE"
};

typedef enum {
    PIX_NONE = 0,
    PIX_OUTLINE,
    PIX_BODY,
    PIX_WHITE,
    PIX_BLACK,
    PIX_PINK,
    PIX_PURPLE,
    PIX_RED,
    PIX_COUNT
} pixel_t;

static lv_color_t kPalette[PIX_COUNT];

static void init_palette(void)
{
    kPalette[PIX_NONE] = lv_color_hex(FACE_BG);
    kPalette[PIX_OUTLINE] = lv_color_hex(0x2B1B16);
    kPalette[PIX_BODY] = lv_color_hex(0xFFD6A5);
    kPalette[PIX_WHITE] = lv_color_hex(0xFFFFFF);
    kPalette[PIX_BLACK] = lv_color_hex(0x1A1614);
    kPalette[PIX_PINK] = lv_color_hex(0xF47C8E);
    kPalette[PIX_PURPLE] = lv_color_hex(0x7C5CC4);
    kPalette[PIX_RED] = lv_color_hex(0xE35B5B);
}

LV_DRAW_BUF_DEFINE_STATIC(s_face_buf, GRID_SIZE, GRID_SIZE, LV_COLOR_FORMAT_RGB565);

static lv_obj_t *s_label;
static lv_obj_t *s_grid_obj;
static lv_obj_t *s_canvas;
static uint8_t s_grid[GRID_SIZE][GRID_SIZE];
static bobby_face_t s_face = BOBBY_FACE_IDLE;
static char s_alert[32] = "ok";
static char s_pet_time[16] = "";
static char s_extra[64] = "";

static void put(int x, int y, pixel_t pixel)
{
    if (x >= 0 && x < GRID_SIZE && y >= 0 && y < GRID_SIZE) {
        s_grid[y][x] = (uint8_t)pixel;
    }
}

static void fill(int x0, int y0, int x1, int y1, pixel_t pixel)
{
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            put(x, y, pixel);
        }
    }
}

static void draw_base(void)
{
    fill(3, 3, 12, 12, PIX_OUTLINE);
    fill(4, 4, 11, 11, PIX_BODY);
    fill(5, 1, 6, 3, PIX_OUTLINE);
    fill(9, 1, 10, 3, PIX_OUTLINE);
    fill(5, 2, 6, 2, PIX_BODY);
    fill(9, 2, 10, 2, PIX_BODY);
    put(4, 9, PIX_PINK);
    put(11, 9, PIX_PINK);
}

static void eyes_open(void)
{
    fill(5, 6, 6, 7, PIX_WHITE);
    put(6, 7, PIX_BLACK);
    fill(9, 6, 10, 7, PIX_WHITE);
    put(10, 7, PIX_BLACK);
}

static void eyes_happy(void)
{
    put(5, 7, PIX_BLACK);
    put(6, 6, PIX_BLACK);
    put(9, 6, PIX_BLACK);
    put(10, 7, PIX_BLACK);
}

static void eyes_sleepy(void)
{
    fill(5, 7, 6, 7, PIX_BLACK);
    fill(9, 7, 10, 7, PIX_BLACK);
    fill(4, 0, 7, 1, PIX_PURPLE);
    put(8, 2, PIX_WHITE);
}

static void eyes_worried(void)
{
    fill(5, 5, 6, 5, PIX_BLACK);
    put(6, 6, PIX_BLACK);
    fill(9, 5, 10, 5, PIX_BLACK);
    put(9, 6, PIX_BLACK);
}

static void eyes_dizzy(void)
{
    put(5, 6, PIX_BLACK);
    put(6, 7, PIX_BLACK);
    put(6, 6, PIX_BLACK);
    put(5, 7, PIX_BLACK);
    put(9, 6, PIX_BLACK);
    put(10, 7, PIX_BLACK);
    put(10, 6, PIX_BLACK);
    put(9, 7, PIX_BLACK);
}

static void build_face(void)
{
    memset(s_grid, 0, sizeof(s_grid));
    draw_base();
    switch (s_face) {
    case BOBBY_FACE_IDLE:
        eyes_open();
        fill(7, 9, 8, 9, PIX_OUTLINE);
        break;
    case BOBBY_FACE_HAPPY:
        eyes_happy();
        fill(6, 9, 9, 9, PIX_OUTLINE);
        put(5, 8, PIX_OUTLINE);
        put(10, 8, PIX_OUTLINE);
        break;
    case BOBBY_FACE_SLEEPY:
        eyes_sleepy();
        put(7, 10, PIX_OUTLINE);
        put(8, 10, PIX_OUTLINE);
        break;
    case BOBBY_FACE_WORRIED:
        eyes_worried();
        fill(7, 10, 8, 10, PIX_OUTLINE);
        put(6, 9, PIX_OUTLINE);
        put(9, 9, PIX_OUTLINE);
        break;
    case BOBBY_FACE_DIZZY:
        eyes_dizzy();
        put(6, 9, PIX_OUTLINE);
        put(7, 10, PIX_OUTLINE);
        put(8, 9, PIX_OUTLINE);
        put(9, 10, PIX_OUTLINE);
        break;
    case BOBBY_FACE_EATING:
        eyes_open();
        fill(6, 9, 9, 10, PIX_OUTLINE);
        fill(7, 9, 8, 9, PIX_WHITE);
        put(7, 10, PIX_RED);
        put(8, 10, PIX_RED);
        break;
    case BOBBY_FACE_ENVELOPE:
        eyes_open();
        fill(7, 9, 8, 9, PIX_OUTLINE);
        fill(4, 11, 11, 14, PIX_OUTLINE);
        fill(5, 12, 10, 13, PIX_WHITE);
        put(5, 12, PIX_OUTLINE);
        put(10, 12, PIX_OUTLINE);
        put(6, 12, PIX_OUTLINE);
        put(9, 12, PIX_OUTLINE);
        put(7, 13, PIX_OUTLINE);
        put(8, 13, PIX_OUTLINE);
        break;
    default:
        eyes_open();
        break;
    }
}

static void paint_grid(void)
{
    for (int y = 0; y < GRID_SIZE; y++) {
        for (int x = 0; x < GRID_SIZE; x++) {
            lv_canvas_set_px(s_canvas, x, y, kPalette[s_grid[y][x]], LV_OPA_COVER);
        }
    }
    lv_obj_invalidate(s_canvas);
}

static void render(void)
{
    build_face();
    paint_grid();
    lv_label_set_text_fmt(s_label, "%s\n%s %s\n%s", kFaceText[s_face], s_alert, s_pet_time, s_extra);
}

static void refresh(void)
{
    if (s_grid_obj == NULL || s_label == NULL) {
        return;
    }
    if (!bsp_display_lock(2000)) {
        return;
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
        if (point.y > area.y1 + lv_area_get_height(&area) / 2) {
            zone = BOBBY_ZONE_BODY;
        }
    }
    bobby_sensing_emit_touch(zone);
    if (zone == BOBBY_ZONE_ENVELOPE) {
        s_face = BOBBY_FACE_HAPPY;
        s_extra[0] = '\0';
        render();
    }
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

esp_err_t bobby_ui_init(void)
{
    if (s_label != NULL) {
        return ESP_OK;
    }
    if (!bsp_display_lock(2000)) {
        return ESP_ERR_TIMEOUT;
    }
    lv_mem_monitor_t mem;
    lv_mem_monitor(&mem);
    ESP_LOGI(TAG, "LVGL heap before Bobby UI: free=%u biggest=%u", (unsigned)mem.free_size,
             (unsigned)mem.free_biggest_size);
    init_palette();
    lv_obj_t *screen = lv_screen_active();
    s_grid_obj = lv_obj_create(screen);
    lv_obj_set_size(s_grid_obj, GRID_SIZE * CELL_SIZE, GRID_SIZE * CELL_SIZE);
    lv_obj_align(s_grid_obj, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_set_style_pad_all(s_grid_obj, 0, 0);
    lv_obj_set_style_border_width(s_grid_obj, 0, 0);
    lv_obj_set_style_bg_color(s_grid_obj, lv_color_hex(FACE_BG), 0);
    lv_obj_remove_flag(s_grid_obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_grid_obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_grid_obj, on_face_clicked, LV_EVENT_CLICKED, NULL);
    LV_DRAW_BUF_INIT_STATIC(s_face_buf);
    s_canvas = lv_canvas_create(s_grid_obj);
    lv_canvas_set_draw_buf(s_canvas, &s_face_buf);
    lv_obj_set_size(s_canvas, GRID_SIZE * CELL_SIZE, GRID_SIZE * CELL_SIZE);
    lv_image_set_inner_align(s_canvas, LV_IMAGE_ALIGN_STRETCH);
    lv_image_set_antialias(s_canvas, false);
    lv_obj_center(s_canvas);
    lv_obj_remove_flag(s_canvas, LV_OBJ_FLAG_CLICKABLE);
    s_label = lv_label_create(screen);
    lv_obj_set_size(s_label, 440, 90);
    lv_obj_align(s_label, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_style_text_align(s_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(s_label, &lv_font_montserrat_20, 0);
    lv_label_set_text(s_label, "BOBBY");
    lv_mem_monitor(&mem);
    ESP_LOGI(TAG, "LVGL heap after Bobby UI: free=%u", (unsigned)mem.free_size);
    bsp_display_unlock();
    refresh();
    ESP_LOGI(TAG, "Bobby pixel UI ready");
    return ESP_OK;
}

void bobby_ui_set_face(bobby_face_t face)
{
    if (face < 0 || face >= BOBBY_FACE_COUNT) {
        return;
    }
    s_face = face;
    refresh();
}

void bobby_ui_set_status(const char *alert, const char *pet_time)
{
    if (alert != NULL) {
        snprintf(s_alert, sizeof(s_alert), "%s", alert);
    }
    if (pet_time != NULL) {
        snprintf(s_pet_time, sizeof(s_pet_time), "%s", pet_time);
    }
    refresh();
}

void bobby_ui_show(const char *text)
{
    if (text != NULL) {
        snprintf(s_extra, sizeof(s_extra), "%s", text);
    } else {
        s_extra[0] = '\0';
    }
    refresh();
}
