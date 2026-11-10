file(GLOB APP_PATHS "${CMAKE_SOURCE_DIR}/Apps/*")
set(APP_COMPONENTS "")
foreach(APP_PATH ${APP_PATHS})
    if(IS_DIRECTORY ${APP_PATH})
        get_filename_component(APP_NAME ${APP_PATH} NAME)
        # Exclude non-component files
        if(NOT APP_NAME MATCHES ".*\\.(c|cpp|h|md|txt)$")
            list(APPEND APP_COMPONENTS ${APP_NAME})
            message(STATUS "uFlake: Found app component: ${APP_NAME}")
        endif()
    endif()
endforeach()

message(STATUS "uFlake: APP_COMPONENTS = ${APP_COMPONENTS}")


idf_component_register(
    SRCS 
        "gui.c"
        "src/lv_input.c"
        "src/widgets.c"
        "src/keyboard.c"
        "src/theme.c"
        "src/file_explorer.c"
    
    INCLUDE_DIRS 
        "."
        "include"  
    
    REQUIRES 
        freertos
        esp_common
        lvgl__lvgl
        esp_lcd
        esp_timer
        uFlakeKernel
        ${APP_COMPONENTS}
)


# Force linking of all app components to prevent symbol elimination
foreach(APP_COMP ${APP_COMPONENTS})
    idf_component_get_property(app_lib ${APP_COMP} COMPONENT_LIB)
    target_link_libraries(${COMPONENT_LIB} PUBLIC "-Wl,--whole-archive" ${app_lib} "-Wl,--no-whole-archive")
endforeach()

# Compiler flags
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall
    -Wextra
    -Werror=return-type
    -Wno-unused-parameter
    -Wno-sign-compare
    -O2
)
