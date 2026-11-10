#ifndef FILE_EXPLORER_H
#define FILE_EXPLORER_H

#ifdef __cplusplus
extern "C"
{
#endif

#include "lvgl.h"

    typedef enum
    {
        FILE_EXPLORER_EVENT_FILE_SELECTED,
        FILE_EXPLORER_EVENT_FOLDER_OPENED,
        FILE_EXPLORER_EVENT_CLOSED
    } file_explorer_event_type_t;

    typedef struct
    {
        file_explorer_event_type_t event;
        const char *path;     // Full path to item
        const char *filename; // Name of file/folder
        bool is_dir;
    } file_explorer_event_data_t;

    typedef void (*file_explorer_cb_t)(file_explorer_event_data_t *event_data, void *user_data);

    typedef struct
    {
        lv_obj_t *container;
        lv_obj_t *path_label;
        lv_obj_t *file_list;
        lv_obj_t *status_label;
        char current_path[1024];
        file_explorer_cb_t cb;
        void *user_data;
    } file_explorer_t;

    /**
     * @brief Create a new File Explorer component (LVGL 9)
     * @param parent Parent object (e.g. lv_screen_active())
     * @param initial_path Initial directory (e.g. "/sdcard" or "/")
     * @return Handle to file explorer
     */
    file_explorer_t *file_explorer_create(lv_obj_t *parent, lv_group_t *input_group, const char *initial_path);

    /**
     * @brief Register callback for file/folder click events
     */
    void file_explorer_set_callback(file_explorer_t *explorer, file_explorer_cb_t cb, void *user_data);

    /**
     * @brief Navigate to a specific path
     */
    bool file_explorer_open_path(file_explorer_t *explorer, const char *path);

    /**
     * @brief Clean up and destroy the file explorer UI
     */
    void file_explorer_destroy(file_explorer_t *explorer);

#ifdef __cplusplus
}
#endif

#endif // FILE_EXPLORER_H