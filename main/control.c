#include "control.h"
#include "photo_mgr.h"
#include "ui.h"
#include "dpf_config.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "bsp/esp32_p4_wifi6_touch_lcd_x.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "piframe_slideshow";
static volatile bool s_slideshow_running = true;
static volatile bool s_powering_off = false;

static void show_photo(int direction)
{
    dpf_photo_info_t photo = {0};
    if (photo_mgr_next(direction, &photo)) ui_show_photo(&photo);
    else ui_show_message("Insert a photo SD card or FAT32 USB drive with Photos/");
}

static void slideshow_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(DPF_PHOTO_SLIDE_MS));
        if (s_slideshow_running && !s_powering_off) show_photo(1);
    }
}

void control_start(void)
{
    photo_mgr_init();
    if (photo_mgr_scan() == ESP_OK) show_photo(1);
    else ui_show_message("Simple Photo Frame\\nInsert SD card or USB drive with Photos/");
    if (xTaskCreate(slideshow_task, "piframe_slideshow", 4096, NULL, 3, NULL) != pdPASS)
        ESP_LOGE(TAG, "Could not create slideshow task");
}

void control_handle_ir(uint8_t command) { (void)command; }

void control_power_off(void)
{
    if (s_powering_off) return;
    s_powering_off = true;
    s_slideshow_running = false;
    ESP_LOGI(TAG, "Power-off requested from touch UI");
    bsp_display_backlight_off();
    esp_deep_sleep_start();
}

void control_storage_changed(void)
{
    if (photo_mgr_scan() == ESP_OK && photo_mgr_count() > 0) show_photo(1);
    else ui_show_message("No photos found. Add images to Photos/ on SD card or USB drive");
}
