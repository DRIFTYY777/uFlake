#ifndef APP_LOADER_H_
#define APP_LOADER_H_

#include "app_types.h"

void init_app_loader(lv_group_t *input_group); // Initialize the app loader with the active screen and input group

// load app by its ID
void load_app(uint32_t app_id);
void close_app(uint32_t app_id);

void load_app_by_name(char *app_name);  // Load app by its name
void close_app_by_name(char *app_name); // Close app by its name

//kill the currently running gui app, if any
void exit_app();

#endif // APP_LOADER_H