#if !defined(APP_MANAGER_H_)
#define APP_MANAGER_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#include "app_types.h"
#include "app_loader.h"

    void app_manager_init(lv_group_t *input_group); // Initialize the app manager with the active screen and input group
    uint32_t register_app(app_descriptor_t *app_desc);
    void unregister_app(uint32_t app_id);

    uint32_t get_app_count(void);
    char *get_app_name(uint32_t app_id);

    char *get_running_app_name(void);

    uint32_t get_registered_app_count(void);
    app_descriptor_t *get_registered_app(uint32_t index);

#ifdef __cplusplus
}
#endif

#endif // APP_MANAGER_H_
