#pragma once

#include "esp_err.h"
#include "orientation.h"

esp_err_t imu_task_start(void);
esp_err_t imu_task_get_latest_orientation(orientation_snapshot_t *snapshot);
