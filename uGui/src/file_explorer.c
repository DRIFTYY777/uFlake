#include "file_explorer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>

typedef struct
{
    file_explorer_t *explorer;
    char item_name[256];
    bool is_dir;
} file_item_user_data_t;

static void refresh_dir_list(file_explorer_t *explorer);
static void item_click_event_cb(lv_event_t *e);
static void back_btn_event_cb(lv_event_t *e);

// Helper function to safely join paths without triggering GCC format-truncation errors
static void join_path(char *dest, size_t dest_size, const char *base, const char *name)
{
    if (strcmp(base, "/") == 0)
    {
        strlcpy(dest, "/", dest_size);
        strlcat(dest, name, dest_size);
    }
    else
    {
        strlcpy(dest, base, dest_size);
        strlcat(dest, "/", dest_size);
        strlcat(dest, name, dest_size);
    }
}

file_explorer_t *file_explorer_create(lv_obj_t *parent, lv_group_t *input_group, const char *initial_path)
{
    if (!parent)
        parent = lv_screen_active();

    file_explorer_t *explorer = (file_explorer_t *)malloc(sizeof(file_explorer_t));
    if (!explorer)
        return NULL;

    memset(explorer, 0, sizeof(file_explorer_t));
    strlcpy(explorer->current_path, initial_path ? initial_path : "/", sizeof(explorer->current_path));

    // Main Outer Container (Flex Column)
    explorer->container = lv_obj_create(parent);
    lv_obj_set_size(explorer->container, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(explorer->container, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(explorer->container, 4, 0);
    lv_obj_set_style_pad_gap(explorer->container, 4, 0);

    // Header Bar (Flex Row)
    lv_obj_t *header = lv_obj_create(explorer->container);
    lv_obj_set_width(header, lv_pct(100));
    lv_obj_set_height(header, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(header, 4, 0);

    // Back Button
    lv_obj_t *back_btn = lv_button_create(header);
    lv_obj_t *back_label = lv_label_create(back_btn);
    lv_label_set_text(back_label, LV_SYMBOL_LEFT " Up");
    lv_obj_add_event_cb(back_btn, back_btn_event_cb, LV_EVENT_CLICKED, explorer);

    // Current Path Label
    explorer->path_label = lv_label_create(header);
    lv_label_set_text(explorer->path_label, explorer->current_path);
    lv_label_set_long_mode(explorer->path_label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_flex_grow(explorer->path_label, 1);

    // File List
    explorer->file_list = lv_list_create(explorer->container);
    lv_obj_set_width(explorer->file_list, lv_pct(100));
    lv_obj_set_flex_grow(explorer->file_list, 1);

    // Footer Status Bar
    explorer->status_label = lv_label_create(explorer->container);
    lv_obj_set_width(explorer->status_label, lv_pct(100));
    lv_label_set_text(explorer->status_label, "Ready");
    lv_obj_set_style_text_color(explorer->status_label, lv_palette_main(LV_PALETTE_GREY), 0);

    // add input group for navigation if provided
    if (input_group)
    {
        lv_group_remove_all_objs(input_group);
        lv_group_set_wrap(input_group, true);
        lv_group_add_obj(input_group, back_btn);
        lv_group_add_obj(input_group, explorer->file_list);
    }

    // Initial Population
    refresh_dir_list(explorer);

    return explorer;
}

void file_explorer_set_callback(file_explorer_t *explorer, file_explorer_cb_t cb, void *user_data)
{
    if (!explorer)
        return;
    explorer->cb = cb;
    explorer->user_data = user_data;
}

bool file_explorer_open_path(file_explorer_t *explorer, const char *path)
{
    if (!explorer || !path)
        return false;

    strlcpy(explorer->current_path, path, sizeof(explorer->current_path));
    refresh_dir_list(explorer);
    return true;
}

static void refresh_dir_list(file_explorer_t *explorer)
{
    // Clear existing list items
    lv_obj_clean(explorer->file_list);
    lv_label_set_text(explorer->path_label, explorer->current_path);

    DIR *dir = opendir(explorer->current_path);
    if (!dir)
    {
        lv_label_set_text(explorer->status_label, "Error: Cannot open directory");
        return;
    }

    struct dirent *entry;
    uint32_t count = 0;

    while ((entry = readdir(dir)) != NULL)
    {
        // Skip "." and ".."
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
        {
            continue;
        }

        char full_item_path[1024];
        join_path(full_item_path, sizeof(full_item_path), explorer->current_path, entry->d_name);

        bool is_dir = false;

#if defined(DT_DIR)
        if (entry->d_type == DT_DIR)
        {
            is_dir = true;
        }
        else if (entry->d_type == DT_UNKNOWN)
#endif
        {
            struct stat st;
            if (stat(full_item_path, &st) == 0 && S_ISDIR(st.st_mode))
            {
                is_dir = true;
            }
        }

        // Add to list UI
        const char *icon = is_dir ? LV_SYMBOL_ENVELOPE : LV_SYMBOL_FILE;
        lv_obj_t *btn = lv_list_add_button(explorer->file_list, icon, entry->d_name);

        file_item_user_data_t *item_data = (file_item_user_data_t *)malloc(sizeof(file_item_user_data_t));
        if (item_data)
        {
            item_data->explorer = explorer;
            item_data->is_dir = is_dir;
            strlcpy(item_data->item_name, entry->d_name, sizeof(item_data->item_name));

            // Attach click event
            lv_obj_add_event_cb(btn, item_click_event_cb, LV_EVENT_CLICKED, item_data);
            // Auto-clean allocated user_data when button object is deleted
            lv_obj_add_event_cb(btn, (lv_event_cb_t)free, LV_EVENT_DELETE, item_data);
        }

        count++;
    }

    closedir(dir);

    char status_buf[64];
    snprintf(status_buf, sizeof(status_buf), "Items: %lu", (unsigned long)count);
    lv_label_set_text(explorer->status_label, status_buf);
}

static void item_click_event_cb(lv_event_t *e)
{
    file_item_user_data_t *item_data = (file_item_user_data_t *)lv_event_get_user_data(e);
    if (!item_data || !item_data->explorer)
        return;

    file_explorer_t *explorer = item_data->explorer;

    char new_path[1024];
    join_path(new_path, sizeof(new_path), explorer->current_path, item_data->item_name);

    if (item_data->is_dir)
    {
        // Navigate inside directory
        strlcpy(explorer->current_path, new_path, sizeof(explorer->current_path));
        refresh_dir_list(explorer);

        if (explorer->cb)
        {
            file_explorer_event_data_t evt = {
                .event = FILE_EXPLORER_EVENT_FOLDER_OPENED,
                .path = explorer->current_path,
                .filename = item_data->item_name,
                .is_dir = true};
            explorer->cb(&evt, explorer->user_data);
        }
    }
    else
    {
        // File selected callback
        if (explorer->cb)
        {
            file_explorer_event_data_t evt = {
                .event = FILE_EXPLORER_EVENT_FILE_SELECTED,
                .path = new_path,
                .filename = item_data->item_name,
                .is_dir = false};
            explorer->cb(&evt, explorer->user_data);
        }
    }
}

static void back_btn_event_cb(lv_event_t *e)
{
    file_explorer_t *explorer = (file_explorer_t *)lv_event_get_user_data(e);
    if (!explorer)
        return;

    if (strcmp(explorer->current_path, "/") == 0 || strlen(explorer->current_path) == 0)
    {
        return; // Already at root
    }

    // Find last '/' and truncate
    char *last_slash = strrchr(explorer->current_path, '/');
    if (last_slash)
    {
        if (last_slash == explorer->current_path)
        {
            // Root level
            explorer->current_path[1] = '\0';
        }
        else
        {
            *last_slash = '\0';
        }
        refresh_dir_list(explorer);
    }
}

void file_explorer_destroy(file_explorer_t *explorer)
{
    if (!explorer)
        return;

    if (lv_obj_is_valid(explorer->container))
    {
        lv_obj_delete(explorer->container);
    }

    free(explorer);
}