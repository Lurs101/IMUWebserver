#pragma once

#include "esp_err.h"

typedef enum {
    WIFI_MANAGER_MODE_NONE,
    WIFI_MANAGER_MODE_STA,
    WIFI_MANAGER_MODE_AP,
} wifi_manager_mode_t;

esp_err_t wifi_manager_start(void);
wifi_manager_mode_t wifi_manager_get_mode(void);
