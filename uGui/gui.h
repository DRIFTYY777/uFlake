#ifndef _GUI_H_
#define _GUI_H_

#include "lvgl.h"
#include "esp_lcd_panel_io.h"

#ifdef __cplusplus
extern "C"
{
#endif

#include "widgets.h"
#include "keyboard.h"
#include "theme.h"
#include "file_explorer.h"

#define H_RES 320
#define V_RES 240

    /**
     * Initialize the GUI.
     * @param panel The LCD panel handle.
     * @return The active screen object.
     */
    lv_obj_t *init_gui(esp_lcd_panel_handle_t panel);
    /**
     * Get the input group.
     * @return The input group.
     */
    lv_group_t *input_group_get(void);
    /**
     * Start the LVGL task.
     * @param arg The argument to pass to the task.
     */
    void lvgl_task(void *arg);

#ifdef __cplusplus
}
#endif

#endif