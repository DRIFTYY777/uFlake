idf_component_register(
    SRCS 
        "bootScreen.c"
    INCLUDE_DIRS "."
    REQUIRES 
        freertos
        esp_common
        esp_lcd
        esp_timer
        uFlakeKernel
        uFlakeHAL
)
