#include "lvgl.h"
#include "app_manager.h"
#include "app_loader.h"
#include <stdio.h>
#include "esp_log.h"

#define TAG "appLauncher"

static lv_obj_t *s_bottom_label = NULL;
lv_group_t *input_group = NULL;

void app_launcher_screen(lv_obj_t *scr, lv_group_t *input_group);

app_descriptor_t app_launcher = {
    .name = "App Launcher",
    .category = APP,
    .subtype = GUI,
    .type = APP_INTERNAL,
    .entry_gui = app_launcher_screen,
};

// Event callback triggered when scrolling or key navigation focuses a card
static void card_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *btn = lv_event_get_target(e);
    const char *title = (const char *)lv_event_get_user_data(e);

    if (code == LV_EVENT_CLICKED)
    {
        // Dynamically load the app using the OS loader
        ESP_LOGI(TAG, "Launching App: %s", title);
        load_app_by_name((char *)title);
    }
    else if (code == LV_EVENT_FOCUSED)
    {
        if (s_bottom_label && title)
        {
            lv_label_set_text(s_bottom_label, title);
        }
        lv_obj_scroll_to_view(btn, LV_ANIM_ON);
    }
}

void app_launcher_screen(lv_obj_t *scr, lv_group_t *input_group)
{
    lv_obj_clean(scr);

    // Background
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x1E1E1E), 0);

    // 1. Top Light Grey Viewport Container
    lv_obj_t *top_bg = lv_obj_create(scr);
    lv_obj_set_size(top_bg, 320, 180);
    lv_obj_align(top_bg, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(top_bg, lv_color_hex(0xD5D5D5), 0);
    lv_obj_set_style_border_width(top_bg, 0, 0);
    lv_obj_set_style_radius(top_bg, 0, 0);
    lv_obj_set_style_pad_all(top_bg, 0, 0);

    // 2. Horizontal Scrollable Carousel Panel
    lv_obj_t *panel = lv_obj_create(top_bg);
    lv_obj_set_size(panel, 320, 180);
    lv_obj_center(panel);

    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_snap_x(panel, LV_SCROLL_SNAP_CENTER);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_SCROLL_ONE);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_OFF);

    lv_obj_set_style_bg_opa(panel, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_pad_left(panel, 110, 0);
    lv_obj_set_style_pad_right(panel, 110, 0);
    lv_obj_set_style_pad_column(panel, 12, 0);

    // 3. Bottom Title Bar
    lv_obj_t *bottom_bar = lv_obj_create(scr);
    lv_obj_set_size(bottom_bar, 320, 60);
    lv_obj_align(bottom_bar, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(bottom_bar, lv_color_hex(0x2A2A2A), 0);
    lv_obj_set_style_border_width(bottom_bar, 0, 0);
    lv_obj_set_style_radius(bottom_bar, 0, 0);

    s_bottom_label = lv_label_create(bottom_bar);
    lv_label_set_text(s_bottom_label, "No Apps"); // Fallback text
    lv_obj_set_style_text_color(s_bottom_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(s_bottom_label, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_letter_space(s_bottom_label, 2, 0);
    lv_obj_set_style_text_line_space(s_bottom_label, 2, 0);
    lv_obj_set_style_text_align(s_bottom_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s_bottom_label);

    // 4. Create Card Buttons Dynamically
    uint32_t item_count = get_registered_app_count();

    lv_obj_t *first_card = NULL;
    uint32_t loaded_cards = 0;

    for (uint32_t i = 0; i < item_count; i++)
    {
        app_descriptor_t *app = get_registered_app(i);

        if (!app)
        {
            continue;
        }

        // Only skip the launcher itself by matching name instead of type
        if (strcmp(app->name, "App Launcher") == 0)
        {
            continue;
        }

        lv_obj_t *btn = lv_button_create(panel);
        lv_obj_set_size(btn, 100, 80);

        lv_obj_set_style_bg_color(btn, lv_color_hex(0x2A2A2A), 0);
        lv_obj_set_style_radius(btn, 14, 0);
        lv_obj_set_style_border_width(btn, 0, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);

        lv_obj_set_style_outline_width(btn, 3, LV_STATE_FOCUSED);
        lv_obj_set_style_outline_color(btn, lv_color_hex(0x82A2FF), LV_STATE_FOCUSED);
        lv_obj_set_style_outline_pad(btn, 2, LV_STATE_FOCUSED);

        // Card Icon
        lv_obj_t *icon = lv_label_create(btn);
        lv_label_set_text(icon, (app->icon[0] != '\0') ? app->icon : LV_SYMBOL_FILE);
        lv_obj_set_style_text_color(icon, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_text_font(icon, &lv_font_montserrat_28, 0);
        lv_obj_center(icon);

        lv_obj_add_event_cb(btn, card_event_cb, LV_EVENT_ALL, (void *)app->name);

        if (input_group)
        {
            lv_group_add_obj(input_group, btn);
        }

        if (first_card == NULL)
        {
            first_card = btn;
            lv_label_set_text(s_bottom_label, app->name);
        }

        loaded_cards++;
    }

    // Refresh layout snap & focus starting card
    lv_obj_update_snap(panel, LV_ANIM_OFF);
    if (input_group && first_card)
    {
        lv_group_focus_obj(first_card);
    }
}