#include "widgets.h"
#include <stdlib.h>

// ============================================================================
// THEME STYLING (Matches uFlake Dark UI)
// ============================================================================
#define MSGBOX_BG_COLOR lv_color_hex(0x161B22)
#define MSGBOX_HEADER_COLOR lv_color_hex(0x0D1117)
#define MSGBOX_BORDER_COLOR lv_color_hex(0x58A6FF)
#define MSGBOX_BTN_BG_IDLE lv_color_hex(0x21262D)
#define MSGBOX_BTN_BG_FOCUS lv_color_hex(0x1D2D44)
#define MSGBOX_TEXT_PRIMARY lv_color_hex(0xF0F6FC)
#define MSGBOX_TEXT_MUTED lv_color_hex(0x8B949E)

typedef struct
{
    lv_obj_t *backdrop;
    lv_obj_t *msgbox;
    lv_group_t *modal_group;
    lv_group_t *prev_group;
    lv_obj_t *prev_focused;
    bool prev_editing;
    bool has_buttons;
    bool closing;
    int result_btn;
    msgbox_result_cb_t cb;
    void *user_data;
    uint32_t open_tick;
} msgbox_ctx_t;

static msgbox_ctx_t *s_active_ctx = NULL;
static uint32_t s_last_close_tick = 0;

// ============================================================================
// INDEV GROUP HELPERS
// ============================================================================
static lv_group_t *get_keypad_group(void)
{
    lv_indev_t *indev = lv_indev_get_next(NULL);
    while (indev)
    {
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_KEYPAD)
        {
            return lv_indev_get_group(indev);
        }
        indev = lv_indev_get_next(indev);
    }
    return lv_group_get_default();
}

static void bind_all_keypads_to_group(lv_group_t *grp)
{
    lv_indev_t *indev = lv_indev_get_next(NULL);
    while (indev)
    {
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_KEYPAD)
        {
            lv_indev_set_group(indev, grp);
        }
        indev = lv_indev_get_next(indev);
    }
}

static void finish_close_async_cb(void *arg)
{
    msgbox_ctx_t *ctx = (msgbox_ctx_t *)arg;
    if (!ctx)
        return;

    msgbox_result_cb_t user_cb = ctx->cb;
    void *user_data = ctx->user_data;
    int btn_index = ctx->result_btn;
    lv_group_t *prev_group = ctx->prev_group;
    lv_obj_t *prev_focused = ctx->prev_focused;
    bool prev_editing = ctx->prev_editing;
    lv_group_t *modal_group = ctx->modal_group;

    free(ctx);

    if (modal_group)
    {
        lv_group_delete(modal_group);
    }

    if (prev_group)
    {
        bind_all_keypads_to_group(prev_group);
        lv_group_set_editing(prev_group, prev_editing);
        if (prev_focused && lv_obj_is_valid(prev_focused))
        {
            lv_group_focus_obj(prev_focused);
        }
    }

    if (user_cb)
    {
        user_cb(btn_index, user_data);
    }
}

// ============================================================================
// CLOSE & RESTORE FOCUS
// ============================================================================
// static void close_msgbox_internal(msgbox_ctx_t *ctx, int btn_index)
// {
//     if (!ctx)
//         return;

//     if (s_active_ctx == ctx)
//     {
//         s_active_ctx = NULL;
//     }

//     msgbox_result_cb_t user_cb = ctx->cb;
//     void *user_data = ctx->user_data;
//     lv_group_t *prev_group = ctx->prev_group;
//     lv_obj_t *prev_focused = ctx->prev_focused;
//     bool prev_editing = ctx->prev_editing;
//     lv_group_t *modal_group = ctx->modal_group;
//     lv_obj_t *backdrop = ctx->backdrop;

//     free(ctx);

//     // 1. Restore keypad indev back to the app's group BEFORE deleting modal objects
//     if (prev_group)
//     {
//         bind_all_keypads_to_group(prev_group);
//         lv_group_set_editing(prev_group, prev_editing);
//         if (prev_focused && lv_obj_is_valid(prev_focused))
//         {
//             lv_group_focus_obj(prev_focused);
//         }
//     }

//     // 2. Delete temporary modal group and overlay UI
//     if (modal_group)
//     {
//         lv_group_delete(modal_group);
//     }
//     if (backdrop && lv_obj_is_valid(backdrop))
//     {
//         lv_obj_delete(backdrop);
//     }

//     // 3. Notify caller after UI is cleanly restored
//     if (user_cb)
//     {
//         user_cb(btn_index, user_data);
//     }
// }

static void close_msgbox_internal(msgbox_ctx_t *ctx, int btn_index)
{
    if (!ctx || ctx->closing)
        return;
    ctx->closing = true;
    ctx->result_btn = btn_index;
    s_last_close_tick = lv_tick_get();

    if (s_active_ctx == ctx)
    {
        s_active_ctx = NULL;
    }

    // Detach keypad from modal_group immediately so no further keys hit deleted widgets
    bind_all_keypads_to_group(NULL);

    if (ctx->backdrop && lv_obj_is_valid(ctx->backdrop))
    {
        lv_obj_del_async(ctx->backdrop);
    }

    lv_async_call(finish_close_async_cb, ctx);
}

