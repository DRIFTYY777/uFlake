#include "memory_manager.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "string.h"
#include "soc/soc_caps.h"
#include "esp_memory_utils.h"

static const char *TAG = "MEM_MGR";
static SemaphoreHandle_t memory_mutex = NULL;

static uflake_mem_stats_t mem_stats[3] = {
    {.total_size = 0, .free_size = 0, .used_size = 0, .largest_free_block = 0, .allocations = 0, .deallocations = 0},
    {.total_size = 0, .free_size = 0, .used_size = 0, .largest_free_block = 0, .allocations = 0, .deallocations = 0},
    {.total_size = 0, .free_size = 0, .used_size = 0, .largest_free_block = 0, .allocations = 0, .deallocations = 0}};

uflake_result_t uflake_memory_init(void)
{
    memory_mutex = xSemaphoreCreateMutex();
    if (!memory_mutex)
    {
        ESP_LOGE(TAG, "Failed to create memory mutex");
        return UFLAKE_ERROR_MEMORY;
    }

    // Initialize statistics
    mem_stats[UFLAKE_MEM_INTERNAL].total_size = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
    mem_stats[UFLAKE_MEM_INTERNAL].free_size = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    mem_stats[UFLAKE_MEM_INTERNAL].largest_free_block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);

    mem_stats[UFLAKE_MEM_SPIRAM].total_size = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    mem_stats[UFLAKE_MEM_SPIRAM].free_size = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    mem_stats[UFLAKE_MEM_SPIRAM].largest_free_block = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);

    mem_stats[UFLAKE_MEM_DMA].total_size = heap_caps_get_total_size(MALLOC_CAP_DMA);
    mem_stats[UFLAKE_MEM_DMA].free_size = heap_caps_get_free_size(MALLOC_CAP_DMA);
    mem_stats[UFLAKE_MEM_DMA].largest_free_block = heap_caps_get_largest_free_block(MALLOC_CAP_DMA);

    ESP_LOGI(TAG, "=== Memory Manager Initialized ===");
    ESP_LOGI(TAG, "Internal RAM: Total=%u Free=%u",
             (unsigned)mem_stats[UFLAKE_MEM_INTERNAL].total_size,
             (unsigned)mem_stats[UFLAKE_MEM_INTERNAL].free_size);

    if (mem_stats[UFLAKE_MEM_SPIRAM].total_size > 0)
    {
        ESP_LOGI(TAG, "PSRAM (SPIRAM): Total=%u Free=%u",
                 (unsigned)mem_stats[UFLAKE_MEM_SPIRAM].total_size,
                 (unsigned)mem_stats[UFLAKE_MEM_SPIRAM].free_size);
    }

    ESP_LOGI(TAG, "DMA-capable RAM: Total=%u Free=%u",
             (unsigned)mem_stats[UFLAKE_MEM_DMA].total_size,
             (unsigned)mem_stats[UFLAKE_MEM_DMA].free_size);

    return UFLAKE_OK;
}

void *uflake_malloc(size_t size, uflake_mem_type_t type)
{
    if (!size || type >= 3)
        return NULL;

    xSemaphoreTake(memory_mutex, portMAX_DELAY);

    uint32_t caps = 0;
    const char *type_name = "UNKNOWN";
    switch (type)
    {
    case UFLAKE_MEM_INTERNAL:
        caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
        type_name = "INTERNAL";
        break;
    case UFLAKE_MEM_SPIRAM:
        caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
        type_name = "SPIRAM";
        break;
    case UFLAKE_MEM_DMA:
        caps = MALLOC_CAP_DMA | MALLOC_CAP_8BIT;
        type_name = "DMA";
        break;
    }

    void *ptr = heap_caps_malloc(size, caps);
    if (ptr)
    {
        // Query actual allocated size from heap block header (accounts for alignment padding)
        size_t actual_size = heap_caps_get_allocated_size(ptr);

        mem_stats[type].allocations++;
        mem_stats[type].used_size += actual_size;
        mem_stats[type].free_size = heap_caps_get_free_size(caps);
        mem_stats[type].largest_free_block = heap_caps_get_largest_free_block(caps);

        ESP_LOGD(TAG, "Allocated %u bytes (actual %u) from %s at %p",
                 (unsigned)size, (unsigned)actual_size, type_name, ptr);
    }
    else
    {
        ESP_LOGE(TAG, "Failed to allocate %u bytes from %s", (unsigned)size, type_name);
    }

    xSemaphoreGive(memory_mutex);
    return ptr;
}

