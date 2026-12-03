#ifndef WIDGETS_H_
#define WIDGETS_H_

#include "lvgl.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /**
     * @brief Callback invoked when a modal message box closes.
     * @param btn_index 0 for btn1, 1 for btn2, or -1 if dismissed via Back (ESC)
     * @param user_data Optional user context passed to message_box_show()
     */
    typedef void (*msgbox_result_cb_t)(int btn_index, void *user_data);

    /**
     * @brief Show a modal overlay message box on lv_layer_top() with automatic keypad focus lock & restore.
     *
     * - Pass btn1_text = NULL and btn2_text = NULL for an info/error alert dismissed by pressing Back (LV_KEY_ESC).
     * - Pass 1 or 2 button labels (e.g., "Retry", "Cancel") to let the user navigate with Left/Right/Up/Down and confirm with OK.
     *
     * @param app_group  The active app's input group to restore when closed (can be NULL to auto-detect from keypad indev)
     * @param title      Header title text
     * @param message    Body text
     * @param btn1_text  First button label, or NULL for buttonless Back-to-close mode
     * @param btn2_text  Second button label, or NULL for single/zero buttons
     * @param cb         Optional callback fired on button click or Back dismissal (can be NULL)
     * @param user_data  Optional user pointer forwarded to cb
     * @return Pointer to the created lv_msgbox object
     */
    lv_obj_t *message_box_show(lv_group_t *app_group,
                               const char *title,
                               const char *message,
                               const char *btn1_text,
                               const char *btn2_text,
                               msgbox_result_cb_t cb,
                               void *user_data);

    /**
     * @brief Convenience wrapper compatible with existing 4-argument calls (buttonless, Back closes).
     */
    void message_box(lv_obj_t *parent, lv_group_t *group, const char *title, const char *message);

    /**
     * @brief Programmatically close any currently active modal message box and restore app focus.
     */
    void message_box_close_active(void);

#ifdef __cplusplus
}
#endif

#endif // WIDGETS_H_