void message_box_close_active(void)
{
    if (s_active_ctx)
    {
        close_msgbox_internal(s_active_ctx, -1);
    }
}

// ============================================================================
// EVENT HANDLERS
// ============================================================================
static void msgbox_btn_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    msgbox_ctx_t *ctx = (msgbox_ctx_t *)lv_event_get_user_data(e);
    if (!ctx)
        return;

    lv_obj_t *btn = lv_event_get_target(e);
    int btn_idx = (int)(intptr_t)lv_obj_get_user_data(btn);

    if (code == LV_EVENT_FOCUSED)
    {
        lv_obj_set_style_bg_color(btn, MSGBOX_BTN_BG_FOCUS, 0);
        lv_obj_set_style_border_color(btn, MSGBOX_BORDER_COLOR, 0);
        lv_obj_set_style_border_width(btn, 2, 0);
    }
    else if (code == LV_EVENT_DEFOCUSED)
    {
        lv_obj_set_style_bg_color(btn, MSGBOX_BTN_BG_IDLE, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(0x30363D), 0);
        lv_obj_set_style_border_width(btn, 1, 0);
    }
    else if (code == LV_EVENT_KEY)
    {
        // Ignore leftover key release/repeat from the button press that opened the dialog
        if (lv_tick_elaps(ctx->open_tick) < 200)
            return;

        uint32_t key = lv_event_get_key(e);
        if (key == LV_KEY_ENTER)
        {
            close_msgbox_internal(ctx, btn_idx);
        }
        else if (key == LV_KEY_ESC)
        {
            close_msgbox_internal(ctx, -1);
        }
    }
    else if (code == LV_EVENT_CLICKED)
    {
        if (lv_tick_elaps(ctx->open_tick) < 200)
            return;
        close_msgbox_internal(ctx, btn_idx);
    }
}

static void msgbox_buttonless_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    msgbox_ctx_t *ctx = (msgbox_ctx_t *)lv_event_get_user_data(e);
    if (!ctx)
        return;

    if (code == LV_EVENT_KEY)
    {
        if (lv_tick_elaps(ctx->open_tick) < 200)
            return;

        uint32_t key = lv_event_get_key(e);
        // Dismiss on Back (ESC) as requested when no buttons exist
        if (key == LV_KEY_ESC)
        {
            close_msgbox_internal(ctx, -1);
        }
    }
}

