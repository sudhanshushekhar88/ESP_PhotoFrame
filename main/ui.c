#include "ui.h"
#include "dpf_config.h"
#include "control.h"
#include "bsp/esp32_p4_wifi6_touch_lcd_x.h"
#include "lvgl.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "dpf_ui";
static lv_obj_t *s_image[2];
static char s_image_path[2][DPF_MAX_PATH + 4];
static int s_current_image = -1;
static lv_obj_t *s_weather_panel, *s_weather_icon, *s_city_label, *s_temp_label, *s_weather_label;
static lv_obj_t *s_meta_panel, *s_photo_name, *s_photo_location, *s_photo_date, *s_status_label;
static lv_obj_t *s_footer_panel, *s_owner_label, *s_owner_url_label, *s_hw_label, *s_clock_label;
static lv_obj_t *s_power_button;
static lv_obj_t *s_fan_panel, *s_fan_label;
static lv_obj_t *s_message_label;

static void style_panel(lv_obj_t *obj)
{
    lv_obj_remove_style_all(obj);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x080B10), 0);
    lv_obj_set_style_bg_opa(obj, 170, 0);
    lv_obj_set_style_radius(obj, 14, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(0x526171), 0);
    lv_obj_set_style_border_opa(obj, 70, 0);
    lv_obj_set_style_pad_all(obj, 12, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
}

static void style_label(lv_obj_t *label, uint32_t color, int font_size)
{
    const lv_font_t *font = &lv_font_montserrat_16;
    if (font_size >= 26) font = &lv_font_montserrat_26;
    else if (font_size >= 24) font = &lv_font_montserrat_24;
    else if (font_size >= 18) font = &lv_font_montserrat_18;
    else if (font_size <= 12) font = &lv_font_montserrat_12;
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_opa(label, LV_OPA_COVER, 0);
}

static lv_obj_t *shape(lv_obj_t *parent, int x, int y, int w, int h,
                       uint32_t color, int radius)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static void weather_icon_draw(int code)
{
    if (!s_weather_icon) return;
    lv_obj_clean(s_weather_icon);
    bool sunny = (code <= 1);
    bool partly = (code == 2);
    bool fog = (code == 45 || code == 48);
    bool rain = (code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code >= 95;
    bool snow = (code >= 71 && code <= 77) || (code >= 85 && code <= 86);

    if (sunny || partly) {
        shape(s_weather_icon, 16, 8, 20, 20, 0xFFC85A, 10);
        shape(s_weather_icon, 23, 0, 6, 6, 0xFFC85A, 3);
        shape(s_weather_icon, 23, 30, 6, 6, 0xFFC85A, 3);
        shape(s_weather_icon, 7, 15, 6, 6, 0xFFC85A, 3);
        shape(s_weather_icon, 39, 15, 6, 6, 0xFFC85A, 3);
    }
    if (!sunny || partly) {
        uint32_t cloud = 0xE5EDF5;
        shape(s_weather_icon, 7, 24, 42, 13, cloud, 7);
        shape(s_weather_icon, 12, 16, 20, 20, cloud, 10);
        shape(s_weather_icon, 25, 12, 22, 24, cloud, 11);
    }
    if (rain) {
        shape(s_weather_icon, 15, 34, 3, 9, 0x60B8FF, 2);
        shape(s_weather_icon, 27, 34, 3, 9, 0x60B8FF, 2);
        shape(s_weather_icon, 39, 34, 3, 9, 0x60B8FF, 2);
    }
    if (snow) {
        shape(s_weather_icon, 15, 35, 5, 5, 0xB8E7FF, 3);
        shape(s_weather_icon, 29, 35, 5, 5, 0xB8E7FF, 3);
        shape(s_weather_icon, 40, 35, 5, 5, 0xB8E7FF, 3);
    }
    if (fog) {
        shape(s_weather_icon, 5, 16, 43, 3, 0xC3CCD5, 2);
        shape(s_weather_icon, 10, 25, 38, 3, 0xC3CCD5, 2);
        shape(s_weather_icon, 2, 34, 39, 3, 0xC3CCD5, 2);
    }
}

static void opa_anim_cb(void *obj, int32_t value)
{
    lv_obj_set_style_opa((lv_obj_t *)obj, (lv_opa_t)value, 0);
}

static void bring_overlays_front(void)
{
    if (s_fan_panel) lv_obj_move_to_index(s_fan_panel, -1);
    if (s_weather_panel) lv_obj_move_to_index(s_weather_panel, -1);
    if (s_meta_panel) lv_obj_move_to_index(s_meta_panel, -1);
    if (s_footer_panel) lv_obj_move_to_index(s_footer_panel, -1);
}

static void power_button_event_cb(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) control_power_off();
}

