#include "bq24196.h"

#include "uHal.h"
#include "logger.h"


void bq24196_init(uint8_t i2c_address)
{
    i2c_bus_manager_add_device(UI2C_PORT_0, i2c_address);
}