void uflake_free(void *ptr)
{
    if (!ptr)
        return;

    xSemaphoreTake(memory_mutex, portMAX_DELAY);

    // Determine memory type and actual size automatically from pointer
    uflake_mem_type_t type = UFLAKE_MEM_INTERNAL;
    uint32_t caps = MALLOC_CAP_INTERNAL;

    if (esp_ptr_external_ram(ptr))
    {
        type = UFLAKE_MEM_SPIRAM;
        caps = MALLOC_CAP_SPIRAM;
    }
    else if (esp_ptr_dma_capable(ptr) && !esp_ptr_internal(ptr)) // Adjust based on hardware constraints if needed
    {
        // Fallback or explicit check if needed, but checking caps via heap is safest
    }

    size_t actual_size = heap_caps_get_allocated_size(ptr);

    mem_stats[type].deallocations++;
    if (mem_stats[type].used_size >= actual_size)
    {
        mem_stats[type].used_size -= actual_size;
    }
    else
    {
        mem_stats[type].used_size = 0;
    }

    heap_caps_free(ptr);

    mem_stats[type].free_size = heap_caps_get_free_size(caps);
    mem_stats[type].largest_free_block = heap_caps_get_largest_free_block(caps);

    ESP_LOGD(TAG, "Freed %u bytes at %p", (unsigned)actual_size, ptr);

    xSemaphoreGive(memory_mutex);
}

uflake_result_t uflake_memory_get_stats(uflake_mem_type_t type, uflake_mem_stats_t *stats)
{
    if (!stats || type >= 3)
        return UFLAKE_ERROR_INVALID_PARAM;

    xSemaphoreTake(memory_mutex, portMAX_DELAY);
    *stats = mem_stats[type];
    xSemaphoreGive(memory_mutex);

    return UFLAKE_OK;
}

void *uflake_calloc(size_t count, size_t size, uflake_mem_type_t type)
{
    size_t total_size = count * size;
    void *ptr = uflake_malloc(total_size, type);
    if (ptr)
    {
        memset(ptr, 0, total_size);
    }
    return ptr;
}

void *uflake_realloc(void *ptr, size_t size)
{
    if (!ptr)
    {
        return uflake_malloc(size, UFLAKE_MEM_INTERNAL);
    }

    if (size == 0)
    {
        uflake_free(ptr);
        return NULL;
    }

    xSemaphoreTake(memory_mutex, portMAX_DELAY);

    // Preserve correct capabilities based on where the original pointer lives
    uint32_t caps = MALLOC_CAP_INTERNAL;
    uflake_mem_type_t type = UFLAKE_MEM_INTERNAL;

    if (esp_ptr_external_ram(ptr))
    {
        caps = MALLOC_CAP_SPIRAM;
        type = UFLAKE_MEM_SPIRAM;
    }

    size_t old_size = heap_caps_get_allocated_size(ptr);
    void *new_ptr = heap_caps_realloc(ptr, size, caps | MALLOC_CAP_8BIT);

    if (new_ptr)
    {
        size_t new_actual_size = heap_caps_get_allocated_size(new_ptr);
        mem_stats[type].used_size = (mem_stats[type].used_size - old_size) + new_actual_size;
        mem_stats[type].free_size = heap_caps_get_free_size(caps);
        mem_stats[type].largest_free_block = heap_caps_get_largest_free_block(caps);
    }

    xSemaphoreGive(memory_mutex);
    return new_ptr;
}

size_t uflake_memory_get_free_size(uflake_mem_type_t type)
{
    uint32_t caps = 0;
    switch (type)
    {
    case UFLAKE_MEM_INTERNAL:
        caps = MALLOC_CAP_INTERNAL;
        break;
    case UFLAKE_MEM_SPIRAM:
        caps = MALLOC_CAP_SPIRAM; // fixed macro name below
        break;
    case UFLAKE_MEM_DMA:
        caps = MALLOC_CAP_DMA;
        break;
    default:
        return 0;
    }
    return heap_caps_get_free_size(caps);
}
