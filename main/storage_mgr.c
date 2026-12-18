#include "storage_mgr.h"
#include "dpf_config.h"
#include "photo_mgr.h"
#include "control.h"
#include "bsp/esp32_p4_wifi6_touch_lcd_x.h"
#include "usb/usb_host.h"
#include "usb/msc_host.h"
#include "usb/msc_host_vfs.h"
#include "esp_vfs_fat.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <sys/stat.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "storage_mgr";
static QueueHandle_t s_usb_queue;
static volatile bool s_usb_ready = false;
static bool s_sd_ready = false;
static msc_host_device_handle_t s_msc_device;
static msc_host_vfs_handle_t s_vfs_handle;

typedef struct {
    int connected;
    uint8_t address;
    msc_host_device_handle_t handle;
} usb_message_t;

static void msc_event_cb(const msc_host_event_t *event, void *arg)
{
    (void)arg;
    if (!s_usb_queue || !event) return;
    usb_message_t msg = {0};
    if (event->event == MSC_DEVICE_CONNECTED) {
        msg.connected = 1;
        msg.address = event->device.address;
        xQueueSend(s_usb_queue, &msg, 0);
    } else if (event->event == MSC_DEVICE_DISCONNECTED) {
        msg.connected = 0;
        msg.handle = event->device.handle;
        xQueueSend(s_usb_queue, &msg, 0);
    }
}

static void usb_worker(void *arg)
{
    (void)arg;
    for (;;) {
        usb_message_t msg;
        if (xQueueReceive(s_usb_queue, &msg, portMAX_DELAY) != pdTRUE) continue;

        if (msg.connected) {
            if (s_msc_device) continue; /* This firmware supports one USB flash drive. */
            esp_err_t err = msc_host_install_device(msg.address, &s_msc_device);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "MSC install failed: %s", esp_err_to_name(err));
                s_msc_device = NULL;
                continue;
            }
            const esp_vfs_fat_mount_config_t mount_cfg = {
                .format_if_mount_failed = false,
                .max_files = 8,
                .allocation_unit_size = 16 * 1024,
            };
            err = msc_host_vfs_register(s_msc_device, "/usb0", &mount_cfg, &s_vfs_handle);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "USB VFS mount failed: %s", esp_err_to_name(err));
                msc_host_uninstall_device(s_msc_device);
                s_msc_device = NULL;
                s_vfs_handle = NULL;
                continue;
            }
            s_usb_ready = true;
            ESP_LOGI(TAG, "USB mass-storage mounted at /usb0");
            control_storage_changed();
        } else {
            if (s_msc_device && (!msg.handle || msg.handle == s_msc_device)) {
                if (s_vfs_handle) msc_host_vfs_unregister(s_vfs_handle);
                msc_host_uninstall_device(s_msc_device);
                s_vfs_handle = NULL;
                s_msc_device = NULL;
                s_usb_ready = false;
                ESP_LOGW(TAG, "USB storage disconnected");
                control_storage_changed();
            }
        }
    }
}

static bool is_dir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

esp_err_t storage_mgr_init(void)
{
    esp_err_t sd_err = bsp_sdcard_mount();
    if (sd_err == ESP_OK) {
        s_sd_ready = true;
        ESP_LOGI(TAG, "microSD mounted at %s", BSP_SD_MOUNT_POINT);
    } else {
        ESP_LOGW(TAG, "microSD not mounted: %s", esp_err_to_name(sd_err));
    }

    s_usb_queue = xQueueCreate(6, sizeof(usb_message_t));
    if (!s_usb_queue) return ESP_ERR_NO_MEM;
    if (xTaskCreate(usb_worker, "dpf_usb_worker", 4096, NULL, 5, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    /* BSP starts the USB Host Library event pump. USB-C OTG needs a USB-C OTG-to-A adapter. */
    esp_err_t err = bsp_usb_host_start(BSP_USB_HOST_POWER_MODE_USB_DEV, false);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "USB host start failed: %s", esp_err_to_name(err));
        return err;
    }

    const msc_host_driver_config_t msc_cfg = {
        .create_backround_task = true,
        .task_priority = 5,
        .stack_size = 4096,
        .callback = msc_event_cb,
    };
    err = msc_host_install(&msc_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "MSC host driver install failed: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "USB host ready; insert a FAT16/FAT32 flash drive");
    return ESP_OK;
}

bool storage_mgr_usb_ready(void) { return s_usb_ready; }
bool storage_mgr_sd_ready(void) { return s_sd_ready; }

bool storage_mgr_photo_root(char *out, size_t out_size)
{
    if (!out || out_size == 0) return false;
    const char *bases[] = { "/usb0", BSP_SD_MOUNT_POINT };
    const bool ready[] = { s_usb_ready, s_sd_ready };
    for (int i = 0; i < 2; ++i) {
        if (!ready[i]) continue;
        char p[DPF_MAX_PATH];
        snprintf(p, sizeof(p), "%s/Photos", bases[i]);
        if (is_dir(p)) { strlcpy(out, p, out_size); return true; }
        snprintf(p, sizeof(p), "%s/DCIM", bases[i]);
        if (is_dir(p)) { strlcpy(out, p, out_size); return true; }
        if (is_dir(bases[i])) { strlcpy(out, bases[i], out_size); return true; }
    }
    return false;
}

bool storage_mgr_music_root(char *out, size_t out_size)
{
    if (!out || out_size == 0) return false;
    const char *bases[] = { "/usb0", BSP_SD_MOUNT_POINT };
    const bool ready[] = { s_usb_ready, s_sd_ready };
    for (int i = 0; i < 2; ++i) {
        if (!ready[i]) continue;
        char p[DPF_MAX_PATH];
        snprintf(p, sizeof(p), "%s/Music", bases[i]);
        if (is_dir(p)) { strlcpy(out, p, out_size); return true; }
    }
    return false;
}
