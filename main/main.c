#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "i2c_bus.h"
#include "imu.h"
#include "imu_task.h"
#include "wifi_manager.h"
#include "web_server.h"



void app_main(void)
{
    ESP_ERROR_CHECK(i2c_bus_init());
    ESP_ERROR_CHECK(imu_init());

    vTaskDelay(pdMS_TO_TICKS(500));
    printf("Hold sensoren helt stille...\n");
    ESP_ERROR_CHECK(imu_calibrate_gyro(500));

    printf("Roter sensoren i alle retninger i 20 sekunder...\n");
    ESP_ERROR_CHECK(imu_calibrate_mag(20000));

    ESP_ERROR_CHECK(imu_task_start());
    ESP_ERROR_CHECK(wifi_manager_start());
    ESP_ERROR_CHECK(web_server_start());
}
