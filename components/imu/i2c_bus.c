#include <stdio.h>

#include "i2c_bus.h"

#include <stdint.h>

static i2c_master_bus_handle_t bus_handle;

esp_err_t i2c_bus_init(void)
{
        i2c_master_bus_config_t config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = GPIO_NUM_6,
        .scl_io_num = GPIO_NUM_7,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    return i2c_new_master_bus(&config, &bus_handle);
}

esp_err_t i2c_bus_probe(uint8_t address)
{
    return i2c_master_probe(bus_handle, address, 1000);
}

esp_err_t i2c_bus_add_device(uint8_t address,
                             i2c_master_dev_handle_t *device_handle)
{
    i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = address,
        .scl_speed_hz = 100000,
    };

    return i2c_master_bus_add_device(
        bus_handle,
        &device_config,
        device_handle
    );
}


esp_err_t i2c_bus_read_register(i2c_master_dev_handle_t device_handle,
                                uint8_t register_address,
                                uint8_t *value)
{
    return i2c_master_transmit_receive(
        device_handle,
        &register_address,
        1,
        value,
        1,
        1000
    );
}

esp_err_t i2c_bus_write_register(
    i2c_master_dev_handle_t device_handle,
    uint8_t register_address,
    uint8_t value)
{
    uint8_t data[2] = {
        register_address,
        value
    };

    return i2c_master_transmit(
        device_handle,
        data,
        sizeof(data),
        1000
    );
}

esp_err_t i2c_bus_read_registers(
    i2c_master_dev_handle_t device_handle,
    uint8_t start_register,
    uint8_t *data,
    size_t length)
{
    return i2c_master_transmit_receive(
        device_handle,
        &start_register,
        1,
        data,
        length,
        1000
    );
}