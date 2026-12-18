#include "ui.h"
#include "lv_fs_storage.h"
#include "storage_mgr.h"
#include "control.h"
#include "bsp/esp32_p4_wifi6_touch_lcd_x.h"
#include "esp_lv_decoder.h"
#include "esp_log.h"
#include "esp_err.h"
#include "nvs_flash.h"
#include <stdlib.h>

static const char *TAG = "piframe_simple";
static esp_lv_decoder_handle_t s_decoder;

static void init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

void app_main(void)
{
    ESP_LOGI(TAG, "Simple USB Photo Frame booting");
    init_nvs();

    bsp_display_cfg_t display_cfg = {
        .lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG(),
        .rotation = ESP_LV_ADAPTER_ROTATE_90,
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL,
        .touch_flags = { .swap_xy = 0, .mirror_x = 0, .mirror_y = 0 },
    };
    lv_display_t *display = bsp_display_start_with_config(&display_cfg);
    if (!display) {
        ESP_LOGE(TAG, "Waveshare display initialization failed");
        abort();
    }
    bsp_display_backlight_on();

    ESP_ERROR_CHECK(esp_lv_decoder_init(&s_decoder));
    lv_fs_storage_register();
    ui_init();

    esp_err_t storage_err = storage_mgr_init();
    if (storage_err != ESP_OK) {
        ESP_LOGW(TAG, "Storage startup: %s", esp_err_to_name(storage_err));
    }
    control_start();
    ESP_LOGI(TAG, "Ready: photos may be read directly from microSD or FAT32 USB storage");
}
