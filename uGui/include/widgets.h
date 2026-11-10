#if !defined(WIDGETS_H_)
#define WIDGETS_H_

#include "lvgl.h"


/* Message Box with Focus Lock & Auto-Restore */
void message_box(lv_obj_t *parent, lv_group_t *group, const char *title, const char *message);

#endif // WIDGETS_H_
