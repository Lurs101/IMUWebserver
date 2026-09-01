#include "imu_task.h"

#include <stdint.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_timer.h"

#include "imu.h"
#include "orientation.h"

#define IMU_SAMPLE_RATE_HZ    100
#define IMU_SAMPLE_PERIOD_MS  (1000 / IMU_SAMPLE_RATE_HZ)

static QueueHandle_t latest_orientation_queue;

static void imu_task(void *parameter)
{
    (void)parameter;

    imu_data_t sample;
    TickType_t last_wake_time = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(IMU_SAMPLE_PERIOD_MS);
    int64_t previous_time_us = esp_timer_get_time();
    uint32_t print_counter = 0;

    while (true) {
        xTaskDelayUntil(&last_wake_time, period);

        int64_t current_time_us = esp_timer_get_time();
        float delta_time =
            (current_time_us - previous_time_us) / 1000000.0f;
        previous_time_us = current_time_us;

        esp_err_t result = imu_read_sample(&sample);

        if (result != ESP_OK) {
            printf("IMU-feil: %s\n", esp_err_to_name(result));
            continue;
        }

        result = orientation_update(&sample, delta_time);

        if (result != ESP_OK) {
            printf("Fusion-feil: %s\n", esp_err_to_name(result));
            continue;
        }

        const orientation_snapshot_t snapshot = {
            .quaternion = orientation_get_quaternion(),
            .euler = orientation_get_euler(),
            .timestamp_us = current_time_us,
            .mag_valid = sample.mag_valid,
        };

        xQueueOverwrite(latest_orientation_queue, &snapshot);

        if (++print_counter >= 20) {
            print_counter = 0;

            printf("dt: %.4f s\n", delta_time);
            printf("Accel: %.2f, %.2f, %.2f g\n",
                   sample.accel_g.x,
                   sample.accel_g.y,
                   sample.accel_g.z);
            printf("Gyro: %.2f, %.2f, %.2f dps\n",
                   sample.gyro_dps.x,
                   sample.gyro_dps.y,
                   sample.gyro_dps.z);

            if (sample.mag_valid) {
                printf("Mag: %.2f, %.2f, %.2f uT\n",
                       sample.mag_ut.x,
                       sample.mag_ut.y,
                       sample.mag_ut.z);
            }

            printf("Quaternion: %.4f, %.4f, %.4f, %.4f\n",
                   snapshot.quaternion.w,
                   snapshot.quaternion.x,
                   snapshot.quaternion.y,
                   snapshot.quaternion.z);
            printf("Roll: %.1f, Pitch: %.1f, Yaw: %.1f deg\n",
                   snapshot.euler.roll,
                   snapshot.euler.pitch,
                   snapshot.euler.yaw);
        }
    }
}

esp_err_t imu_task_start(void)
{
    if (latest_orientation_queue != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t orientation_result =
        orientation_init((float)IMU_SAMPLE_RATE_HZ);

    if (orientation_result != ESP_OK) {
        return orientation_result;
    }

    latest_orientation_queue = xQueueCreate(
        1,
        sizeof(orientation_snapshot_t)
    );

    if (latest_orientation_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }

    BaseType_t result = xTaskCreate(
        imu_task,
        "imu_task",
        4096,
        NULL,
        5,
        NULL
    );

    if (result != pdPASS) {
        vQueueDelete(latest_orientation_queue);
        latest_orientation_queue = NULL;
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

esp_err_t imu_task_get_latest_orientation(orientation_snapshot_t *const snapshot)
{
    if (snapshot == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (latest_orientation_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (xQueuePeek(latest_orientation_queue, snapshot, 0) != pdPASS) {
        return ESP_ERR_NOT_FOUND;
    }

    return ESP_OK;
}
