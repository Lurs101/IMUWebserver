idf_component_register(
    SRCS "imu.c" "i2c_bus.c" "imu_task.c" "orientation.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_i2c esp_timer fusion
)
