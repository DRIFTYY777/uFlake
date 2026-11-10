#include "app_loader.h"
#include "esp_log.h"
#include "lvgl.h"

#include "elf_loader.h"

static const char *TAG = "app_loader";

#define APP_EVENT_QUEUE_SIZE 16

/* GUI APP TRACKING */
lv_obj_t *active_scr = NULL;
lv_group_t *_input_group = NULL;
static lv_obj_t *active_app_screen = NULL;
static uint32_t active_gui_app_id = UINT32_MAX;

/* CLI APP TRACKING */
static QueueHandle_t app_event_queue = NULL;
typedef struct
{
    char name[APP_NAME_MAX_LEN];
    process_state_t state;
    uint32_t pid;
} app_update_evt_t;

// private functions declared
static void load_app_internal(uint32_t app_id);
static void close_app_internal(uint32_t app_id);

/**
 * @brief Task that updates cli app states based on events
 */
void app_updater_task(void *arg)
{
    app_update_evt_t evt;

    while (1)
    {
        // Block indefinitely until an event arrives in the queue
        if (xQueueReceive(app_event_queue, &evt, portMAX_DELAY) == pdTRUE)
        {
            if (uflake_mutex_lock(loader_mutex, 100) == UFLAKE_OK)
            {
                for (int i = 0; i < MAX_APPS; i++)
                {
                    if (app_records[i].name != NULL && app_records[i].name[0] != '\0' && strcmp(app_records[i].name, evt.name) == 0)
                    {
                        switch (evt.state)
                        {
                        case PROCESS_STATE_RUNNING:
                            app_records[i].state = RUNNING;
                            printf("App '%s' is now RUNNING\n", app_records[i].name);
                            break;
                        case PROCESS_STATE_BLOCKED:
                            app_records[i].state = PAUSED;
                            printf("App '%s' is now PAUSED\n", app_records[i].name);
                            break;
                        case PROCESS_STATE_TERMINATED:
                            app_records[i].state = STOPPED;
                            printf("App '%s' is now STOPPED\n", app_records[i].name);
                            break;
                        default:
                            break;
                        }
                        break;
                    }
                }
                uflake_mutex_unlock(loader_mutex);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(50)); // Small delay to prevent tight loop if queue is empty
    }
}

/**
 * @brief Scheduler event callback pushing events into the RTOS queue
 */
static void app_loader_scheduler_event_cb(uint32_t pid, const char *name, process_state_t state, void *user_data)
{
    if (name == NULL || name[0] == '\0' || app_event_queue == NULL)
    {
        return;
    }

    // Build the event struct locally
    app_update_evt_t evt;
    evt.pid = pid;
    evt.state = state;
    strncpy(evt.name, name, APP_NAME_MAX_LEN - 1);
    evt.name[APP_NAME_MAX_LEN - 1] = '\0';

    // Send the event to the queue with a timeout of 0 (non-blocking)
    xQueueSend(app_event_queue, &evt, 0);
}

/**
 * @brief Initialize the app loader
 * @param input_group The input group for GUI apps
 */
void init_app_loader(lv_group_t *input_group)
{
    // Create a queue capable of holding 10 events
    app_event_queue = xQueueCreate(10, sizeof(app_update_evt_t));

    // pass the input group to the app loader for GUI apps
    _input_group = input_group;

    // Create the background task using raw FreeRTOS so it doesn't trigger its own scheduler events
    xTaskCreate(app_updater_task, "app_updater_tsk", 4096, NULL, 5, NULL);

    // set the scheduler event callback to handle process state changes
    uflake_scheduler_set_event_callback(app_loader_scheduler_event_cb, NULL);

    ESP_LOGI(TAG, "App loader initialized and bound to scheduler events");
}

/**
 * @brief Load an application internally
 * @param app_id The ID of the application to load
 */
static void load_app_internal(uint32_t app_id)
{
    if (app_id >= MAX_APPS)
        return;

    app_descriptor_t *app = &app_records[app_id];

    if (app->name == NULL || app->name[0] == '\0')
    {
        ESP_LOGE(TAG, "Invalid app record: %" PRIu32, app_id);
        return;
    }

    ESP_LOGI(TAG, "Loading app: %s", app->name);

    if (app->type == APP_EXTERNAL)
    {
        if (app->subtype == GUI)
        {
            if (active_gui_app_id != UINT32_MAX && active_gui_app_id != app_id)
            {
                close_app_internal(active_gui_app_id);
            }

            // Ensure active_scr is bound if not already set
            if (active_scr == NULL)
            {
                active_scr = lv_scr_act(); // Use lv_screen_active() if using LVGL v9
            }

            active_gui_app_id = app_id;
            active_app_screen = lv_obj_create(active_scr);
            lv_scr_load(active_app_screen);

            // Use %p directly without manual "0x" prefix
            char scr_str[20], grp_str[20];
            snprintf(scr_str, sizeof(scr_str), "%p", (void *)active_app_screen);
            snprintf(grp_str, sizeof(grp_str), "%p", (void *)_input_group);

            char *argv[] = {app->path, scr_str, grp_str, NULL};
            bool result = run_elf_sd_with_args(app->path, 3, argv);

            app->state = result ? RUNNING : ERROR;
            return;
        }
        else // CLI ELF
        {
            // char *argv[] = {app->path, NULL};
            // bool result = run_elf_sd_with_args(app->path, 1, argv);
            // app->state = result ? RUNNING : ERROR;
            // return;

            // pass the run_elf_sd_with_args function to the uflake_process_create function to create a new process for the CLI app
            uint32_t cli_pid = 0;
            bool result = uflake_process_create(app->name, (process_entry_t)run_elf_sd_with_args, (void *)app->path, app->stack_size, app->priority, &cli_pid);

            if (result != UFLAKE_OK)
            {
                ESP_LOGE(TAG, "Failed to create process for CLI app: %s", app->name);
                app->state = ERROR;
                return;
            }
            else
            {
                ESP_LOGI(TAG, "CLI app '%s' is now RUNNING with PID: %" PRIu32, app->name, cli_pid);
                app->state = RUNNING;
            }

            return;
        }
    }

    if (app->subtype == GUI)
    {
        if (app->entry_gui == NULL)
        {
            app->state = ERROR;
            ESP_LOGE(TAG, "GUI entry point is NULL: %s", app->name);
            return;
        }

        /*
         * If another GUI application is active,
         * close it before starting this one.
         */
        if (active_gui_app_id != UINT32_MAX && active_gui_app_id != app_id)
        {
            ESP_LOGI(TAG, "Closing current GUI app: %s", app_records[active_gui_app_id].name);

            close_app_internal(active_gui_app_id);
        }

        /*
         * Now this app becomes the only active GUI app.
         */
        active_gui_app_id = app_id;
        app->state = RUNNING;

        /*
         * Create screen for this application.
         */
        active_app_screen = lv_obj_create(active_scr);
        lv_scr_load(active_app_screen);

        /*
         * Give the application its screen and input group.
         */
        app->entry_gui(active_app_screen, _input_group);
        ESP_LOGI(TAG, "GUI app '%s' is now RUNNING", app->name);
        return;
    }

    // If the app is a CLI app, create a new process for it
    if (app->subtype == CLI)
    {
        if (app->entry_cli == NULL)
        {
            app->state = ERROR;
            ESP_LOGE(TAG, "CLI entry point is NULL: %s", app->name);
            return;
        }
        uint32_t cli_pid = 0;
        bool result = uflake_process_create(app->name, (process_entry_t)app->entry_cli, NULL, app->stack_size, app->priority, &cli_pid);
        if (result != UFLAKE_OK)
        {
            ESP_LOGE(TAG, "Failed to create process for CLI app: %s", app->name);
            app->state = ERROR;
            return;
        }
        else
        {
            ESP_LOGI(TAG, "CLI app '%s' is now RUNNING with PID: %" PRIu32, app->name, cli_pid);
            app->state = RUNNING;
        }
    }
}

/**
 * @brief Close an application internally
 * @param app_id The ID of the application to close
 */
static void close_app_internal(uint32_t app_id)
{
    if (app_id >= MAX_APPS)
        return;

    app_descriptor_t *app = &app_records[app_id];

    if (app->state != RUNNING && app->state != PAUSED)
    {
        return;
    }

    ESP_LOGI(TAG, "Closing app: %s", app->name);

    if (app->subtype == GUI)
    {
        /* Let the application clean itself up */
        if (app->exit != NULL)
        {
            app->exit();
        }

        /* Remove all objects from the shared input group */
        if (_input_group != NULL)
        {
            lv_group_remove_all_objs(_input_group);
        }

        /* Return to base screen */
        if (active_scr != NULL)
        {
            lv_scr_load(active_scr);
        }

        /* Delete application screen */
        if (active_app_screen != NULL)
        {
            lv_obj_delete(active_app_screen);
            active_app_screen = NULL;
        }

        /* Mark application stopped */
        app->state = STOPPED;

        /* No GUI app is active now */
        if (active_gui_app_id == app_id)
        {
            active_gui_app_id = UINT32_MAX;
        }

        ESP_LOGI(TAG, "GUI app '%s' stopped", app->name);
    }
    else if (app->subtype == CLI)
    {
        uflake_process_terminate(app_id);
        app->state = STOPPED;
    }
}

/**
 * @brief Load an application
 * @param app_id The ID of the application to load
 */
void load_app(uint32_t app_id)
{
    if (app_id >= MAX_APPS)
        return;

    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Failed to lock loader mutex");
        return;
    }

    // Check if the app record is valid soo that way mutex is not held for too long
    bool valid = false;

    if (app_records[app_id].name != NULL && app_records[app_id].name[0] != '\0')
    {
        valid = true;
    }

    uflake_mutex_unlock(loader_mutex);

    if (!valid)
    {
        ESP_LOGE(TAG, "Invalid app ID: %" PRIu32, app_id);
        return;
    }

    load_app_internal(app_id);
}

