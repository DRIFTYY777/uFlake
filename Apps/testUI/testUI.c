
#include "app_manager.h"

#include <stdio.h>
#include "esp_log.h"

#include "gui.h"

#define TAG "testUI"

/* Test UI implementation */

static void kb_ready_event_cb(lv_event_t *e)
{
    lv_obj_t *kb = lv_event_get_target(e);

    // Retrieve the attached text area from the keyboard
    lv_obj_t *ta = lv_keyboard_get_textarea(kb);

    // Get the entered string pointer
    const char *user_text = lv_textarea_get_text(ta);

    ESP_LOGI("APP", "User entered string: %s", user_text);
}

void testkeyboard1(lv_obj_t *scr, lv_group_t *input_group)
{
    // Attach the callback right after creating the keyboard
    lv_obj_t *kb = ui_create_keyboard_with_ta(scr, input_group, "Enter WiFi Password...");
    lv_obj_add_event_cb(kb, kb_ready_event_cb, LV_EVENT_READY, NULL);
}

/* Test UI implementation */

typedef struct
{
    const char *name;
    const char *icon;
} SettingsItem;

static const SettingsItem settings_items[] = {
    {"test keybaord 1", LV_SYMBOL_SETTINGS},
    {"message box", LV_SYMBOL_VOLUME_MAX},
    {"Exit", LV_SYMBOL_CLOSE},

};

static void on_wdt_dialog_result(int btn_index, void *user_data)
{
    (void)user_data;
    if (btn_index == 0)
    {
        ESP_LOGI(TAG, "Watchdog dialog: Retry clicked");
    }
    else if (btn_index == 1)
    {
        ESP_LOGI(TAG, "Watchdog dialog: Cancel clicked");
    }
    else
    {
        ESP_LOGI(TAG, "Watchdog dialog: Dismissed via Back");
    }
}

static void settings_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED)
    {
        return;
    }

    lv_obj_t *btn = lv_event_get_target(e);
    lv_group_t *active_group = lv_obj_get_group(btn);
    const char *name = (const char *)lv_event_get_user_data(e);

    if (!name)
    {
        return;
    }

    ESP_LOGI(TAG, "Clicked setting: %s", name);

    if (strcmp(name, "test keybaord 1") == 0)
    {
        testkeyboard1(lv_obj_get_parent(btn), active_group);
    }
    else if (strcmp(name, "message box") == 0)
    {
        message_box_show(active_group, "Watchdog Error", "Task watchdog timeout detected on Core 0.", "Retry", "Cancel", on_wdt_dialog_result, NULL);
    }
    else if (strcmp(name, "Exit") == 0)
    {
        ESP_LOGI(TAG, "Exiting Settings Screen...");
        exit_app();
    }
}

void testUI_screen(lv_obj_t *scr, lv_group_t *input_group)
{
    lv_obj_clean(scr);

    // 1. Prepare Navigation Group
    if (input_group)
    {
        lv_group_remove_all_objs(input_group);
        lv_group_set_wrap(input_group, true);
    }

    // 2. Header Bar
    lv_obj_t *header = lv_obj_create(scr);
    lv_obj_set_size(header, 320, 35);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_bg_color(header, lv_color_hex(0x1E1E1E), 0);
    lv_obj_set_style_border_width(header, 0, 0);

    lv_obj_t *header_title = lv_label_create(header);
    lv_label_set_text(header_title, "Settings");
    lv_obj_set_style_text_color(header_title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(header_title);

    // 3. Settings List Area
    lv_obj_t *list = lv_list_create(scr);
    lv_obj_set_size(list, 320, 205);
    lv_obj_align(list, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_radius(list, 0, 0);
    lv_obj_set_style_border_width(list, 0, 0);

    size_t item_count = sizeof(settings_items) / sizeof(settings_items[0]);
    lv_obj_t *first_button = NULL;

    // 4. Populate Settings Buttons
    for (size_t i = 0; i < item_count; i++)
    {
        // LVGL 9 function: lv_list_add_button
        lv_obj_t *btn = lv_list_add_button(list, settings_items[i].icon, settings_items[i].name);

        // Styling outline for active keypad focus
        lv_obj_set_style_outline_width(btn, 2, LV_STATE_FOCUSED);
        lv_obj_set_style_outline_color(btn, lv_color_hex(0x82A2FF), LV_STATE_FOCUSED);
        lv_obj_set_style_outline_pad(btn, -2, LV_STATE_FOCUSED);

        // Attach event listener
        lv_obj_add_event_cb(btn, settings_event_cb, LV_EVENT_ALL, (void *)settings_items[i].name);

        // Add to keypad navigation group
        if (input_group)
        {
            lv_group_add_obj(input_group, btn);
        }

        if (i == 0)
        {
            first_button = btn;
        }
    }

    // 5. Focus the First Option
    if (input_group && first_button)
    {
        lv_group_focus_obj(first_button);
    }
}

app_descriptor_t app_testUI = {
    .name = "testUI",
    .icon = LV_SYMBOL_SETTINGS,
    .category = APP,
    .subtype = GUI,
    .type = APP_INTERNAL,
    .entry_gui = testUI_screen,
};
