#include "pca9555.h"
#include "uHal.h"
#include "logger.h"

// initialize PCA9555 as buttons input
void init_pca9555_as_input(uint8_t device_address)
{
    // add device to I2C bus
    // my_i2c_add_device(device_address, 100000); // 100kHz
    i2c_bus_manager_add_device(UI2C_PORT_0, device_address);
}

uint16_t read_pca9555_inputs(uint8_t device_address)
{
    uint8_t input_data[2] = {0};
    uint8_t reg = PCA9555_INPUT_PORT_0;

    // Read input port 0 and 1
    // esp_err_t ret = my_i2c_write_read(device_address, &reg, 1, input_data, 2);
    esp_err_t ret = i2c_manager_write_read(UI2C_PORT_0, device_address, &reg, 1, input_data, 2);
    if (ret != ESP_OK)
    {
        UFLAKE_LOGE("PCA9555", "Failed to read inputs from PCA9555 at address 0x%02X: %s", device_address, esp_err_to_name(ret));
        return 0; // Return 0 on error
    }

    // Combine the two bytes into a single 16-bit value
    uint16_t inputs = (input_data[1] << 8) | input_data[0];
    return inputs;
}