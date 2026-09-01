#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct {
    int16_t x;
    int16_t y;
    int16_t z;
} imu_vec3_raw_t;

typedef struct {
    imu_vec3_raw_t accel;
    imu_vec3_raw_t gyro;
} imu_raw_data_t;

typedef struct {
    float x;
    float y;
    float z;
} imu_vec3_t;

typedef struct {
    imu_vec3_t accel_g;    // g eller m/s²
    imu_vec3_t gyro_dps;   // grader/s
    imu_vec3_t mag_ut;     // mikrotesla
    bool mag_valid;
} imu_data_t;

esp_err_t imu_init(void);

esp_err_t imu_read_accel_raw(imu_vec3_raw_t *accel);
esp_err_t imu_read_gyro_raw(imu_vec3_raw_t *gyro);
esp_err_t imu_read_accel_gyro_raw(imu_raw_data_t *data);
esp_err_t imu_read_mag_raw(imu_vec3_raw_t *mag);
esp_err_t imu_read_mag_ut(imu_vec3_t *mag_ut);

esp_err_t imu_read_sample(imu_data_t *sample);
esp_err_t imu_calibrate_gyro(uint32_t sample_count);
esp_err_t imu_calibrate_mag(uint32_t duration_ms);
