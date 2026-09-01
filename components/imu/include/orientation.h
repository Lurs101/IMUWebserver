#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "imu.h"

typedef struct {
    float w;
    float x;
    float y;
    float z;
} orientation_quaternion_t;

typedef struct {
    float roll;
    float pitch;
    float yaw;
} orientation_euler_t;

typedef struct {
    orientation_quaternion_t quaternion;
    orientation_euler_t euler;
    int64_t timestamp_us;
    bool mag_valid;
} orientation_snapshot_t;

esp_err_t orientation_init(float sample_rate_hz);
esp_err_t orientation_update(const imu_data_t *sample, float delta_time_s);

orientation_quaternion_t orientation_get_quaternion(void);
orientation_euler_t orientation_get_euler(void);
