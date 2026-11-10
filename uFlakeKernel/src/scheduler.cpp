#include "scheduler.h"
#include "memory_manager.h"
#include "esp_log.h"
#include "esp_task_wdt.h"

static const char *TAG = "SCHEDULER";
static uflake_process_t *process_list = NULL;
static uint32_t next_pid = 1;
static SemaphoreHandle_t scheduler_mutex = NULL;

// Global Event Callback State
static process_event_callback_t global_event_callback = NULL;
static void *global_event_user_data = NULL;

uflake_result_t uflake_scheduler_init(void)
{
    scheduler_mutex = xSemaphoreCreateMutex();
    if (!scheduler_mutex)
    {
        ESP_LOGE(TAG, "Failed to create scheduler mutex");
        return UFLAKE_ERROR_MEMORY;
    }

    ESP_LOGI(TAG, "Scheduler initialized");
    return UFLAKE_OK;
}

// uflake_result_t uflake_scheduler_set_event_callback(process_event_callback_t callback, void *user_data)
// {
//     if (xSemaphoreTake(scheduler_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
//     {
//         return UFLAKE_ERROR_TIMEOUT;
//     }
//     global_event_callback = callback;
//     global_event_user_data = user_data;
//     xSemaphoreGive(scheduler_mutex);
//     return UFLAKE_OK;
// }

