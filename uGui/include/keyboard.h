#if !defined(KEYBOARD_H_)
#define KEYBOARD_H_

#include "lvgl.h"

typedef void (*ui_input_cb_t)(const char *text, bool accepted);

lv_obj_t *ui_create_keyboard_with_ta(lv_obj_t *parent, lv_group_t *group, const char *placeholder);
lv_obj_t *ui_attach_keyboard_to_ta(lv_obj_t *parent, lv_obj_t *target_ta, lv_group_t *group);
lv_obj_t *ui_create_modal_keyboard_input(lv_obj_t *parent, const char *title, ui_input_cb_t callback);

#endif // KEYBOARD_H_
