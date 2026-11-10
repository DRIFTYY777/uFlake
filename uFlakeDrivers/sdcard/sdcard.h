#if !defined(SD_CARD_H)
#define SD_CARD_H

#include "esp_err.h"
#include "driver/spi_master.h"

esp_err_t sd_card_init(int cs_pin, spi_host_device_t host_id);

#endif // SD_CARD_H
