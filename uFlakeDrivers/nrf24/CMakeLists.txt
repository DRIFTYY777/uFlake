idf_component_register(
    SRCS "nrf24.c"

    INCLUDE_DIRS "."

    REQUIRES
    driver 
    esp_lcd 
    esp_timer 
     
    log
    freertos
    uFlakeKernel
    uFlakeHAL
)
