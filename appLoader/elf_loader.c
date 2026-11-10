#include "elf_loader.h"
#include "esp_elf.h"
#include "app_types.h"

#include "esp_log.h"

static const char *TAG = "elf_loader";

// register all symbols from the host application, so that they can be used by the loaded ELF application
extern void host_register_all_symbols(void);

// Define the symbols to be exported to the ELF application
const struct esp_elfsym elfsyms[] = {
    ESP_ELFSYM_EXPORT(strtoul)};

void init_elf_loader(void)
{
    esp_elf_register_symbol(elfsyms);
    host_register_all_symbols();
}

elf_file_t *load_elf_from_sd(const char *filename)
{
    elf_file_t *file = (elf_file_t *)malloc(sizeof(elf_file_t));
    if (!file)
    {
        ESP_LOGE(TAG, "Failed to allocate memory for elf_file_t");
        return NULL;
    }

    int ret = esp_elf_open(file, filename);
    if (ret != 0)
    {
        ESP_LOGE(TAG, "Failed to open ELF file: %s", filename);
        free(file);
        return NULL;
    }

    ESP_LOGI(TAG, "ELF file loaded successfully: %s", filename);
    return file;
}

bool run_elf(elf_file_t *file)
{
    if (!file || !file->payload || file->size == 0)
    {
        ESP_LOGE(TAG, "Invalid ELF file");
        return false;
    }

    esp_elf_t elf;
    int ret = esp_elf_init(&elf);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to initialize ELF object");
        return false;
    }

    ret = esp_elf_relocate(&elf, file->payload);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to relocate ELF data");
        esp_elf_deinit(&elf);
        return false;
    }

    // Prepare arguments for the ELF application
    const char *argv[] = {"app", NULL};
    int argc = 1;

    ret = esp_elf_request(&elf, 0, argc, (char **)argv);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to request ELF execution");
        esp_elf_deinit(&elf);
        return false;
    }

    ESP_LOGI(TAG, "ELF application started successfully");

    // Clean up
    esp_elf_deinit(&elf);
    return true;
}

bool run_elf_with_args(elf_file_t *file, int argc, char **argv)
{

    if (!file || !file->payload || file->size == 0)
    {
        ESP_LOGE(TAG, "Invalid ELF file");
        return false;
    }

    esp_elf_t elf;
    int ret = esp_elf_init(&elf);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to initialize ELF object");
        return false;
    }

    ret = esp_elf_relocate(&elf, file->payload);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to relocate ELF data");
        esp_elf_deinit(&elf);
        return false;
    }

    ret = esp_elf_request(&elf, 0, argc, argv);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to request ELF execution");
        esp_elf_deinit(&elf);
        return false;
    }

    ESP_LOGI(TAG, "ELF application started successfully");
    esp_elf_deinit(&elf);
    return true;
}

bool run_elf_sd_with_args(const char *elf_path, int argc, char **argv)
{
    if (elf_path[0] == '/')
    {
        elf_path++;
    }

    elf_file_t *elf_file = load_elf_from_sd(elf_path);
    if (elf_file)
    {
        bool result = run_elf_with_args(elf_file, argc, argv);
        esp_elf_close(elf_file);
        free(elf_file);
        return result;
    }

    ESP_LOGE(TAG, "Failed to load ELF file from SD card: %s", elf_path);
    return false;
}

bool run_elf_sd(const char *elf_path)
{
    char *argv[] = {"app", NULL};
    return run_elf_sd_with_args(elf_path, 1, argv);
}
