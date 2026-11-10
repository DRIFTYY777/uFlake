#ifndef UFLAKE_BUFFER_MANAGER_H
#define UFLAKE_BUFFER_MANAGER_H

#include "../kernel.h"

#ifdef __cplusplus
extern "C"
{
#endif

    // Opaque or fully defined buffer structure with per-buffer synchronization
    typedef struct uflake_buffer_t uflake_buffer_t;

    // Subsystem initialization
    uflake_result_t uflake_buffer_init(void);

    // Lifecycle and Reference Management
    uflake_result_t uflake_buffer_create(uflake_buffer_t **buffer, size_t capacity);
    uflake_result_t uflake_buffer_acquire(uflake_buffer_t *buffer);
    uflake_result_t uflake_buffer_destroy(uflake_buffer_t *buffer);

    // Data Operations (Linear FIFO Stream)
    uflake_result_t uflake_buffer_write(uflake_buffer_t *buffer, const void *data, size_t size);
    uflake_result_t uflake_buffer_read(uflake_buffer_t *buffer, void *data, size_t size);
    uflake_result_t uflake_buffer_resize(uflake_buffer_t *buffer, size_t new_capacity);

    // Circular Buffer Extensions
    uflake_result_t uflake_buffer_create_circular(uflake_buffer_t **buffer, size_t capacity);
    uflake_result_t uflake_buffer_write_circular(uflake_buffer_t *buffer, const void *data, size_t size);
    uflake_result_t uflake_buffer_read_circular(uflake_buffer_t *buffer, void *data, size_t size);
    uflake_result_t uflake_buffer_get_stats(uflake_buffer_t *buffer, size_t *used, size_t *free);

#ifdef __cplusplus
}
#endif

#endif // UFLAKE_BUFFER_MANAGER_H