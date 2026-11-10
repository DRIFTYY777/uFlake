#include "buffer_manager.h"
#include "memory_manager.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "BUFFER_MGR";

// Full structure definition with per-buffer mutex and pointer tracking
struct uflake_buffer_t
{
    void *data;
    size_t size;         // Current unread bytes available
    size_t capacity;     // Total allocated capacity in bytes
    size_t read_offset;  // Current consumption read head
    size_t write_offset; // Current production write tail
    uint32_t ref_count;  // Reference counter for shared ownership[cite: 21]
    bool is_allocated;
    bool is_circular;
    SemaphoreHandle_t mutex; // Per-buffer mutex for granular concurrency control
};

uflake_result_t uflake_buffer_init(void)
{
    ESP_LOGI(TAG, "Buffer manager initialized (granular locking enabled)");
    return UFLAKE_OK;
}

uflake_result_t uflake_buffer_create(uflake_buffer_t **buffer, size_t capacity)
{
    if (!buffer || capacity == 0)
        return UFLAKE_ERROR_INVALID_PARAM;

    uflake_buffer_t *new_buffer = (uflake_buffer_t *)uflake_malloc(sizeof(uflake_buffer_t), UFLAKE_MEM_INTERNAL);
    if (!new_buffer)
    {
        return UFLAKE_ERROR_MEMORY;
    }

    new_buffer->mutex = xSemaphoreCreateMutex();
    if (!new_buffer->mutex)
    {
        uflake_free(new_buffer);
        ESP_LOGE(TAG, "Failed to create individual buffer mutex");
        return UFLAKE_ERROR_MEMORY;
    }

    new_buffer->data = uflake_malloc(capacity, UFLAKE_MEM_INTERNAL);
    if (!new_buffer->data)
    {
        vSemaphoreDelete(new_buffer->mutex);
        uflake_free(new_buffer);
        return UFLAKE_ERROR_MEMORY;
    }

    new_buffer->size = 0;
    new_buffer->capacity = capacity;
    new_buffer->read_offset = 0;
    new_buffer->write_offset = 0;
    new_buffer->ref_count = 1;
    new_buffer->is_allocated = true;
    new_buffer->is_circular = false;

    *buffer = new_buffer;
    ESP_LOGD(TAG, "Created linear buffer with capacity: %d bytes", (int)capacity);

    return UFLAKE_OK;
}

uflake_result_t uflake_buffer_acquire(uflake_buffer_t *buffer)
{
    if (!buffer)
        return UFLAKE_ERROR_INVALID_PARAM;

    if (xSemaphoreTake(buffer->mutex, portMAX_DELAY) != pdTRUE)
        return UFLAKE_ERROR_TIMEOUT;

    if (!buffer->is_allocated)
    {
        xSemaphoreGive(buffer->mutex);
        return UFLAKE_ERROR;
    }

    buffer->ref_count++;
    xSemaphoreGive(buffer->mutex);
    return UFLAKE_OK;
}

uflake_result_t uflake_buffer_write(uflake_buffer_t *buffer, const void *data, size_t size)
{
    if (!buffer || !data || size == 0)
        return UFLAKE_ERROR_INVALID_PARAM;

    if (xSemaphoreTake(buffer->mutex, portMAX_DELAY) != pdTRUE)
        return UFLAKE_ERROR_TIMEOUT;

    if (!buffer->is_allocated || buffer->is_circular)
    {
        xSemaphoreGive(buffer->mutex);
        return UFLAKE_ERROR_INVALID_PARAM;
    }

    // If data was read out, we can compact or shift buffer space if write offset hits capacity
    if (buffer->write_offset + size > buffer->capacity)
    {
        if (buffer->read_offset > 0)
        {
            // Shift remaining unread data to the front
            memmove(buffer->data, (uint8_t *)buffer->data + buffer->read_offset, buffer->size);
            buffer->write_offset = buffer->size;
            buffer->read_offset = 0;
        }

        // Check again after shifting
        if (buffer->write_offset + size > buffer->capacity)
        {
            xSemaphoreGive(buffer->mutex);
            return UFLAKE_ERROR_MEMORY; // Out of space
        }
    }

    memcpy((uint8_t *)buffer->data + buffer->write_offset, data, size);
    buffer->write_offset += size;
    buffer->size += size;

    xSemaphoreGive(buffer->mutex);
    return UFLAKE_OK;
}

uflake_result_t uflake_buffer_read(uflake_buffer_t *buffer, void *data, size_t size)
{
    if (!buffer || !data || size == 0)
        return UFLAKE_ERROR_INVALID_PARAM;

    if (xSemaphoreTake(buffer->mutex, portMAX_DELAY) != pdTRUE)
        return UFLAKE_ERROR_TIMEOUT;

    if (!buffer->is_allocated || buffer->is_circular)
    {
        xSemaphoreGive(buffer->mutex);
        return UFLAKE_ERROR_INVALID_PARAM;
    }

    size_t read_size = (size > buffer->size) ? buffer->size : size;
    if (read_size == 0)
    {
        xSemaphoreGive(buffer->mutex);
        return UFLAKE_ERROR_NOT_FOUND; // No data available
    }

    memcpy(data, (uint8_t *)buffer->data + buffer->read_offset, read_size);

    buffer->read_offset += read_size;
    buffer->size -= read_size;

    // Reset offsets if buffer is fully emptied to maximize contiguous space
    if (buffer->size == 0)
    {
        buffer->read_offset = 0;
        buffer->write_offset = 0;
    }

    xSemaphoreGive(buffer->mutex);
    return UFLAKE_OK;
}

