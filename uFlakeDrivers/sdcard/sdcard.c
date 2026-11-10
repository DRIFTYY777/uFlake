#include "sdcard.h"

#include <string.h>
#include <sys/unistd.h>
#include <sys/stat.h>
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

#include "esp_log.h"
#include "esp_err.h"

#include "driver/spi_master.h"
#include "driver/sdspi_host.h"

#include "sdmmc_cmd.h"

#define MOUNT_POINT "/sd"

static const char *TAG = "sdcard";

esp_err_t sd_card_init(int cs_pin, spi_host_device_t host_id)
{
    esp_err_t ret;

    /*SD card SPI host configuration*/
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();

    /*
     * SDSPI_HOST_DEFAULT() uses SPI2_HOST by default on ESP32-S3,
     * but explicitly set it for clarity.
     */
    host.slot = host_id;

    /*SD card device configuration*/
    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();

    slot_config.gpio_cs = cs_pin;
    slot_config.host_id = host_id;

    /*FAT filesystem mount configuration*/
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024,
    };

    sdmmc_card_t *card;

    /* Mount SD card*/
    ret = esp_vfs_fat_sdspi_mount(MOUNT_POINT, &host, &slot_config, &mount_config, &card);

    if (ret != ESP_OK)
    {

        ESP_LOGE(TAG, "SD card mount failed: %s", esp_err_to_name(ret));

        spi_bus_free(SPI2_HOST);

        return ret;
    }

    ESP_LOGI(TAG, "SD card mounted successfully");

    /* Print card information*/
    sdmmc_card_print_info(stdout, card);

    return ESP_OK;
}