void ui_init(void)
{
    bsp_display_lock(portMAX_DELAY);
    lv_obj_t *screen = lv_screen_active();
    int width = lv_obj_get_width(screen);
    int height = lv_obj_get_height(screen);
    if (width < height) { int t = width; width = height; height = t; }
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    for (int i = 0; i < 2; ++i) {
        s_image[i] = lv_image_create(screen);
        lv_obj_set_size(s_image[i], width, height);
        lv_obj_align(s_image[i], LV_ALIGN_CENTER, 0, 0);
        lv_image_set_inner_align(s_image[i], LV_IMAGE_ALIGN_COVER);
        lv_obj_set_style_bg_color(s_image[i], lv_color_black(), 0);
        lv_obj_set_style_bg_opa(s_image[i], LV_OPA_COVER, 0);
        lv_obj_set_style_opa(s_image[i], i == 0 ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }

    s_fan_panel = lv_obj_create(screen);
    style_panel(s_fan_panel);
    lv_obj_set_size(s_fan_panel, 180, 42);
    lv_obj_align(s_fan_panel, LV_ALIGN_TOP_LEFT, 18, 18);
    s_fan_label = lv_label_create(s_fan_panel);
    lv_label_set_text(s_fan_label, "FAN  --");
    style_label(s_fan_label, 0xE5EDF5, 16);
    lv_obj_align(s_fan_label, LV_ALIGN_CENTER, 0, 0);

    s_weather_panel = lv_obj_create(screen);
    style_panel(s_weather_panel);
    lv_obj_set_size(s_weather_panel, 300, 100);
    lv_obj_align(s_weather_panel, LV_ALIGN_TOP_RIGHT, -18, 18);
    s_weather_icon = lv_obj_create(s_weather_panel);
    lv_obj_remove_style_all(s_weather_icon);
    lv_obj_set_size(s_weather_icon, 54, 48);
    lv_obj_align(s_weather_icon, LV_ALIGN_LEFT_MID, 0, 0);
    s_city_label = lv_label_create(s_weather_panel);
    style_label(s_city_label, 0xF7FAFC, 18);
    lv_obj_set_width(s_city_label, 210);
    lv_label_set_long_mode(s_city_label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(s_city_label, LV_ALIGN_TOP_LEFT, 68, 0);
    s_temp_label = lv_label_create(s_weather_panel);
    style_label(s_temp_label, 0xFFFFFF, 26);
    lv_obj_align(s_temp_label, LV_ALIGN_TOP_LEFT, 68, 25);
    s_weather_label = lv_label_create(s_weather_panel);
    style_label(s_weather_label, 0xB8C4D0, 14);
    lv_obj_align(s_weather_label, LV_ALIGN_TOP_LEFT, 68, 62);
    weather_icon_draw(0);

    s_meta_panel = lv_obj_create(screen);
    style_panel(s_meta_panel);
    lv_obj_set_size(s_meta_panel, 520, 116);
    lv_obj_align(s_meta_panel, LV_ALIGN_BOTTOM_LEFT, 18, -18);
    s_photo_name = lv_label_create(s_meta_panel);
    style_label(s_photo_name, 0xFFFFFF, 16);
    lv_obj_set_width(s_photo_name, 490);
    lv_label_set_long_mode(s_photo_name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(s_photo_name, LV_ALIGN_TOP_LEFT, 0, 0);
    s_photo_location = lv_label_create(s_meta_panel);
    style_label(s_photo_location, 0xD8E0E8, 14);
    lv_obj_set_width(s_photo_location, 490);
    lv_label_set_long_mode(s_photo_location, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(s_photo_location, LV_ALIGN_TOP_LEFT, 0, 30);
    s_photo_date = lv_label_create(s_meta_panel);
    style_label(s_photo_date, 0xB8C4D0, 12);
    lv_obj_set_width(s_photo_date, 490);
    lv_obj_align(s_photo_date, LV_ALIGN_TOP_LEFT, 0, 56);
    s_status_label = lv_label_create(s_meta_panel);
    style_label(s_status_label, 0xA8D7FF, 12);
    lv_obj_align(s_status_label, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    lv_label_set_text(s_status_label, "SLIDESHOW  •  MUSIC READY");

    s_footer_panel = lv_obj_create(screen);
    style_panel(s_footer_panel);
    lv_obj_set_size(s_footer_panel, 430, 122);
    lv_obj_align(s_footer_panel, LV_ALIGN_BOTTOM_RIGHT, -18, -18);
    s_owner_label = lv_label_create(s_footer_panel);
    style_label(s_owner_label, 0xFFFFFF, 15);
    lv_label_set_text_fmt(s_owner_label, "© %s", DPF_OWNER_NAME);
    lv_obj_align(s_owner_label, LV_ALIGN_TOP_LEFT, 0, 0);
    s_owner_url_label = lv_label_create(s_footer_panel);
    style_label(s_owner_url_label, 0xA8D7FF, 11);
    lv_label_set_text(s_owner_url_label, DPF_OWNER_URL);
    lv_obj_align(s_owner_url_label, LV_ALIGN_TOP_LEFT, 0, 22);
    s_hw_label = lv_label_create(s_footer_panel);
    style_label(s_hw_label, 0xB8C4D0, 11);
    lv_label_set_text(s_hw_label, "Hardware documentation: " DPF_HARDWARE_URL);
    lv_obj_set_width(s_hw_label, 395);
    lv_label_set_long_mode(s_hw_label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(s_hw_label, LV_ALIGN_TOP_LEFT, 0, 43);
    s_clock_label = lv_label_create(s_footer_panel);
    style_label(s_clock_label, 0xE5EDF5, 15);
    lv_label_set_text(s_clock_label, "--:--");
    lv_obj_align(s_clock_label, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

    s_power_button = lv_button_create(screen);
    lv_obj_set_size(s_power_button, 148, 64);
    lv_obj_align(s_power_button, LV_ALIGN_BOTTOM_RIGHT, -18, -18);
    lv_obj_set_style_bg_color(s_power_button, lv_color_hex(0xB83B4B), 0);
    lv_obj_set_style_bg_color(s_power_button, lv_color_hex(0xD95668), LV_STATE_PRESSED);
    lv_obj_set_style_radius(s_power_button, 14, 0);
    lv_obj_set_style_border_width(s_power_button, 1, 0);
    lv_obj_set_style_border_color(s_power_button, lv_color_hex(0xFF9AA6), 0);
    lv_obj_add_event_cb(s_power_button, power_button_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *power_label = lv_label_create(s_power_button);
    lv_label_set_text(power_label, "POWER OFF");
    style_label(power_label, 0xFFFFFF, 16);
    lv_obj_center(power_label);

    bring_overlays_front();
    bsp_display_unlock();
    ESP_LOGI(TAG, "UI ready: %dx%d logical pixels", width, height);
}

void ui_show_photo(const dpf_photo_info_t *photo)
{
    if (!photo || !photo->path[0]) return;
    bsp_display_lock(portMAX_DELAY);
    int target = (s_current_image == 0) ? 1 : 0;
    lv_obj_t *next = s_image[target];
    lv_obj_t *old = (s_current_image >= 0) ? s_image[s_current_image] : NULL;

    lv_anim_delete(next, NULL);
    snprintf(s_image_path[target], sizeof(s_image_path[target]), "S:%s", photo->path);
    lv_image_set_src(next, s_image_path[target]);
    lv_obj_set_style_opa(next, LV_OPA_TRANSP, 0);
    lv_obj_move_to_index(next, -1);
    bring_overlays_front();

    lv_anim_t fade_in;
    lv_anim_init(&fade_in);
    lv_anim_set_var(&fade_in, next);
    lv_anim_set_values(&fade_in, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_duration(&fade_in, 650);
    lv_anim_set_exec_cb(&fade_in, opa_anim_cb);
    lv_anim_start(&fade_in);

    if (old) {
        lv_anim_delete(old, NULL);
        lv_anim_t fade_out;
        lv_anim_init(&fade_out);
        lv_anim_set_var(&fade_out, old);
        lv_anim_set_values(&fade_out, LV_OPA_COVER, LV_OPA_TRANSP);
        lv_anim_set_duration(&fade_out, 650);
        lv_anim_set_exec_cb(&fade_out, opa_anim_cb);
        lv_anim_start(&fade_out);
    }
    s_current_image = target;

    if (s_message_label) { lv_obj_delete(s_message_label); s_message_label = NULL; }
    lv_label_set_text_fmt(s_photo_name, "%s", photo->filename);
    lv_label_set_text_fmt(s_photo_location, "Location: %s", photo->location);
    lv_label_set_text_fmt(s_photo_date, "Captured: %s", photo->captured);
    bsp_display_unlock();
}

void ui_show_message(const char *message)
{
    bsp_display_lock(portMAX_DELAY);
    lv_obj_t *screen = lv_screen_active();
    if (!s_message_label) s_message_label = lv_label_create(screen);
    lv_obj_set_style_text_color(s_message_label, lv_color_white(), 0);
    lv_obj_set_style_text_align(s_message_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_message_label, message ? message : "No media");
    lv_obj_set_width(s_message_label, 600);
    lv_label_set_long_mode(s_message_label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_align(s_message_label, LV_ALIGN_CENTER, 0, 0);
    bring_overlays_front();
    bsp_display_unlock();
}

void ui_set_weather(const char *city, const char *region, float temperature_c,
                    int weather_code, const char *description, bool valid)
{
    bsp_display_lock(portMAX_DELAY);
    char place[128];
    if (region && region[0]) snprintf(place, sizeof(place), "%s, %s", city ? city : "", region);
    else strlcpy(place, city ? city : "Weather", sizeof(place));
    lv_label_set_text(s_city_label, place);
    if (valid) lv_label_set_text_fmt(s_temp_label, "%.1f°C", temperature_c);
    else lv_label_set_text(s_temp_label, "--°C");
    lv_label_set_text(s_weather_label, description ? description : "Weather");
    weather_icon_draw(weather_code);
    bring_overlays_front();
    bsp_display_unlock();
}

void ui_set_clock(const char *clock_text)
{
    if (!clock_text) return;
    bsp_display_lock(portMAX_DELAY);
    lv_label_set_text(s_clock_label, clock_text);
    bsp_display_unlock();
}

void ui_set_playback_state(bool playing, bool slideshow_running)
{
    bsp_display_lock(portMAX_DELAY);
    lv_label_set_text_fmt(s_status_label, "%s  •  MUSIC %s",
                          slideshow_running ? "SLIDESHOW PLAY" : "SLIDESHOW PAUSE",
                          playing ? "PLAYING" : "PAUSED");
    bsp_display_unlock();
}

void ui_set_fan_state(bool running, float temperature_c, bool sensor_valid)
{
    bsp_display_lock(portMAX_DELAY);
    if (sensor_valid) lv_label_set_text_fmt(s_fan_label, "FAN %s  %.1f°C", running ? "ON" : "OFF", temperature_c);
    else lv_label_set_text(s_fan_label, "FAN SAFE ON");
    bsp_display_unlock();
}
