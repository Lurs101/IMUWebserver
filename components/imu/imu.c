#include "imu.h"

#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "i2c_bus.h"


#define ICM20948_ADDRESS     0x69
#define WHO_AM_I_REGISTER   0x00
#define WHO_AM_I_EXPECTED   0xEA

#define REG_BANK_SEL       0x7F
#define PWR_MGMT_1         0x06
#define GYRO_CONFIG_1  0x01  // i bank 2
#define ACCEL_CONFIG   0x14  // i bank 2

#define ACCEL_XOUT_H 0x2D
#define GYRO_XOUT_H 0x33

#define ACCEL_SCALE_FACTOR 16384.0f
#define GYRO_SCALE_FACTOR 131.0f  
#define MAG_SCALE_FACTOR 0.15f

static i2c_master_dev_handle_t imu_handle = NULL;
static imu_vec3_t gyro_bias_raw = {0};
static imu_vec3_t mag_bias_raw = {0};
static imu_vec3_t mag_scale = {1.0f, 1.0f, 1.0f};

#define INT_PIN_CFG          0x0F
#define BYPASS_ENABLE       0x02

#define AK09916_ADDRESS      0x0C
#define AK09916_WIA2         0x01
#define AK09916_EXPECTED_ID  0x09

#define AK09916_ST1          0x10
#define AK09916_CNTL2        0x31
#define AK09916_MODE_100_HZ  0x08

static i2c_master_dev_handle_t mag_handle = NULL;

esp_err_t imu_init(void) {

    esp_err_t result = i2c_bus_probe(ICM20948_ADDRESS);

    if (result != ESP_OK) {
        printf("Fant ikke ICM-20948 på 0x69\n");
        return result;
    }

    printf("ICM-20948 funnet på 0x69\n");
    result = i2c_bus_add_device(ICM20948_ADDRESS, &imu_handle);
    
    if (result != ESP_OK) {
        return result;
    }   
        
    uint8_t who_am_i = 0;

    result = i2c_bus_read_register(
            imu_handle,
            WHO_AM_I_REGISTER,
            &who_am_i
        );

    if (result != ESP_OK) {
        return result;
    }   
        
    printf("WHO_AM_I: 0x%02X\n", (unsigned int)who_am_i);

    if (who_am_i == WHO_AM_I_EXPECTED) {
        printf("ICM-20948 bekreftet!\n");
    } else {
        printf("Uventet WHO_AM_I-verdi\n");
        return ESP_ERR_INVALID_RESPONSE;
    }

    result = i2c_bus_write_register(
    imu_handle,
    REG_BANK_SEL,
    0x00
    );

    if (result != ESP_OK) {
        return result;
    }

    result = i2c_bus_write_register(
        imu_handle,
        PWR_MGMT_1,
        0x01
    );

    if (result != ESP_OK) {
        return result;
    }

    // Velg bank 2
    result = i2c_bus_write_register(imu_handle, REG_BANK_SEL, 0x20);

    if (result != ESP_OK) {
        return result;
    }
    // ±250 dps, DLPF aktivert
    result = i2c_bus_write_register(imu_handle, GYRO_CONFIG_1, 0x01);
    if (result != ESP_OK) {
        return result;
    }
    // ±2 g, DLPF aktivert
    result = i2c_bus_write_register(imu_handle, ACCEL_CONFIG, 0x01);
    if (result != ESP_OK) {
        return result;
    }
    // Tilbake til bank 0 for måledata
    result = i2c_bus_write_register(imu_handle, REG_BANK_SEL, 0x00);
    if (result != ESP_OK) {
        return result;
    }

    result = i2c_bus_write_register(
        imu_handle,
        INT_PIN_CFG,
        BYPASS_ENABLE
        );

    if (result != ESP_OK) {
        return result;
    }

    result = i2c_bus_add_device(
        AK09916_ADDRESS,
        &mag_handle
    );

    if (result != ESP_OK) {
        return result;
    }

    uint8_t mag_id = 0;

    result = i2c_bus_read_register(
        mag_handle,
        AK09916_WIA2,
        &mag_id
    );

    if (result != ESP_OK) {
        return result;
    }

    printf("AK09916 ID: 0x%02X\n", (unsigned int)mag_id);

    if (mag_id != AK09916_EXPECTED_ID) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    result = i2c_bus_write_register(
        mag_handle,
        AK09916_CNTL2,
        AK09916_MODE_100_HZ
    );

    if (result != ESP_OK) {
        return result;
    }

    return ESP_OK;
}


