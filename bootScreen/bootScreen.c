#include "bootScreen.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <math.h>
#include <string.h>

#include "sineTable.h"
#include "uGPIO.h"

#define BACKLIGHT_PIN GPIO_NUM_3
#define BRIGHTNESS_FADE_IN_FRAMES 30
#define BRIGHTNESS_FADE_OUT_START 90
#define BRIGHTNESS_MAX 100.0f

// Fast sine lookup
static inline uint8_t fast_sin(int value)
{
    return sin_table[value & 0x3ff];
}

// RGB to RGB565 color conversion
static inline uint16_t rgb_to_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    uint16_t color = (((uint16_t)(r) >> 3) << 11) | (((uint16_t)(g) >> 2) << 5) | ((uint16_t)(b) >> 3);
    return (color << 8) | (color >> 8);
}

// RGB to RGB565 with dithering for smooth gradients
static inline uint16_t rgb_to_rgb565_dither(uint8_t r, uint8_t g, uint8_t b, uint16_t x, uint16_t y, const uint8_t *dither_table)
{
    const uint8_t pos = ((y << 4) + x) & 0xff;
    uint8_t rand_val = dither_table[pos];
    const uint8_t rand_r = rand_val & 0x07;
    rand_val >>= 3;
    const uint8_t rand_g = rand_val & 0x03;
    rand_val >>= 2;
    const uint8_t rand_b = rand_val;

    if (r < 249)
        r = r + rand_r;
    if (g < 253)
        g = g + rand_g;
    if (b < 249)
        b = b + rand_b;

    return rgb_to_rgb565(r, g, b);
}

// Calculate brightness based on current frame with smooth fade in/out
static float calculate_brightness(int frame)
{
    if (frame < BRIGHTNESS_FADE_IN_FRAMES)
    {
        float t = (float)frame / BRIGHTNESS_FADE_IN_FRAMES;
        t = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        return BRIGHTNESS_MAX * t;
    }
    else if (frame < BRIGHTNESS_FADE_OUT_START)
    {
        return BRIGHTNESS_MAX;
    }
    else if (frame < BOOT_SCREEN_DURATION_FRAMES)
    {
        float t = (float)(frame - BRIGHTNESS_FADE_OUT_START) /
                  (float)(BOOT_SCREEN_DURATION_FRAMES - BRIGHTNESS_FADE_OUT_START);
        t = t * t * t;
        return BRIGHTNESS_MAX * (1.0f - t);
    }
    return 0.0f;
}

// Render plasma line to buffer
static void render_plasma_line(uint16_t *buffer, int y, int frame, int width, const uint8_t *dither_table)
{
    const int plasma_shift = frame < 256 ? 1 : 2;
    const int frame_1 = frame << 1;
    const int frame_2 = frame << 2;
    const int frame_7 = frame * 7;

    for (int x = 0; x < width; x++)
    {
        const int x_1 = x << 1;
        const int x_2 = x << 2;
        const int y_1 = y << 1;
        const int y_2 = y << 2;

        uint16_t plasma_r = fast_sin(x_2 + y_1 + frame_2);
        plasma_r += fast_sin(fast_sin(((y_1 + frame) << 1) + x) + frame_7);
        plasma_r >>= plasma_shift;

        uint16_t plasma_b = fast_sin(x + y_2 + frame_1);
        plasma_b += fast_sin(fast_sin(((x_1 + frame) << 1) + y) + frame_1);
        plasma_b >>= plasma_shift;

        if (frame < 256)
        {
            if (frame < 64)
            {
                plasma_r = (plasma_r * frame) >> 6;
                plasma_b = (plasma_b * frame) >> 6;
            }
            if (frame > 192)
            {
                int fade = (32 + ((256 - frame) >> 2));
                plasma_r = (plasma_r * fade) >> 6;
                plasma_b = (plasma_b * fade) >> 6;
            }
        }

        uint8_t color_r = (uint8_t)plasma_r;
        uint8_t color_g = (uint8_t)((plasma_r >> 1) + (plasma_b >> 1));
        uint8_t color_b = (uint8_t)plasma_b;

        buffer[x] = rgb_to_rgb565_dither(color_r, color_g, color_b, x, y, dither_table);
    }
}

void initBootScreen(esp_lcd_panel_handle_t panel)
{
    if (!panel)
        return;

    // Adjust width and height to match your display configuration (e.g. 320x240 or 240x280)
    int display_width = 320;
    int display_height = 240;

    size_t strip_size = display_width * BOOT_SCREEN_STRIP_HEIGHT * sizeof(uint16_t);
    uint16_t *strip_buffer = (uint16_t *)malloc(strip_size);
    if (!strip_buffer)
        return;

    uint8_t dither_table[256];
    const int strips_per_frame = display_height / BOOT_SCREEN_STRIP_HEIGHT;
    const int frame_delay_ms = 1000 / BOOT_SCREEN_FPS;

    for (int frame = 0; frame < BOOT_SCREEN_DURATION_FRAMES; frame++)
    {
        uint64_t frame_start = esp_timer_get_time();

        // Update backlight brightness via PWM
        ugpio_pwm_set_duty(BACKLIGHT_PIN, calculate_brightness(frame));

        // Randomize dither table each frame
        for (size_t i = 0; i < 256; ++i)
        {
            dither_table[i] = (uint8_t)(esp_random() & 0xff);
        }

        // Render and send frame strip by strip using standard esp_lcd panel API
        for (int strip = 0; strip < strips_per_frame; strip++)
        {
            int strip_y = strip * BOOT_SCREEN_STRIP_HEIGHT;

            for (int y = 0; y < BOOT_SCREEN_STRIP_HEIGHT; y++)
            {
                render_plasma_line(&strip_buffer[y * display_width], strip_y + y, frame, display_width, dither_table);
            }

            // Draw bitmap strip (note: esp_lcd coordinates are x_start, y_start, x_end, y_end exclusive)
            esp_lcd_panel_draw_bitmap(panel, 0, strip_y, display_width, strip_y + BOOT_SCREEN_STRIP_HEIGHT, strip_buffer);
        }

        // Frame rate limiting
        uint64_t frame_time = (esp_timer_get_time() - frame_start) / 1000;
        if (frame_time < frame_delay_ms)
        {
            vTaskDelay(pdMS_TO_TICKS(frame_delay_ms - frame_time));
        }
    }

    // Ensure backlight is at full brightness after animation completes
    ugpio_pwm_set_duty(BACKLIGHT_PIN, BRIGHTNESS_MAX);

    free(strip_buffer);
}