uflake_result_t uflake_scheduler_set_event_callback(process_event_callback_t callback, void *user_data)
{
    // FIX: Ensure the mutex actually exists before taking it
    if (scheduler_mutex == NULL)
    {
        ESP_LOGE(TAG, "Scheduler not initialized! Call uflake_scheduler_init() first.");
        return UFLAKE_ERROR_INVALID_PARAM; // Or appropriate error enum
    }

    if (xSemaphoreTake(scheduler_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
    {
        return UFLAKE_ERROR_TIMEOUT;
    }

    global_event_callback = callback;
    global_event_user_data = user_data;
    xSemaphoreGive(scheduler_mutex);

    return UFLAKE_OK;
}

// Internal helper to safely fire the event callback
static void notify_process_event(uint32_t pid, const char *name, process_state_t state)
{
    if (global_event_callback)
    {
        global_event_callback(pid, name, state, global_event_user_data);
    }
}

// Internal helper to cleanup and remove a process node from the linked list
static void cleanup_process_node(uflake_process_t *target_process)
{
    if (!target_process)
        return;

    uflake_process_t *current = process_list;
    uflake_process_t *prev = NULL;

    while (current)
    {
        if (current == target_process)
        {
            if (prev)
            {
                prev->next = current->next;
            }
            else
            {
                process_list = current->next;
            }
            break;
        }
        prev = current;
        current = current->next;
    }

    // Trigger terminated event callback before freeing block
    notify_process_event(target_process->pid, target_process->name, PROCESS_STATE_TERMINATED);

    ESP_LOGI(TAG, "Process %s (PID: %d) cleaned up and removed", target_process->name, (int)target_process->pid);
    uflake_free(target_process);
}

// Wrapper data to pass both process and entry point
typedef struct
{
    uflake_process_t *process;
    process_entry_t entry;
    void *args;
} process_wrapper_args_t;

static void process_wrapper(void *args)
{
    process_wrapper_args_t *wrapper_args = (process_wrapper_args_t *)args;
    uflake_process_t *process = wrapper_args->process;
    process_entry_t entry = wrapper_args->entry;
    void *user_args = wrapper_args->args;

    ESP_LOGI(TAG, "Process %s (PID: %d) started", process->name, (int)process->pid);

    // Free wrapper args now that we've extracted everything
    uflake_free(wrapper_args);

    if (xSemaphoreTake(scheduler_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
    {
        process->state = PROCESS_STATE_RUNNING;
        notify_process_event(process->pid, process->name, PROCESS_STATE_RUNNING);
        xSemaphoreGive(scheduler_mutex);
    }

    // Call the actual user entry point
    entry(user_args);

    // === Cleanup and unlink on natural exit ===
    if (xSemaphoreTake(scheduler_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
    {
        process->state = PROCESS_STATE_TERMINATED;

        // Remove process from the global linked list & fire termination callback
        cleanup_process_node(process);

        xSemaphoreGive(scheduler_mutex);
    }
    else
    {
        ESP_LOGE(TAG, "Failed to acquire scheduler mutex during exit cleanup for PID: %d", (int)process->pid);
    }

    vTaskDelete(NULL);
}

uflake_result_t uflake_process_create(const char *name, process_entry_t entry, void *args,
                                      size_t stack_size, process_priority_t priority, uint32_t *pid)
{
    if (!name || !entry)
        return UFLAKE_ERROR_INVALID_PARAM;

    xSemaphoreTake(scheduler_mutex, portMAX_DELAY);

    uflake_process_t *process = (uflake_process_t *)uflake_malloc(sizeof(uflake_process_t), UFLAKE_MEM_INTERNAL);
    if (!process)
    {
        xSemaphoreGive(scheduler_mutex);
        return UFLAKE_ERROR_MEMORY;
    }

    process->pid = next_pid++;
    strncpy(process->name, name, sizeof(process->name) - 1);
    process->name[sizeof(process->name) - 1] = '\0';
    process->state = PROCESS_STATE_CREATED;
    process->priority = priority;
    process->stack_size = stack_size;
    process->cpu_time = 0;

    process_wrapper_args_t *wrapper_args = (process_wrapper_args_t *)uflake_malloc(sizeof(process_wrapper_args_t), UFLAKE_MEM_INTERNAL);
    if (!wrapper_args)
    {
        uflake_free(process);
        xSemaphoreGive(scheduler_mutex);
        return UFLAKE_ERROR_MEMORY;
    }
    wrapper_args->process = process;
    wrapper_args->entry = entry;
    wrapper_args->args = args;

    BaseType_t result = xTaskCreate(process_wrapper,
                                    name,
                                    stack_size,
                                    wrapper_args,
                                    priority + 1,
                                    &process->task_handle);
    if (result != pdPASS)
    {
        uflake_free(process);
        xSemaphoreGive(scheduler_mutex);
        return UFLAKE_ERROR_MEMORY;
    }

    process->next = process_list;
    process_list = process;
    process->state = PROCESS_STATE_READY;

    if (pid)
        *pid = process->pid;

    xSemaphoreGive(scheduler_mutex);
    ESP_LOGI(TAG, "Created process %s (PID: %d)", name, (int)process->pid);

    return UFLAKE_OK;
}

void uflake_scheduler_tick(void)
{
    if (xSemaphoreTake(scheduler_mutex, pdMS_TO_TICKS(10)) != pdTRUE)
    {
        return;
    }

    uflake_process_t *current = process_list;
    while (current)
    {
        if (current->state == PROCESS_STATE_RUNNING)
        {
            current->cpu_time++;
        }
        current = current->next;
    }

    xSemaphoreGive(scheduler_mutex);
}

uflake_result_t uflake_process_terminate(uint32_t pid)
{
    if (xSemaphoreTake(scheduler_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
    {
        ESP_LOGW(TAG, "Terminate timeout for PID: %d", (int)pid);
        return UFLAKE_ERROR_TIMEOUT;
    }

    uflake_process_t *current = process_list;
    while (current)
    {
        if (current->pid == pid)
        {
            current->state = PROCESS_STATE_TERMINATED;
            if (current->task_handle)
            {
                vTaskDelete(current->task_handle);
                current->task_handle = NULL;
            }

            // Removes node, triggers termination callback, and frees memory
            cleanup_process_node(current);
            xSemaphoreGive(scheduler_mutex);
            ESP_LOGI(TAG, "Terminated process PID: %d", (int)pid);
            return UFLAKE_OK;
        }
        current = current->next;
    }

    xSemaphoreGive(scheduler_mutex);
    return UFLAKE_ERROR_NOT_FOUND;
}

uflake_result_t uflake_process_suspend(uint32_t pid)
{
    if (xSemaphoreTake(scheduler_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
    {
        ESP_LOGW(TAG, "Suspend timeout for PID: %d", (int)pid);
        return UFLAKE_ERROR_TIMEOUT;
    }

    uflake_process_t *current = process_list;
    while (current)
    {
        if (current->pid == pid)
        {
            if (current->state == PROCESS_STATE_TERMINATED)
            {
                ESP_LOGW(TAG, "Cannot suspend terminated process PID: %d", (int)pid);
                xSemaphoreGive(scheduler_mutex);
                return UFLAKE_ERROR_INVALID_PARAM;
            }

            if (current->task_handle)
            {
                vTaskSuspend(current->task_handle);
                current->state = PROCESS_STATE_BLOCKED;

                // Trigger pause/blocked state event callback
                notify_process_event(current->pid, current->name, PROCESS_STATE_BLOCKED);

                ESP_LOGI(TAG, "Suspended process %s (PID: %d)", current->name, (int)pid);
            }
            xSemaphoreGive(scheduler_mutex);
            return UFLAKE_OK;
        }
        current = current->next;
    }

    xSemaphoreGive(scheduler_mutex);
    ESP_LOGE(TAG, "Process PID: %d not found", (int)pid);
    return UFLAKE_ERROR_NOT_FOUND;
}

uflake_result_t uflake_process_resume(uint32_t pid)
{
    if (xSemaphoreTake(scheduler_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
    {
        ESP_LOGW(TAG, "Resume timeout for PID: %d", (int)pid);
        return UFLAKE_ERROR_TIMEOUT;
    }

    uflake_process_t *current = process_list;
    while (current)
    {
        if (current->pid == pid)
        {
            if (current->state == PROCESS_STATE_TERMINATED)
            {
                ESP_LOGW(TAG, "Cannot resume terminated process PID: %d", (int)pid);
                xSemaphoreGive(scheduler_mutex);
                return UFLAKE_ERROR_INVALID_PARAM;
            }

            if (current->task_handle)
            {
                vTaskResume(current->task_handle);
                current->state = PROCESS_STATE_READY;

                // Trigger resume/ready event callback
                notify_process_event(current->pid, current->name, PROCESS_STATE_READY);

                ESP_LOGI(TAG, "Resumed process %s (PID: %d)", current->name, (int)pid);
            }
            xSemaphoreGive(scheduler_mutex);
            return UFLAKE_OK;
        }
        current = current->next;
    }

    xSemaphoreGive(scheduler_mutex);
    ESP_LOGE(TAG, "Process PID: %d not found", (int)pid);
    return UFLAKE_ERROR_NOT_FOUND;
}

uflake_process_t *uflake_process_get_current(void)
{
    TaskHandle_t current_task = xTaskGetCurrentTaskHandle();

    if (xSemaphoreTake(scheduler_mutex, pdMS_TO_TICKS(50)) != pdTRUE)
    {
        ESP_LOGW(TAG, "get_current timeout");
        return NULL;
    }

    uflake_process_t *current = process_list;
    while (current)
    {
        if (current->task_handle == current_task)
        {
            xSemaphoreGive(scheduler_mutex);
            return current;
        }
        current = current->next;
    }

    xSemaphoreGive(scheduler_mutex);
    return NULL;
}

void uflake_process_yield(uint32_t delay_ms)
{
    if (delay_ms > 0)
    {
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
    else
    {
        taskYIELD();
    }
}