idf_component_register(
    SRCS 
        "app_loader.c"
        "app_manager.c"
        "elf_loader.c"
        "host_symbols.c"
    INCLUDE_DIRS 
        "."
    
    REQUIRES 
        sdcard
        freertos
        esp_common
        lvgl__lvgl
        uFlakeKernel
        espressif__elf_loader
)

# Compiler flags
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall
    -Wextra
    -Werror=return-type
    -Wno-unused-parameter
    -Wno-sign-compare
    -O2
)
