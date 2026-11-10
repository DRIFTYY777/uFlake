#if !defined(INPUT_H)
#define INPUT_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#ifdef __cplusplus
extern "C"
{
#endif

    typedef enum
    {
        InputKeyNone = 0,
        InputKeyUp,
        InputKeyDown,
        InputKeyLeft,
        InputKeyRight,
        InputKeyOk,
        InputKeyBack
    } InputKey;

    void input_init(void);
    void input_get_key_event(InputKey *key);

#ifdef __cplusplus
}
#endif

#endif // INPUT_H
