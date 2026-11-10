#if !defined(BOOTSCREEN_H_)
#define BOOTSCREEN_H_

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "esp_lcd_panel_io.h"

#define BOOT_SCREEN_STRIP_HEIGHT 30 // Render in strips for memory efficiency
#define BOOT_SCREEN_FPS 60
#define BOOT_SCREEN_DURATION_FRAMES 120 // Show for 2 seconds at 60 FPS

/**
 * @brief Initialize, run the boot screen animation synchronously, and clean up.
 *
 * @param panel Initialized esp_lcd panel handle
 */
void initBootScreen(esp_lcd_panel_handle_t panel);

#endif // BOOTSCREEN_H_