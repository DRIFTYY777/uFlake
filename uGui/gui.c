#include "gui.h"

#include "lvgl.h"

#include "lv_input.h"
#include "kernel.h"

/* Display hardware driver */
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_commands.h"

/* Shared LVGL variables for independent operation and multiples tasks and screens */
lv_display_t *disp = NULL;

lv_indev_t *g_keypad_indev = NULL;
lv_group_t *g_input_group = NULL;

SemaphoreHandle_t g_lvgl_mutex = NULL;
QueueHandle_t g_ui_queue = NULL;

/**
 * Get the current time in milliseconds.
 * @return The current time in milliseconds.
 */
static uint32_t my_tick_get_cb(void)
{
    return (esp_timer_get_time() / 1000);
}

/**
 * The LVGL port task.
 * @param arg The argument to pass to the task.
 */
static void lvgl_port_task(void *arg)
{
    while (1)
    {
        uint32_t time_till_next = 10;

        // Acquire lock before calling LVGL engine
        if (xSemaphoreTake(g_lvgl_mutex, portMAX_DELAY) == pdTRUE)
        {
            time_till_next = lv_timer_handler();
            xSemaphoreGive(g_lvgl_mutex);
        }

        if (time_till_next < 5)
            time_till_next = 5;
        vTaskDelay(pdMS_TO_TICKS(time_till_next));
    }
}

/* Flush callback function for LVGL */
static void my_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    // Retrieve the panel handle we attached to the display later on
    esp_lcd_panel_handle_t panel_handle = (esp_lcd_panel_handle_t)lv_display_get_user_data(disp);

    int offsetx1 = area->x1;
    int offsetx2 = area->x2;
    int offsety1 = area->y1;
    int offsety2 = area->y2;

    // Copy the rendered image to the display hardware
    esp_lcd_panel_draw_bitmap(panel_handle, offsetx1, offsety1, offsetx2 + 1, offsety2 + 1, px_map);

    lv_display_flush_ready(disp);
}

/**
 * Initialize the GUI.
 * @param panel The LCD panel handle.
 * @return The active screen object.
 */
lv_obj_t *init_gui(esp_lcd_panel_handle_t panel)
{
    g_lvgl_mutex = xSemaphoreCreateMutex(); // CREATE MUTEX FIRST

    lv_init();

    lv_tick_set_cb(my_tick_get_cb);

    disp = lv_display_create(H_RES, V_RES);
    lv_display_set_user_data(disp, panel);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565_SWAPPED);
    // rotate the display 90 degrees clockwise
    lv_display_set_rotation(disp, LV_DISPLAY_ROTATION_0);

    // Create an input device for LVGL
    g_keypad_indev = lv_indev_create();
    lv_indev_set_type(g_keypad_indev, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(g_keypad_indev, lv_input_read_cb);

    size_t draw_buffer_sz = (H_RES * V_RES / 10) * sizeof(uint16_t); // RGB565 = 2 bytes/pixel
    void *buf1 = heap_caps_malloc(draw_buffer_sz, MALLOC_CAP_DMA);
    void *buf2 = heap_caps_malloc(draw_buffer_sz, MALLOC_CAP_DMA); // 2nd buffer for parallel rendering/flushing

    // Assign buffers and render mode (Partial rendering is standard for small MCUs)
    lv_display_set_buffers(disp, buf1, buf2, draw_buffer_sz, LV_DISPLAY_RENDER_MODE_PARTIAL);

    // Attach the flush callback
    lv_display_set_flush_cb(disp, my_flush_cb);

    // create a new global group for keypad navigation
    g_input_group = lv_group_create();

    // Assign the keypad input device to the group for navigation
    lv_indev_set_group(g_keypad_indev, g_input_group);

    lv_obj_t *active_screen = lv_obj_create(NULL); // Create a new screen object

    // Return the active screen object to the caller
    return active_screen;
}

/**
 * Start the LVGL task.
 * @param arg The argument to pass to the task.
 */
void lvgl_task(void *arg)
{
    // Start the LVGL task that will handle rendering and timers
    uint32_t lv_pid = 0;
    uflake_process_create("LVGL Task", (process_entry_t)lvgl_port_task, NULL, 8192, PROCESS_PRIORITY_NORMAL, &lv_pid);
}

/**
 * Get the input group.
 * @return The input group.
 */
lv_group_t *input_group_get(void)
{
    return g_input_group;
}
