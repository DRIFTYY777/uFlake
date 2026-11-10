#include "lvgl.h"
#include "app_manager.h"
#include "app_loader.h"
#include <stdio.h>
#include "esp_log.h"

#include "file_explorer.h"

#define TAG "appLauncher"

file_explorer_t *explorer = NULL;

void files_app(lv_obj_t *scr, lv_group_t *input_group);

app_descriptor_t files_app_desc = {
    .name = "File Explorer",
    .icon = LV_SYMBOL_ENVELOPE,
    .category = APP,
    .subtype = GUI,
    .type = APP_INTERNAL,
    .entry_gui = files_app,
};

static void on_file_explorer_event(file_explorer_event_data_t *event, void *user_data)
{
    if (event->event == FILE_EXPLORER_EVENT_FILE_SELECTED)
    {
        printf("[File Selected]: %s\n", event->path);
        // Load image, parse file, or execute dynamic ELF module here
    }
    else if (event->event == FILE_EXPLORER_EVENT_FOLDER_OPENED)
    {
        printf("[Navigated To]: %s\n", event->path);
    }
}

static void event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);

    // exit the settings screen when Back/ESC is pressed
    if (code == LV_EVENT_KEY && lv_indev_get_key(lv_indev_active()) == LV_KEY_ESC)
    {
        ESP_LOGI(TAG, "Exiting Settings Screen...");
        file_explorer_destroy(explorer);
        exit_app();
    }
}

void files_app(lv_obj_t *scr, lv_group_t *input_group)
{
    lv_obj_clean(scr);

    // 1. Prepare Navigation Group
    if (input_group)
    {
        lv_group_remove_all_objs(input_group);
        lv_group_set_wrap(input_group, true);
    }

    lv_obj_add_event_cb(scr, event_cb, LV_EVENT_ALL, NULL);

    // Create File Explorer filling active screen
    explorer = file_explorer_create(scr, input_group, "/sd");
    // Register file selection listener
    file_explorer_set_callback(explorer, on_file_explorer_event, NULL);
}