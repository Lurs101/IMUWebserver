#include "orientation.h"

#include <stdbool.h>

#include "Fusion.h"

static FusionAhrs ahrs;
static bool initialized;

static FusionVector to_fusion_vector(const imu_vec3_t vector)
{
    /* Foreløpig identisk aksemapping. Justeres etter fysisk aksetest. */
    return (FusionVector) {
        .axis = {
            .x = vector.x,
            .y = vector.y,
            .z = vector.z,
        }
    };
}

esp_err_t orientation_init(const float sample_rate_hz)
{
    if (sample_rate_hz <= 0.0f) {
        return ESP_ERR_INVALID_ARG;
    }

    FusionAhrsInitialise(&ahrs);

    const FusionAhrsSettings settings = {
        .sampleRate = sample_rate_hz,
        .convention = FusionConventionNwu,
        .gain = 0.5f,
        .gyroscopeRange = 250.0f,
        .accelerationRejection = 10.0f,
        .magneticRejection = 10.0f,
        .rejectionTimeout = 5.0f,
    };

    FusionAhrsSetSettings(&ahrs, &settings);
    initialized = true;

    return ESP_OK;
}

esp_err_t orientation_update(const imu_data_t *const sample,
                             const float delta_time_s)
{
    if (!initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (sample == NULL || delta_time_s <= 0.0f) {
        return ESP_ERR_INVALID_ARG;
    }

    const FusionVector gyroscope = to_fusion_vector(sample->gyro_dps);
    const FusionVector accelerometer = to_fusion_vector(sample->accel_g);

    FusionAhrsSetSamplePeriod(&ahrs, delta_time_s);

    if (sample->mag_valid) {
        const FusionVector magnetometer = to_fusion_vector(sample->mag_ut);
        FusionAhrsUpdate(&ahrs, gyroscope, accelerometer, magnetometer);
    } else {
        FusionAhrsUpdateNoMagnetometer(&ahrs, gyroscope, accelerometer);
    }

    return ESP_OK;
}

orientation_quaternion_t orientation_get_quaternion(void)
{
    const FusionQuaternion quaternion = FusionAhrsGetQuaternion(&ahrs);

    return (orientation_quaternion_t) {
        .w = quaternion.element.w,
        .x = quaternion.element.x,
        .y = quaternion.element.y,
        .z = quaternion.element.z,
    };
}

orientation_euler_t orientation_get_euler(void)
{
    const FusionEuler euler =
        FusionQuaternionToEuler(FusionAhrsGetQuaternion(&ahrs));

    return (orientation_euler_t) {
        .roll = euler.angle.roll,
        .pitch = euler.angle.pitch,
        .yaw = euler.angle.yaw,
    };
}