/**
 * @brief Close an application
 * @param app_id The ID of the application to close
 */
void close_app(uint32_t app_id)
{
    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK)
        return;
    close_app_internal(app_id);
    uflake_mutex_unlock(loader_mutex);
}

/**
 * @brief Load an application by name
 * @param app_name The name of the application to load
 */
void load_app_by_name(char *app_name)
{
    if (app_name == NULL)
        return;

    uint32_t app_id = UINT32_MAX;

    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Failed to lock loader mutex");
        return;
    }

    for (uint32_t i = 0; i < MAX_APPS; i++)
    {
        if (app_records[i].name != NULL && app_records[i].name[0] != '\0' && strcmp(app_records[i].name, app_name) == 0)
        {
            app_id = i;
            break;
        }
    }

    uflake_mutex_unlock(loader_mutex);

    if (app_id == UINT32_MAX)
    {
        ESP_LOGE(TAG, "App with name '%s' not found", app_name);
        return;
    }

    // IMPORTANT: mutex is NOT held here
    load_app_internal(app_id);
}

/**
 * @brief Close an application by name
 * @param app_name The name of the application to close
 */
void close_app_by_name(char *app_name)
{
    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK)
        return;

    for (uint32_t i = 0; i < MAX_APPS; i++)
    {
        if (strcmp(app_records[i].name, app_name) == 0)
        {
            close_app_internal(i);
            uflake_mutex_unlock(loader_mutex);
            return;
        }
    }

    ESP_LOGE(TAG, "App with name '%s' not found", app_name);
    uflake_mutex_unlock(loader_mutex);
}

/**
 * @brief Exit the current application
 */
void exit_app(void)
{
    uint32_t app_id = active_gui_app_id;

    if (app_id == UINT32_MAX)
    {
        return;
    }

    close_app_internal(app_id);

    /*
     * Return to launcher.
     */
    load_app_by_name("App Launcher");
}