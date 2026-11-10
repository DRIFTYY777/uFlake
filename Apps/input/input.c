#include "pca9555.h"
#include "uHal.h"

#include "input.h"

#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "app_manager.h"

void input_init(void);

app_descriptor_t input_service = {
    .name = "Input Service",
    .category = APP,
    .subtype = CLI,
    .type = APP_INTERNAL,
    .entry_cli = input_init,
};

// Simple function to get current time in milliseconds
static uint32_t get_time_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec * 1000) + (tv.tv_usec / 1000);
}

// Convert hardware reading to key press states
static bool is_key_pressed_hw(InputKey key, uint16_t hw_reading)
{
    switch (key)
    {
    case InputKeyUp:
        return (!((hw_reading >> 0) & 0x01));
    case InputKeyDown:
        return (!((hw_reading >> 1) & 0x01));
    case InputKeyRight:
        return (!((hw_reading >> 2) & 0x01));
    case InputKeyLeft:
        return (!((hw_reading >> 3) & 0x01));
    case InputKeyOk:
        return (!((hw_reading >> 7) & 0x01));
    case InputKeyBack:
        return (!((hw_reading >> 6) & 0x01));
    default:
        return false;
    }
}

void input_init(void)
{
    // Initialize PCA9555
    init_pca9555_as_input(PCA9555_ADDRESS);
}

void input_get_key_event(InputKey *key)
{
    static uint32_t last_read_time = 0;
    static uint16_t last_hw_reading = 0;

    uint32_t current_time = get_time_ms();

    // Read hardware state every 50ms
    if (current_time - last_read_time >= 50)
    {
        last_hw_reading = read_pca9555_inputs(PCA9555_ADDRESS);
        last_read_time = current_time;
    }

    // Check for key presses in priority order
    if (is_key_pressed_hw(InputKeyUp, last_hw_reading))
    {
        *key = InputKeyUp;
        return;
    }
    else if (is_key_pressed_hw(InputKeyDown, last_hw_reading))
    {
        *key = InputKeyDown;
        return;
    }
    else if (is_key_pressed_hw(InputKeyLeft, last_hw_reading))
    {
        *key = InputKeyLeft;
        return;
    }
    else if (is_key_pressed_hw(InputKeyRight, last_hw_reading))
    {
        *key = InputKeyRight;
        return;
    }
    else if (is_key_pressed_hw(InputKeyOk, last_hw_reading))
    {
        *key = InputKeyOk;
        return;
    }
    else if (is_key_pressed_hw(InputKeyBack, last_hw_reading))
    {
        *key = InputKeyBack;
        return;
    }

    *key = InputKeyNone; // No key pressed
}
