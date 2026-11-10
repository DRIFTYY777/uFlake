#include "widgets.h"

void message_box_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_get_act();
    lv_key_t key = lv_indev_get_key(indev);

    if (code == LV_EVENT_CLICKED)
    {
        lv_obj_del_async(lv_event_get_target(e));

        // Restore focus to the previous group
        lv_group_t *prev_group = (lv_group_t *)lv_event_get_user_data(e);
        if (prev_group)
        {
            lv_indev_set_group(lv_indev_get_act(), prev_group);
        }
    }
}

void message_box(lv_obj_t *parent, lv_group_t *group, const char *title, const char *message)
{
    // 1. Prepare Navigation Group
    if (group)
    {
        lv_group_remove_all_objs(group);
        lv_group_set_wrap(group, true);
    }

    // Create a message box
    lv_obj_t *msgbox1 = lv_msgbox_create(parent);
    lv_msgbox_add_title(msgbox1, title);
    lv_msgbox_add_text(msgbox1, message);

    /*Just a little styling on the message box*/
    lv_obj_set_style_bg_opa(msgbox1, LV_OPA_40, 0);
    lv_obj_set_style_bg_opa(lv_msgbox_get_header(msgbox1), LV_OPA_50, 0);
    lv_obj_set_style_bg_color(lv_msgbox_get_header(msgbox1), lv_color_black(), 0);
    lv_obj_set_style_bg_color(msgbox1, lv_color_black(), 0);
    lv_obj_set_style_text_color(msgbox1, lv_color_white(), 0);
    lv_obj_set_style_text_color(lv_msgbox_get_header(msgbox1), lv_color_white(), 0);
    lv_obj_set_style_blur_backdrop(msgbox1, true, 0);

    // exit the message box when the user clicks the "OK" button
    lv_obj_add_event_cb(msgbox1, message_box_cb, LV_EVENT_CLICKED, group);
}
