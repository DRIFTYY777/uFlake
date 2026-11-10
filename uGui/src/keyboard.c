#include "keyboard.h"

static void kb_key_handler_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *kb = lv_event_get_target(e);
    lv_group_t *group = (lv_group_t *)lv_event_get_user_data(e);

    if (code == LV_EVENT_KEY && group)
    {
        // Prevent LVGL from dropping out of Edit Mode after pressing ENTER/OK
        if (!lv_group_get_editing(group))
        {
            lv_group_set_editing(group, true);
        }
    }
}

lv_obj_t *ui_create_keyboard_with_ta(lv_obj_t *parent, lv_group_t *group, const char *placeholder)
{
    if (!parent)
        return NULL;

    // 1. Text Area
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_obj_set_align(ta, LV_ALIGN_TOP_MID);
    lv_obj_set_y(ta, 10);
    lv_obj_set_width(ta, lv_pct(90));
    lv_textarea_set_one_line(ta, true);
    if (placeholder)
    {
        lv_textarea_set_placeholder_text(ta, placeholder);
    }

    // 2. Keyboard
    lv_obj_t *kb = lv_keyboard_create(parent);
    lv_obj_set_align(kb, LV_ALIGN_BOTTOM_MID);
    lv_obj_set_size(kb, lv_pct(100), lv_pct(55));
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_popovers(kb, true);
    lv_keyboard_set_textarea(kb, ta);

    // 3. Register with Group & Lock Navigation
    if (group)
    {
        lv_group_add_obj(group, kb);
        lv_group_focus_obj(kb);
        lv_group_set_editing(group, true);

        // Trap key events to keep edit mode permanently active while typing
        lv_obj_add_event_cb(kb, kb_key_handler_cb, LV_EVENT_KEY, group);
    }

    return kb;
}

lv_obj_t *ui_attach_keyboard_to_ta(lv_obj_t *parent, lv_obj_t *target_ta, lv_group_t *group)
{
    if (!parent || !target_ta)
        return NULL;

    lv_obj_t *kb = lv_keyboard_create(parent);
    lv_obj_set_align(kb, LV_ALIGN_BOTTOM_MID);
    lv_obj_set_size(kb, lv_pct(100), lv_pct(55));
    lv_keyboard_set_popovers(kb, true);

    // Link target text area
    lv_keyboard_set_textarea(kb, target_ta);

    if (group)
    {
        lv_group_add_obj(group, kb);
        lv_group_focus_obj(kb);
    }

    return kb;
}

typedef struct
{
    lv_obj_t *modal;
    lv_obj_t *ta;
    ui_input_cb_t callback;
} modal_user_data_t;

static void modal_kb_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    modal_user_data_t *data = (modal_user_data_t *)lv_event_get_user_data(e);

    if (code == LV_EVENT_READY)
    {
        if (data->callback)
        {
            data->callback(lv_textarea_get_text(data->ta), true);
        }
        lv_obj_del_async(data->modal);
        free(data);
    }
    else if (code == LV_EVENT_CANCEL)
    {
        if (data->callback)
        {
            data->callback(NULL, false);
        }
        lv_obj_del_async(data->modal);
        free(data);
    }
}

lv_obj_t *ui_create_modal_keyboard_input(lv_obj_t *parent, const char *title, ui_input_cb_t callback)
{
    if (!parent)
        return NULL;

    // Fullscreen semi-transparent modal container
    lv_obj_t *modal = lv_obj_create(parent);
    lv_obj_set_size(modal, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(modal, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(modal, LV_OPA_60, 0);
    lv_obj_clear_flag(modal, LV_OBJ_FLAG_SCROLLABLE);

    // Title Header
    if (title)
    {
        lv_obj_t *label = lv_label_create(modal);
        lv_label_set_text(label, title);
        lv_obj_set_align(label, LV_ALIGN_TOP_MID);
        lv_obj_set_y(label, 5);
    }

    // Text Area
    lv_obj_t *ta = lv_textarea_create(modal);
    lv_obj_set_align(ta, LV_ALIGN_TOP_MID);
    lv_obj_set_y(ta, 30);
    lv_obj_set_width(ta, lv_pct(90));
    lv_textarea_set_one_line(ta, true);

    // Keyboard
    lv_obj_t *kb = lv_keyboard_create(modal);
    lv_obj_set_align(kb, LV_ALIGN_BOTTOM_MID);
    lv_obj_set_size(kb, lv_pct(100), lv_pct(60));
    lv_keyboard_set_textarea(kb, ta);

    // Event user context
    modal_user_data_t *data = (modal_user_data_t *)malloc(sizeof(modal_user_data_t));
    data->modal = modal;
    data->ta = ta;
    data->callback = callback;

    lv_obj_add_event_cb(kb, modal_kb_event_cb, LV_EVENT_READY, data);
    lv_obj_add_event_cb(kb, modal_kb_event_cb, LV_EVENT_CANCEL, data);

    return modal;
}
