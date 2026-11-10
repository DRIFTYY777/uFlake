/**
 * Author: DRIFTYY777
 * Defines app descriptors, and type information for the simple app loader.
 */

#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <stdint.h>
#include <stdbool.h>

#include "lvgl.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kernel.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* App limits */
#define MAX_APPS 32
#define APP_ICON_MAX 32
#define APP_NAME_MAX_LEN 32

// default values for app descriptors
#define APP_DEFAULT_ICON LV_SYMBOL_FILE
#define APP_PATH "/sd/apps/" // default path for external apps

/* For elf apps */
#define MAX_ELF_FILES 16
#define APP_PATH_MAX 256

    /* App categories */
    typedef enum
    {
        APP = 0,
        GAME = 1,
        TOOL = 2,
        MEDIA = 3,
        SERVICE = 4,
        OTHER = 5
    } app_category_t;

    typedef enum
    {
        GUI = 0, // apps with GUI
        CLI = 1, // apps with command line interface
    } app_subtype_t;

    typedef enum
    {
        APP_INTERNAL = 0, // Internal app (built-in)
        APP_EXTERNAL = 1, // ELF binary
    } app_type_t;

    typedef enum
    {
        STOPPED = 0, // app is stopped
        RUNNING = 1, // app is running
        PAUSED = 2,  // app is paused
        ERROR = 3,   // app is in error state or crashed
    } app_state_t;

    typedef void (*app_entry_gui_t)(lv_obj_t *root, lv_group_t *app_input_group);
    // typedef void (*app_entry_gui_t)(lv_obj_t *root); // app entry point function pointer
    typedef void (*app_entry_cli_t)(void); // app entry point function pointer
    typedef void (*app_exit_t)(void);      // app exit point function pointer

    typedef struct
    {
        char *name;              // pointer to the app name
        char icon[APP_ICON_MAX]; // for gui based apps
        char path[APP_PATH_MAX]; // only used for external apps

        uint32_t stack_size; // Stack size for the app (in bytes)
        uint32_t priority;   // Task priority (0 = default)

        app_category_t category;
        app_subtype_t subtype;
        app_type_t type;

        app_entry_gui_t entry_gui;
        app_entry_cli_t entry_cli;

        app_exit_t exit;
        app_state_t state;
    } app_descriptor_t;

    /* Shared ELF metadata struct - matches .app_info section */
    typedef struct __attribute__((packed))
    {
        char name[APP_NAME_MAX_LEN];
        char icon[APP_ICON_MAX];
        uint8_t subtype;  // 0 = GUI, 1 = CLI (app_subtype_t)
        uint8_t category; // app_category_t
        uint32_t stack_size;
    } app_elf_metadata_t;

    // create a global mutex for app manager
    extern uflake_mutex_t *loader_mutex;

    extern app_descriptor_t app_records[MAX_APPS];

#ifdef __cplusplus
}
#endif

#endif