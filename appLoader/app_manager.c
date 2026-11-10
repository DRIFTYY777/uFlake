#include "app_manager.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"

#include "elf_loader.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "kernel.h"

#include "sdcard.h"
#include <dirent.h>
#include <sys/stat.h>
#include <elf.h>

static const char *TAG = "app_manager";

// app record
bool initialized = false;

static uint8_t app_count = 0;
app_descriptor_t app_records[MAX_APPS];

// create a mutex for thread safety
uflake_mutex_t *loader_mutex = NULL;

/**
 * @brief Parse .app_info metadata section from ELF binary on SD card
 */
static bool read_elf_metadata(const char *path, app_elf_metadata_t *out_meta)
{
    FILE *f = fopen(path, "rb");
    if (!f)
    {
        ESP_LOGE(TAG, "Failed to open ELF: %s", path);
        return false;
    }

    Elf32_Ehdr ehdr;
    if (fread(&ehdr, 1, sizeof(ehdr), f) != sizeof(ehdr) ||
        memcmp(ehdr.e_ident, ELFMAG, SELFMAG) != 0)
    {
        fclose(f);
        return false;
    }

    if (ehdr.e_shoff == 0 || ehdr.e_shnum == 0 || ehdr.e_shstrndx >= ehdr.e_shnum)
    {
        fclose(f);
        return false;
    }

    // Read String Table Section Header
    Elf32_Shdr strtab_shdr;
    fseek(f, (long)ehdr.e_shoff + (ehdr.e_shstrndx * sizeof(Elf32_Shdr)), SEEK_SET);
    if (fread(&strtab_shdr, 1, sizeof(Elf32_Shdr), f) != sizeof(Elf32_Shdr))
    {
        fclose(f);
        return false;
    }

    // Iterate through sections looking for .app_info
    Elf32_Shdr shdr;
    for (int i = 0; i < ehdr.e_shnum; i++)
    {
        fseek(f, (long)ehdr.e_shoff + (i * sizeof(Elf32_Shdr)), SEEK_SET);
        if (fread(&shdr, 1, sizeof(Elf32_Shdr), f) != sizeof(Elf32_Shdr))
            break;

        char sec_name[32] = {0};
        fseek(f, (long)strtab_shdr.sh_offset + shdr.sh_name, SEEK_SET);
        fread(sec_name, 1, sizeof(sec_name) - 1, f);

        if (strcmp(sec_name, ".app_info") == 0)
        {
            fseek(f, (long)shdr.sh_offset, SEEK_SET);
            size_t read_bytes = fread(out_meta, 1, sizeof(app_elf_metadata_t), f);
            fclose(f);
            return (read_bytes == sizeof(app_elf_metadata_t));
        }
    }

    fclose(f);
    return false;
}

/**
 * @brief Register all .elf apps found on the SD card
 */
void reg_sd_apps()
{
    DIR *dir = opendir(APP_PATH);
    if (dir == NULL)
    {
        ESP_LOGE(TAG, "Failed to open directory: %s", APP_PATH);
        return;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL)
    {
        if (entry->d_type == DT_REG && strstr(entry->d_name, ".elf") != NULL)
        {
            char app_path[sizeof(APP_PATH) + 256];

            snprintf(app_path, sizeof(app_path), "%s%s", APP_PATH, entry->d_name);

            app_descriptor_t elf_app = {0};
            strncpy(elf_app.path, app_path, APP_PATH_MAX - 1);
            elf_app.type = APP_EXTERNAL;
            elf_app.priority = 5;

            // Attempt to read metadata from ELF header
            app_elf_metadata_t meta;
            if (read_elf_metadata(app_path, &meta))
            {
                elf_app.name = strdup(meta.name);
                strncpy(elf_app.icon, meta.icon, sizeof(elf_app.icon) - 1);
                elf_app.subtype = (app_subtype_t)meta.subtype;
                elf_app.category = (app_category_t)meta.category;
                elf_app.stack_size = meta.stack_size;
                ESP_LOGI(TAG, "Loaded metadata for '%s' (Subtype: %s)",
                         elf_app.name, (elf_app.subtype == GUI) ? "GUI" : "CLI");
            }
            else
            {
                // Fallback defaults if .app_info section is missing
                char *base_name = strdup(entry->d_name);
                size_t len = strlen(base_name);
                if (len >= 4)
                    base_name[len - 4] = '\0';

                elf_app.name = base_name;
                elf_app.category = OTHER;
                elf_app.subtype = CLI;
                elf_app.stack_size = 4096; // default stack size
                strncpy(elf_app.icon, APP_DEFAULT_ICON, sizeof(elf_app.icon) - 1);
            }

            register_app(&elf_app);
        }
    }
    closedir(dir);
}

/**
 * @brief Initialize the app manager, including mutex, ELF loader, and app loader
 * @param input_group The input group for the app loader
 */
void app_manager_init(lv_group_t *input_group)
{
    if (initialized)
    {
        ESP_LOGW(TAG, "App manager already initialized");
        return;
    }

    // Create mutex for thread safety
    if (uflake_mutex_create(&loader_mutex) != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Failed to create mutex");
        return;
    }

    // Initialize the ELF loader
    init_elf_loader();

    // Initialize the app loader with the active screen
    init_app_loader(input_group);

    // mark as initialized
    initialized = true;

    /* get the all registered apps from the SD card */
    reg_sd_apps();

    ESP_LOGI(TAG, "App manager initialized");
}