esp_err_t imu_read_accel_raw(imu_vec3_raw_t *accel)
{
    if (accel == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t data[6];

    esp_err_t result = i2c_bus_read_registers(
        imu_handle,
        ACCEL_XOUT_H,
        data,
        sizeof(data)
    );

    if (result != ESP_OK) {
        return result;
    }

    accel->x = (int16_t)(((uint16_t)data[0] << 8) | data[1]);
    accel->y = (int16_t)(((uint16_t)data[2] << 8) | data[3]);
    accel->z = (int16_t)(((uint16_t)data[4] << 8) | data[5]);

    return ESP_OK;
}

esp_err_t imu_read_gyro_raw(imu_vec3_raw_t *gyro)
{
    if (gyro == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t data[6];

    esp_err_t result = i2c_bus_read_registers(
        imu_handle,
        GYRO_XOUT_H,
        data,
        sizeof(data)
    );

    if (result != ESP_OK) {
        return result;
    }

    gyro->x = (int16_t)(((uint16_t)data[0] << 8) | data[1]);
    gyro->y = (int16_t)(((uint16_t)data[2] << 8) | data[3]);
    gyro->z = (int16_t)(((uint16_t)data[4] << 8) | data[5]);

    return ESP_OK;
}

esp_err_t imu_read_accel_gyro_raw(imu_raw_data_t *data)
{
    if (data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t buffer[12];

    esp_err_t result = i2c_bus_read_registers(
        imu_handle,
        ACCEL_XOUT_H,
        buffer,
        sizeof(buffer)
    );

    if (result != ESP_OK) {
        return result;
    }

    data->accel.x = (int16_t)(((uint16_t)buffer[0] << 8) | buffer[1]);
    data->accel.y = (int16_t)(((uint16_t)buffer[2] << 8) | buffer[3]);
    data->accel.z = (int16_t)(((uint16_t)buffer[4] << 8) | buffer[5]);

    data->gyro.x = (int16_t)(((uint16_t)buffer[6] << 8) | buffer[7]);
    data->gyro.y = (int16_t)(((uint16_t)buffer[8] << 8) | buffer[9]);
    data->gyro.z = (int16_t)(((uint16_t)buffer[10] << 8) | buffer[11]); 
    return ESP_OK;
}


esp_err_t imu_read_mag_raw(imu_vec3_raw_t *mag)
{
    if (mag == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t buffer[9];

    // Leser ST1, X/Y/Z, temperatur og ST2
    esp_err_t result = i2c_bus_read_registers(
        mag_handle,
        AK09916_ST1,
        buffer,
        sizeof(buffer)
    );

    if (result != ESP_OK) {
        return result;
    }

    // Bit 0 i ST1 betyr at nye data er klare
    if ((buffer[0] & 0x01) == 0) {
        return ESP_ERR_NOT_FINISHED;
    }

    // Bit 3 i ST2 betyr magnetisk overflow
    if ((buffer[8] & 0x08) != 0) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    // Magnetometeret sender lav byte først
    mag->x = (int16_t)(((uint16_t)buffer[2] << 8) | buffer[1]);
    mag->y = (int16_t)(((uint16_t)buffer[4] << 8) | buffer[3]);
    mag->z = (int16_t)(((uint16_t)buffer[6] << 8) | buffer[5]);

    return ESP_OK;
}

esp_err_t imu_read_mag_ut(imu_vec3_t *mag_ut)
{
    if (mag_ut == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    imu_vec3_raw_t raw;

    esp_err_t result = imu_read_mag_raw(&raw);

    if (result != ESP_OK) {
        return result;
    }

    mag_ut->x = (raw.x - mag_bias_raw.x) * mag_scale.x * MAG_SCALE_FACTOR;
    mag_ut->y = (raw.y - mag_bias_raw.y) * mag_scale.y * MAG_SCALE_FACTOR;
    mag_ut->z = (raw.z - mag_bias_raw.z) * mag_scale.z * MAG_SCALE_FACTOR;

    return ESP_OK;
}

esp_err_t imu_calibrate_mag(uint32_t duration_ms)
{
    if (duration_ms == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    imu_vec3_raw_t min = {INT16_MAX, INT16_MAX, INT16_MAX};
    imu_vec3_raw_t max = {INT16_MIN, INT16_MIN, INT16_MIN};

    TickType_t start = xTaskGetTickCount();
    TickType_t duration = pdMS_TO_TICKS(duration_ms);
    uint32_t samples = 0;

    while ((xTaskGetTickCount() - start) < duration) {
        imu_vec3_raw_t mag;
        esp_err_t result = imu_read_mag_raw(&mag);

        if (result == ESP_OK) {
            if (mag.x < min.x) min.x = mag.x;
            if (mag.y < min.y) min.y = mag.y;
            if (mag.z < min.z) min.z = mag.z;

            if (mag.x > max.x) max.x = mag.x;
            if (mag.y > max.y) max.y = mag.y;
            if (mag.z > max.z) max.z = mag.z;

            samples++;
        } else if (result != ESP_ERR_NOT_FINISHED) {
            return result;
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }

    if (samples == 0) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    mag_bias_raw.x = (max.x + min.x) / 2.0f;
    mag_bias_raw.y = (max.y + min.y) / 2.0f;
    mag_bias_raw.z = (max.z + min.z) / 2.0f;

    float radius_x = (max.x - min.x) / 2.0f;
    float radius_y = (max.y - min.y) / 2.0f;
    float radius_z = (max.z - min.z) / 2.0f;

    if (radius_x <= 0.0f || radius_y <= 0.0f || radius_z <= 0.0f) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    float average_radius = (radius_x + radius_y + radius_z) / 3.0f;

    mag_scale.x = average_radius / radius_x;
    mag_scale.y = average_radius / radius_y;
    mag_scale.z = average_radius / radius_z;

    printf("Magnetometer kalibrert: bias = (%.2f, %.2f, %.2f), %lu samples\n",
           mag_bias_raw.x,
           mag_bias_raw.y,
           mag_bias_raw.z,
           (unsigned long)samples);

    printf("Magnetometer scale = (%.3f, %.3f, %.3f)\n",
           mag_scale.x,
           mag_scale.y,
           mag_scale.z);

    return ESP_OK;
}


esp_err_t imu_read_sample(imu_data_t *sample)
{
    if (sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    imu_raw_data_t raw_data;
 
    esp_err_t result = imu_read_accel_gyro_raw(&raw_data);

    if (result != ESP_OK) {
        return result;
    }

    sample->accel_g.x = (float)raw_data.accel.x / ACCEL_SCALE_FACTOR;
    sample->accel_g.y = (float)raw_data.accel.y / ACCEL_SCALE_FACTOR;
    sample->accel_g.z = (float)raw_data.accel.z / ACCEL_SCALE_FACTOR;   

    sample->gyro_dps.x = (float)(raw_data.gyro.x - gyro_bias_raw.x) / GYRO_SCALE_FACTOR;
    sample->gyro_dps.y = (float)(raw_data.gyro.y - gyro_bias_raw.y) / GYRO_SCALE_FACTOR;
    sample->gyro_dps.z = (float)(raw_data.gyro.z - gyro_bias_raw.z) / GYRO_SCALE_FACTOR;

    sample->mag_valid = false;

    imu_vec3_t mag_ut;
    result = imu_read_mag_ut(&mag_ut);

    if (result == ESP_OK) {
        sample->mag_ut = mag_ut;
        sample->mag_valid = true;
    } else if (result != ESP_ERR_NOT_FINISHED) {
        return result;
    }

    return ESP_OK;
}

esp_err_t imu_calibrate_gyro(uint32_t sample_count)
{
    if (sample_count == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    int64_t sum_x = 0;
    int64_t sum_y = 0;
    int64_t sum_z = 0;

    for (uint32_t i = 0; i < sample_count; i++) {
        imu_vec3_raw_t raw;

        esp_err_t result = imu_read_gyro_raw(&raw);

        if (result != ESP_OK) {
            return result;
        }

        sum_x += raw.x;
        sum_y += raw.y;
        sum_z += raw.z;

        vTaskDelay(pdMS_TO_TICKS(5));
    }

    gyro_bias_raw.x = sum_x / (float)sample_count;
    gyro_bias_raw.y = sum_y / (float)sample_count;
    gyro_bias_raw.z = sum_z / (float)sample_count;

    printf("Gyro kalibrert: bias = (%.2f, %.2f, %.2f)\n",
           gyro_bias_raw.x,
           gyro_bias_raw.y,
           gyro_bias_raw.z);

    return ESP_OK;
}
