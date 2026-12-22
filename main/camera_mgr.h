#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "lvgl.h"
esp_err_t camera_mgr_init(void);
bool camera_mgr_available(void);
esp_err_t camera_mgr_start(lv_obj_t *image);
void camera_mgr_stop(void);