// ============================================================================
// PUBLIC API
// ============================================================================
lv_obj_t *message_box_show(lv_group_t *app_group, const char *title, const char *message, const char *btn1_text, const char *btn2_text, msgbox_result_cb_t cb, void *user_data)
{
    // Close any pre-existing modal first so groups never stack/leak
    if (s_active_ctx)
    {
        close_msgbox_internal(s_active_ctx, -1);
    }

    msgbox_ctx_t *ctx = (msgbox_ctx_t *)calloc(1, sizeof(msgbox_ctx_t));
    if (!ctx)
        return NULL;

    // 1. Capture active app group & focused widget so we can restore them cleanly
    lv_group_t *prev_grp = app_group ? app_group : get_keypad_group();
    ctx->prev_group = prev_grp;
    ctx->prev_focused = prev_grp ? lv_group_get_focused(prev_grp) : NULL;
    ctx->prev_editing = prev_grp ? lv_group_get_editing(prev_grp) : false;
    ctx->cb = cb;
    ctx->user_data = user_data;
    ctx->has_buttons = (btn1_text != NULL || btn2_text != NULL);
    ctx->open_tick = lv_tick_get();

    // 2. Create isolated temporary group for this overlay
    ctx->modal_group = lv_group_create();
    lv_group_set_wrap(ctx->modal_group, true);
    lv_group_set_editing(ctx->modal_group, false);

    // 3. Full-screen semi-transparent backdrop on lv_layer_top() (blocks background clicks)
    lv_obj_t *backdrop = lv_obj_create(lv_layer_top());
    lv_obj_set_size(backdrop, lv_pct(100), lv_pct(100));
    lv_obj_align(backdrop, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(backdrop, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(backdrop, LV_OPA_70, 0);
    lv_obj_set_style_border_width(backdrop, 0, 0);
    lv_obj_set_style_radius(backdrop, 0, 0);
    lv_obj_set_style_pad_all(backdrop, 0, 0);
    lv_obj_clear_flag(backdrop, LV_OBJ_FLAG_SCROLLABLE);
    ctx->backdrop = backdrop;

    // 4. Create Message Box centered inside backdrop
    lv_obj_t *mbox = lv_msgbox_create(backdrop);
    lv_obj_set_width(mbox, 270);
    lv_obj_set_style_max_height(mbox, 200, 0);
    lv_obj_center(mbox);
    lv_obj_set_style_bg_color(mbox, MSGBOX_BG_COLOR, 0);
    lv_obj_set_style_bg_opa(mbox, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(mbox, MSGBOX_BORDER_COLOR, 0);
    lv_obj_set_style_border_width(mbox, 2, 0);
    lv_obj_set_style_radius(mbox, 8, 0);
    lv_obj_set_style_shadow_width(mbox, 16, 0);
    lv_obj_set_style_shadow_color(mbox, lv_color_black(), 0);
    ctx->msgbox = mbox;

    // Title Bar
    if (title)
    {
        lv_msgbox_add_title(mbox, title);
        lv_obj_t *hdr = lv_msgbox_get_header(mbox);
        if (hdr)
        {
            lv_obj_set_style_bg_color(hdr, MSGBOX_HEADER_COLOR, 0);
            lv_obj_set_style_bg_opa(hdr, LV_OPA_COVER, 0);
            lv_obj_set_style_text_color(hdr, MSGBOX_TEXT_PRIMARY, 0);
            lv_obj_set_style_text_font(hdr, &lv_font_montserrat_14, 0);
            lv_obj_set_style_pad_hor(hdr, 10, 0);
        }
    }

    // Body Message Text
    lv_obj_t *txt = lv_msgbox_add_text(mbox, message ? message : "");
    if (txt)
    {
        lv_obj_set_style_text_color(txt, MSGBOX_TEXT_PRIMARY, 0);
        lv_obj_set_style_text_font(txt, &lv_font_montserrat_12, 0);
    }

    // Content area padding
    lv_obj_t *content = lv_msgbox_get_content(mbox);
    if (content)
    {
        lv_obj_set_style_pad_all(content, 10, 0);
    }

    // 5. Configure Buttons OR Buttonless Back-to-Close Focus
    if (ctx->has_buttons)
    {
        const char *labels[2] = {btn1_text, btn2_text};
        lv_obj_t *first_btn = NULL;

        for (int i = 0; i < 2; i++)
        {
            if (!labels[i])
                continue;

            lv_obj_t *btn = lv_msgbox_add_footer_button(mbox, labels[i]);
            lv_obj_set_height(btn, 28);
            lv_obj_set_style_bg_color(btn, MSGBOX_BTN_BG_IDLE, 0);
            lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
            lv_obj_set_style_border_color(btn, lv_color_hex(0x30363D), 0);
            lv_obj_set_style_border_width(btn, 1, 0);
            lv_obj_set_style_radius(btn, 5, 0);
            lv_obj_set_style_text_color(btn, MSGBOX_TEXT_PRIMARY, 0);
            lv_obj_set_style_text_font(btn, &lv_font_montserrat_12, 0);

            // Store button index (0 or 1) in button user_data
            lv_obj_set_user_data(btn, (void *)(intptr_t)i);
            lv_obj_add_event_cb(btn, msgbox_btn_event_cb, LV_EVENT_ALL, ctx);
            lv_group_add_obj(ctx->modal_group, btn);

            if (!first_btn)
            {
                first_btn = btn;
            }
        }

        lv_obj_t *footer = lv_msgbox_get_footer(mbox);
        if (footer)
        {
            lv_obj_set_style_pad_ver(footer, 6, 0);
            lv_obj_set_style_pad_hor(footer, 10, 0);
            lv_obj_set_style_pad_column(footer, 10, 0);
        }

        // Bind keypad to modal group and focus first button
        bind_all_keypads_to_group(ctx->modal_group);
        if (first_btn)
        {
            lv_group_focus_obj(first_btn);
        }
    }
    else
    {
        // No buttons: show subtle footer hint and allow Back (LV_KEY_ESC) to close
        lv_obj_t *hint = lv_msgbox_add_text(mbox, "Press Back to dismiss");
        if (hint)
        {
            lv_obj_set_style_text_color(hint, MSGBOX_TEXT_MUTED, 0);
            lv_obj_set_style_text_font(hint, &lv_font_montserrat_12, 0);
        }

        lv_obj_add_flag(mbox, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(mbox, LV_OBJ_FLAG_CLICK_FOCUSABLE);
        lv_obj_add_event_cb(mbox, msgbox_buttonless_event_cb, LV_EVENT_KEY, ctx);

        lv_group_add_obj(ctx->modal_group, mbox);
        bind_all_keypads_to_group(ctx->modal_group);
        lv_group_focus_obj(mbox);
    }

    s_active_ctx = ctx;
    return mbox;
}

void message_box(lv_obj_t *parent, lv_group_t *group, const char *title, const char *message)
{
    (void)parent; // Always renders on lv_layer_top() to overlay any app cleanly
    message_box_show(group, title, message, NULL, NULL, NULL, NULL);
}