uflake_result_t uflake_buffer_resize(uflake_buffer_t *buffer, size_t new_capacity)
{
    if (!buffer || new_capacity == 0)
        return UFLAKE_ERROR_INVALID_PARAM;

    if (xSemaphoreTake(buffer->mutex, portMAX_DELAY) != pdTRUE)
        return UFLAKE_ERROR_TIMEOUT;

    if (!buffer->is_allocated)
    {
        xSemaphoreGive(buffer->mutex);
        return UFLAKE_ERROR;
    }

    // Shift data to start index 0 before reallocation
    if (buffer->read_offset > 0 && buffer->size > 0)
    {
        memmove(buffer->data, (uint8_t *)buffer->data + buffer->read_offset, buffer->size);
    }
    buffer->read_offset = 0;
    buffer->write_offset = buffer->size;

    void *new_data = uflake_realloc(buffer->data, new_capacity);
    if (!new_data)
    {
        xSemaphoreGive(buffer->mutex);
        return UFLAKE_ERROR_MEMORY;
    }

    buffer->data = new_data;
    buffer->capacity = new_capacity;

    if (buffer->size > new_capacity)
    {
        buffer->size = new_capacity;
        buffer->write_offset = new_capacity;
    }

    xSemaphoreGive(buffer->mutex);
    return UFLAKE_OK;
}

uflake_result_t uflake_buffer_destroy(uflake_buffer_t *buffer)
{
    if (!buffer)
        return UFLAKE_ERROR_INVALID_PARAM;

    if (xSemaphoreTake(buffer->mutex, portMAX_DELAY) != pdTRUE)
        return UFLAKE_ERROR_TIMEOUT;

    buffer->ref_count--;

    if (buffer->ref_count == 0)
    {
        buffer->is_allocated = false;
        SemaphoreHandle_t temp_mutex = buffer->mutex;

        if (buffer->data)
        {
            uflake_free(buffer->data);
        }
        uflake_free(buffer);

        // Release and delete mutex last
        xSemaphoreGive(temp_mutex);
        vSemaphoreDelete(temp_mutex);
        return UFLAKE_OK;
    }

    xSemaphoreGive(buffer->mutex);
    return UFLAKE_OK;
}

uflake_result_t uflake_buffer_create_circular(uflake_buffer_t **buffer, size_t capacity)
{
    if (!buffer || capacity == 0)
        return UFLAKE_ERROR_INVALID_PARAM;

    uflake_result_t result = uflake_buffer_create(buffer, capacity);
    if (result != UFLAKE_OK)
        return result;

    (*buffer)->is_circular = true;
    ESP_LOGD(TAG, "Configured buffer as circular with capacity: %d bytes", (int)capacity);
    return UFLAKE_OK;
}

uflake_result_t uflake_buffer_write_circular(uflake_buffer_t *buffer, const void *data, size_t size)
{
    if (!buffer || !data || size == 0)
        return UFLAKE_ERROR_INVALID_PARAM;

    if (xSemaphoreTake(buffer->mutex, portMAX_DELAY) != pdTRUE)
        return UFLAKE_ERROR_TIMEOUT;

    if (!buffer->is_allocated || !buffer->is_circular)
    {
        xSemaphoreGive(buffer->mutex);
        return UFLAKE_ERROR_INVALID_PARAM;
    }

    const uint8_t *src = (const uint8_t *)data;
    uint8_t *dest = (uint8_t *)buffer->data;

    for (size_t i = 0; i < size; i++)
    {
        dest[buffer->write_offset] = src[i];
        buffer->write_offset = (buffer->write_offset + 1) % buffer->capacity;

        if (buffer->size < buffer->capacity)
        {
            buffer->size++;
        }
        else
        {
            // Overwritten oldest unread byte, advance read offset
            buffer->read_offset = (buffer->read_offset + 1) % buffer->capacity;
        }
    }

    xSemaphoreGive(buffer->mutex);
    return UFLAKE_OK;
}

uflake_result_t uflake_buffer_read_circular(uflake_buffer_t *buffer, void *data, size_t size)
{
    if (!buffer || !data || size == 0)
        return UFLAKE_ERROR_INVALID_PARAM;

    if (xSemaphoreTake(buffer->mutex, portMAX_DELAY) != pdTRUE)
        return UFLAKE_ERROR_TIMEOUT;

    if (!buffer->is_allocated || !buffer->is_circular)
    {
        xSemaphoreGive(buffer->mutex);
        return UFLAKE_ERROR_INVALID_PARAM;
    }

    size_t read_size = (size > buffer->size) ? buffer->size : size;
    uint8_t *dest = (uint8_t *)data;
    uint8_t *src = (uint8_t *)buffer->data;

    for (size_t i = 0; i < read_size; i++)
    {
        dest[i] = src[buffer->read_offset];
        buffer->read_offset = (buffer->read_offset + 1) % buffer->capacity;
    }

    buffer->size -= read_size;

    xSemaphoreGive(buffer->mutex);
    return UFLAKE_OK;
}

uflake_result_t uflake_buffer_get_stats(uflake_buffer_t *buffer, size_t *used, size_t *free)
{
    if (!buffer || !used || !free)
        return UFLAKE_ERROR_INVALID_PARAM;

    if (xSemaphoreTake(buffer->mutex, portMAX_DELAY) != pdTRUE)
        return UFLAKE_ERROR_TIMEOUT;

    *used = buffer->size;
    *free = buffer->capacity - buffer->size;

    xSemaphoreGive(buffer->mutex);
    return UFLAKE_OK;
}