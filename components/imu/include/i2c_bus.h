#pragma once

#include "esp_err.h"
#include "driver/i2c_master.h"

esp_err_t i2c_bus_init(void);
esp_err_t i2c_bus_probe(uint8_t address);

esp_err_t i2c_bus_add_device(
    uint8_t address,
    i2c_master_dev_handle_t *device_handle
);

esp_err_t i2c_bus_read_register(
    i2c_master_dev_handle_t device_handle,
    uint8_t register_address,
    uint8_t *value
);

esp_err_t i2c_bus_write_register(
    i2c_master_dev_handle_t device_handle,
    uint8_t register_address,
    uint8_t value
);

esp_err_t i2c_bus_read_registers(
    i2c_master_dev_handle_t device_handle,
    uint8_t start_register,
    uint8_t *data,
    size_t length
);
