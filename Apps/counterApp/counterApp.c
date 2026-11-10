#include "lvgl.h"
#include "app_manager.h"
#include "app_loader.h"
#include <stdio.h>
#include "esp_log.h"

#define TAG "counterApp"

static lv_obj_t *s_gui_count_label = NULL;
static lv_timer_t *s_app_timer = NULL;
static uint8_t s_app_count = 0;

void counter_app_screen(lv_obj_t *scr, lv_group_t *input_group);

app_descriptor_t counter_app = {
    .name = "Counter App",
    .icon = LV_SYMBOL_PLUS,
    .category = APP,
    .subtype = GUI,
    .type = APP_INTERNAL,
    .entry_gui = counter_app_screen,
};

static void app_timer_cb(lv_timer_t *timer)
{
    // No Mutex needed! This is safely called by lv_timer_handler()
    s_app_count++;

    if (s_gui_count_label)
    {
        lv_label_set_text_fmt(s_gui_count_label, "Count: %d", s_app_count);
    }
}

static void gui_app_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    uint32_t key = lv_indev_get_key(lv_indev_active());

    // Exit back to menu when Back/ESC is pressed
    if (code == LV_EVENT_KEY && key == LV_KEY_ESC)
    {
        ESP_LOGI(TAG, "Exiting GUI App...");

        // STOP THE LOOP: Delete the timer so it stops ticking
        if (s_app_timer)
        {
            lv_timer_delete(s_app_timer);
            s_app_timer = NULL;
        }

        exit_app(); // Call the exit_app function to return to the app launcher
    }
}

void counter_app_screen(lv_obj_t *scr, lv_group_t *g_input_group)
{
    lv_obj_clean(scr);

    // Reset keypad group for the new screen
    lv_group_remove_all_objs(g_input_group);

    // Create App UI
    lv_obj_t *btn = lv_button_create(scr);
    lv_obj_set_size(btn, 220, 100);
    lv_obj_center(btn);

    // Attach the exit key handler
    lv_obj_add_event_cb(btn, gui_app_event_cb, LV_EVENT_KEY, NULL);

    s_gui_count_label = lv_label_create(btn);
    s_app_count = 0; // Reset count on launch
    lv_label_set_text(s_gui_count_label, "Count: 0");
    lv_obj_center(s_gui_count_label);

    // Give focus to the app screen
    lv_group_add_obj(g_input_group, btn);
    lv_group_focus_obj(btn);

    // START THE LOOP: Tell LVGL to call app_timer_cb every 500ms
    s_app_timer = lv_timer_create(app_timer_cb, 500, NULL);
}