/**
 * @brief Register a new app with the app manager
 * @param app_desc Pointer to the app descriptor
 * @return The ID of the registered app, or 0 if registration failed
 */
uint32_t register_app(app_descriptor_t *app_desc)
{
    if (!initialized || app_count >= MAX_APPS || app_desc->name[0] == '\0')
    {
        ESP_LOGE(TAG, "App manager not initialized or max apps reached");
        return 0;
    }

    // Lock the mutex for thread safety
    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK) // Lock mutex for thread safety
    {
        return 0;
    }

    // Copy the app descriptor into the records
    app_descriptor_t *new_app = &app_records[app_count];
    *new_app = *app_desc;
    app_count++;

    // apply default values if not set
    if (new_app->path[0] == '\0')
    {
        strncpy(new_app->path, APP_PATH, APP_PATH_MAX - 1);
        new_app->path[APP_PATH_MAX - 1] = '\0'; // ensure null termination
    }

    if (new_app->icon[0] == '\0')
    {
        strncpy(new_app->icon, APP_DEFAULT_ICON, APP_ICON_MAX - 1);
        new_app->icon[APP_ICON_MAX - 1] = '\0'; // ensure null termination
    }

    // RTOS task parameters: stack size and priority
    if (new_app->stack_size == 0)
    {
        new_app->stack_size = 4096; // default stack size of 4KB
    }
    if (new_app->priority == 0)
    {
        new_app->priority = 5;
    }

    // make sure the app state is initialized to STOPPED
    new_app->state = STOPPED;

    // print app name
    ESP_LOGI(TAG, "Registered app: %s", new_app->name);

    // Unlock the mutex
    uflake_mutex_unlock(loader_mutex);

    // return device id
    return app_count - 1; // return the index of the newly registered app
}

/**
 * @brief Unregister an app from the app manager
 * @param app_id The ID of the app to unregister
 */
void unregister_app(uint32_t app_id)
{
    if (!initialized || app_id >= app_count)
    {
        ESP_LOGE(TAG, "App manager not initialized or invalid app ID");
        return;
    }

    // Lock the mutex for thread safety
    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK)
    {
        return;
    }
    app_records[app_id] = (app_descriptor_t){0}; // reset the app record
    ESP_LOGI(TAG, "Unregistered app ID: %u", app_id);

    // Unlock the mutex
    uflake_mutex_unlock(loader_mutex);
}

/**
 * @brief Get the count of registered apps
 * @return The number of registered apps
 */
uint32_t get_app_count(void)
{
    if (!initialized)
    {
        ESP_LOGE(TAG, "App manager not initialized");
        return 0;
    }

    // Lock the mutex for thread safety
    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK)
    {
        return 0;
    }
    uint32_t count = app_count;
    // Unlock the mutex
    uflake_mutex_unlock(loader_mutex);

    return count;
}

/**
 * @brief Get the name of a registered app
 * @param app_id The ID of the app
 * @return Pointer to the app name, or NULL if the app is not found
 */
char *get_app_name(uint32_t app_id)
{
    if (!initialized || app_id >= app_count)
    {
        ESP_LOGE(TAG, "App manager not initialized or invalid app ID");
        return NULL;
    }

    // Lock the mutex for thread safety
    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK)
    {
        return NULL;
    }
    char *name = app_records[app_id].name;
    // Unlock the mutex
    uflake_mutex_unlock(loader_mutex);

    return name;
}

/**
 * @brief Get the name of the currently running app
 * @return Pointer to the app name, or NULL if no app is running
 */
char *get_running_app_name(void)
{
    // return the name of the currently running app, or NULL if no app is running
    if (!initialized)
    {
        ESP_LOGE(TAG, "App manager not initialized");
        return NULL;
    }

    // Lock the mutex for thread safety
    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK)
    {
        return NULL;
    }

    for (uint32_t i = 0; i < app_count; i++)
    {
        if (app_records[i].state == RUNNING)
        {
            // Unlock the mutex
            uflake_mutex_unlock(loader_mutex);
            return app_records[i].name;
        }
    }

    // Unlock the mutex
    uflake_mutex_unlock(loader_mutex);
    return NULL; // no app is running
}

/**
 * @brief Get the count of registered apps
 * @return The number of registered apps
 */
uint32_t get_registered_app_count(void)
{
    if (!initialized)
    {
        ESP_LOGE(TAG, "App manager not initialized");
        return 0;
    }

    // Lock the mutex for thread safety
    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK)
    {
        return 0;
    }
    uint32_t count = app_count;
    // Unlock the mutex
    uflake_mutex_unlock(loader_mutex);

    return count;
}

/**
 * @brief Get a pointer to a registered app
 * @param index The index of the app
 * @return Pointer to the app descriptor, or NULL if the app is not found
 */
app_descriptor_t *get_registered_app(uint32_t index)
{
    if (!initialized || index >= app_count)
    {
        ESP_LOGE(TAG, "App manager not initialized or invalid app index");
        return NULL;
    }

    // Lock the mutex for thread safety
    if (uflake_mutex_lock(loader_mutex, 100) != UFLAKE_OK)
    {
        return NULL;
    }
    app_descriptor_t *app = &app_records[index];
    // Unlock the mutex
    uflake_mutex_unlock(loader_mutex);

    return app;
}