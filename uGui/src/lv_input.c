#include "lv_input.h"

#include "input.h"

void lv_input_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    InputKey key;
    input_get_key_event(&key);

    // Retrieve active group bound to input device
    lv_group_t *group = lv_indev_get_group(indev);
    bool is_editing = group ? lv_group_get_editing(group) : false;

    switch (key)
    {
    case InputKeyUp:
        data->state = LV_INDEV_STATE_PRESSED;
        data->key = is_editing ? LV_KEY_UP : LV_KEY_PREV;
        break;

    case InputKeyDown:
        data->state = LV_INDEV_STATE_PRESSED;
        data->key = is_editing ? LV_KEY_DOWN : LV_KEY_NEXT;
        break;

    case InputKeyLeft:
        data->state = LV_INDEV_STATE_PRESSED;
        data->key = is_editing ? LV_KEY_LEFT : LV_KEY_PREV;
        break;

    case InputKeyRight:
        data->state = LV_INDEV_STATE_PRESSED;
        data->key = is_editing ? LV_KEY_RIGHT : LV_KEY_NEXT;
        break;

    case InputKeyOk:
        data->state = LV_INDEV_STATE_PRESSED;
        data->key = LV_KEY_ENTER;
        break;

    case InputKeyBack:
        data->state = LV_INDEV_STATE_PRESSED;
        data->key = LV_KEY_ESC;
        break;

    case InputKeyNone:
    default:
        data->state = LV_INDEV_STATE_RELEASED;
        break;
    }
}
