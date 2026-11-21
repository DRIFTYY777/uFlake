idf_component_register(
    SRCS "bq24196.c"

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
