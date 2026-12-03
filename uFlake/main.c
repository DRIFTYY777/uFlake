
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include "esp_timer.h"

#include <stdbool.h>
#include <stdlib.h>

#include "lvgl.h"

#include "gui.h"
#include "uHal.h"
#include "kernel.h"
#include "bootScreen.h"
#include "app_manager.h"

#include "sdcard.h"
#include "st7789.h"
#include "nrf24.h"

#include "tinyusb_default_config.h"

// initialize the LCD panel and return the handle
esp_lcd_panel_handle_t init_lcd_panel(void)
{
    // gpio 3
    ugpio_pwm_start(GPIO_NUM_3, 1000, 0.0f); // Start PWM on GPIO3 with 1kHz frequency and 0% duty cycle (backlight off)

    lcd_config_t config = {
        .cs_gpio_num = GPIO_NUM_10,
        .dc_gpio_num = GPIO_NUM_14,
        .reset_gpio_num = GPIO_NUM_46,
        .bus = (esp_lcd_spi_bus_handle_t)SPI3_HOST, // Use SPI3_HOST for the LCD panel
    };

    esp_lcd_panel_handle_t panel_handle = init_lcd_st7789(config, NULL, NULL);
    return panel_handle;
}

// Configure and initialize NRF24L01+
void config_and_init_nrf24()
{
    NRF24_t nrf24_dev = {};
    nrf24_dev.cePin = GPIO_NUM_48;
    nrf24_dev.csnPin = GPIO_NUM_45;
    nrf24_dev.channel = 76;
    nrf24_dev.payload = 16;
    nrf24_dev.spiHost = USPI_HOST_SPI3;
    nrf24_dev.frequency = USPI_FREQ_20MHZ;
    nrf24_dev.status = 0; // initialize status to a known value

    if (!Nrf24_init(&nrf24_dev))
    {
        UFLAKE_LOGE("Main", "Failed to initialize NRF24L01+");
    }
}

extern app_descriptor_t app_launcher;
extern app_descriptor_t app_settings;
extern app_descriptor_t counter_app;
extern app_descriptor_t app_testUI;
extern app_descriptor_t input_service;
extern app_descriptor_t files_app_desc;
extern app_descriptor_t app_uart;
extern app_descriptor_t app_i2c;

void app_main(void)
{
    /* Initialize the main application */
    uflake_kernel_init();
    uflake_kernel_start();

    unvs_init();

    // const tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG();

    // tinyusb_driver_install(&tusb_cfg);

    /* Initialize the I2C bus */
    i2c_bus_manager_init(UI2C_PORT_0, GPIO_NUM_8, GPIO_NUM_9, UI2C_DEFAULT_FREQ_HZ);

    /* Initialize the SPI bus */
    uspi_bus_init(SPI3_HOST, GPIO_NUM_11, GPIO_NUM_13, GPIO_NUM_12, 320 * 80 * sizeof(uint16_t));

    /* Initialize the second SPI bus */
    uspi_bus_init(USPI_HOST_SPI2, GPIO_NUM_41, GPIO_NUM_38, GPIO_NUM_40, 4096);

    /* Initialize the SD card */
    sd_card_init(GPIO_NUM_39, SPI2_HOST); // Use GPIO_NUM_39 for CS pin and SPI2_HOST for the SD card

    /* Configure and initialize the NRF24L01+ module */
    config_and_init_nrf24();

    /* Initialize the GUI */
    // init_gui(init_lcd_panel());
    esp_lcd_panel_handle_t lcd_panel = init_lcd_panel();

    initBootScreen(lcd_panel); // Initialize and run the boot screen animation
    init_gui(lcd_panel);

    /* Initialize the app manager */
    app_manager_init(input_group_get());

    register_app(&app_settings);   // Register the app settings as a subsequent app
    register_app(&app_launcher);   // Register the app launcher as the first app
    register_app(&counter_app);    // Register the counter app as a subsequent app
    register_app(&app_testUI);     // Register the counter app as a subsequent app
    register_app(&input_service);  // Register the counter app as a subsequent app
    register_app(&files_app_desc); // Register the counter app as a subsequent app
    register_app(&app_uart);       // Register the counter app as a subsequent app
    register_app(&app_i2c);        // Register the counter app as a subsequent app

    vTaskDelay(pdMS_TO_TICKS(100)); // Delay to ensure apps are registered before loading

    load_app_by_name("App Launcher");  // Load the app launcher by name
    load_app_by_name("Input Service"); // Load the app Input by name

    // init the uart
    uflake_uart_handle_t uart_handle_t;
    uflake_uart_config_t uart_config_t;
    // uflake_uart_init(&uart_handle_t, &uart_config_t);

    lvgl_task(NULL); // Start the LVGL task
}
