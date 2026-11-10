#include "kernel.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "rom/ets_sys.h"

static const char *TAG = "KERNEL";

static uflake_kernel_t g_kernel = {
    .state = KERNEL_STATE_UNINITIALIZED,
    .current_process = NULL,
    .kernel_timer = NULL,
    .kernel_mutex = NULL,
};

// Periodic background maintenance callback managed by FreeRTOS Timer Service
// Replaces the heavy polling loop of the old kernel task
static void vKernelPeriodicCallback(TimerHandle_t xTimer)
{
    if (g_kernel.state != KERNEL_STATE_RUNNING)
    {
        return;
    }

    // Run scheduler
    uflake_scheduler_tick();

    // Process timer callbacks
    uflake_timer_process();

    // Process message queues
    uflake_messagequeue_process();

    // Process events
    uflake_event_process();

    // Check software watchdog timeouts (uflake_watchdog_t instances)
    uflake_watchdog_check_timeouts();

    // Feed hardware watchdog
    // esp_task_wdt_reset();

    // Check for panic conditions
    uflake_panic_check();

    // Small delay to yield CPU
    vTaskDelay(pdMS_TO_TICKS(100)); // 100ms delay
}

uflake_result_t uflake_kernel_init(void)
{
    ESP_LOGI(TAG, "Initializing uFlake Kernel v1.3 (Event-Driven)");

    if (g_kernel.state != KERNEL_STATE_UNINITIALIZED)
    {
        return UFLAKE_ERROR;
    }

    g_kernel.state = KERNEL_STATE_INITIALIZING;

    // Create kernel mutex[cite: 23]
    g_kernel.kernel_mutex = xSemaphoreCreateMutex();
    if (!g_kernel.kernel_mutex)
    {
        ESP_LOGE(TAG, "Failed to create kernel mutex");
        return UFLAKE_ERROR_MEMORY;
    }

    // Initialize subsystems in order with strict error verification[cite: 23]
    if (uflake_memory_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Memory manager init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_panic_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Panic handler init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_logger_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Logger init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_sync_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Synchronization init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_scheduler_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Scheduler init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_crypto_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Crypto engine init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_buffer_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Buffer manager init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_timer_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Timer manager init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_messagequeue_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Message queue init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_watchdog_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Watchdog manager init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_event_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Event manager init failed");
        return UFLAKE_ERROR;
    }
    if (uflake_resource_init() != UFLAKE_OK)
    {
        ESP_LOGE(TAG, "Resource manager init failed");
        return UFLAKE_ERROR;
    }

    ESP_LOGI(TAG, "Kernel initialization completed successfully");
    return UFLAKE_OK;
}

uflake_result_t uflake_kernel_start(void)
{
    if (g_kernel.state != KERNEL_STATE_INITIALIZING)
    {
        return UFLAKE_ERROR;
    }

    g_kernel.state = KERNEL_STATE_RUNNING;

    // Create a 100ms FreeRTOS software timer to handle background maintenance checks
    // without wasting a dedicated task stack and infinite polling loop.
    g_kernel.kernel_timer = xTimerCreate(
        "uFlake_Ticker",
        pdMS_TO_TICKS(100),
        pdTRUE, // Auto-reload enabled
        NULL,
        vKernelPeriodicCallback);

    if (!g_kernel.kernel_timer || xTimerStart(g_kernel.kernel_timer, 0) != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create or start kernel periodic timer");
        g_kernel.state = KERNEL_STATE_INITIALIZING;
        return UFLAKE_ERROR_MEMORY;
    }

    ESP_LOGI(TAG, "uFlake Kernel started successfully in pure event-driven mode");
    return UFLAKE_OK;
}

uflake_result_t uflake_kernel_shutdown(void)
{
    if (g_kernel.state != KERNEL_STATE_RUNNING)
    {
        return UFLAKE_ERROR;
    }

    ESP_LOGI(TAG, "Shutting down uFlake Kernel...");

    g_kernel.state = KERNEL_STATE_UNINITIALIZED;

    // Stop and delete the periodic software timer
    if (g_kernel.kernel_timer)
    {
        xTimerStop(g_kernel.kernel_timer, portMAX_DELAY);
        xTimerDelete(g_kernel.kernel_timer, portMAX_DELAY);
        g_kernel.kernel_timer = NULL;
    }

    // Cleanup kernel mutex[cite: 23]
    if (g_kernel.kernel_mutex)
    {
        vSemaphoreDelete(g_kernel.kernel_mutex);
        g_kernel.kernel_mutex = NULL;
    }

    ESP_LOGI(TAG, "Kernel shutdown completed");
    return UFLAKE_OK;
}

uint32_t uflake_kernel_get_tick_count(void)
{
    if (xPortInIsrContext())
    {
        return (uint32_t)xTaskGetTickCountFromISR();
    }
    return (uint32_t)xTaskGetTickCount();
}