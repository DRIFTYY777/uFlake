#include "app_manager.h"
#include "gui.h"
#include "uart_icon.h"
#include "uUART.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"

#define TAG "UART_APP"

// ============================================================================
// THEME COLORS
// ============================================================================
#define COLOR_BG_DARK lv_color_hex(0x0D1117)
#define COLOR_ROW_BG lv_color_hex(0x161B22)
#define COLOR_ROW_FOCUS_BG lv_color_hex(0x1D2D44)
#define COLOR_ROW_LOCKED_BG lv_color_hex(0x12161C)
#define COLOR_ACCENT_BLUE lv_color_hex(0x58A6FF)
#define COLOR_BORDER_IDLE lv_color_hex(0x30363D)
#define COLOR_TEXT_PRIMARY lv_color_hex(0xF0F6FC)
#define COLOR_TEXT_MUTED lv_color_hex(0x8B949E)
#define COLOR_STOP_RED lv_color_hex(0xF85149)
#define COLOR_RUN_GREEN lv_color_hex(0x3FB950)

// ============================================================================
// OPTION TABLES
// ============================================================================
static const uart_port_t port_opts[] = {UART_0, UART_1, UART_2};
static const char *port_names[] = {"UART0", "UART1", "UART2"};
#define PORT_COUNT 3

static const int baud_opts[] = {9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600};
static const char *baud_names[] = {"9600", "19200", "38400", "57600", "115200", "230400", "460800", "921600"};
#define BAUD_COUNT 8

static const uart_word_length_t databits_opts[] = {UART_DATA_5_BITS, UART_DATA_6_BITS, UART_DATA_7_BITS, UART_DATA_8_BITS};
static const char *databits_names[] = {"5", "6", "7", "8"};
#define DATABITS_COUNT 4

static const uart_parity_t parity_opts[] = {UART_PARITY_DISABLE, UART_PARITY_EVEN, UART_PARITY_ODD};
static const char *parity_names[] = {"None", "Even", "Odd"};
#define PARITY_COUNT 3

static const uart_stop_bits_t stopbits_opts[] = {UART_STOP_BITS_1, UART_STOP_BITS_1_5, UART_STOP_BITS_2};
static const char *stopbits_names[] = {"1", "1.5", "2"};
#define STOPBITS_COUNT 3

// ============================================================================
// PERSISTENT DRIVER & UI STATE
// ============================================================================
typedef enum
{
    ITEM_PORT = 0,
    ITEM_BAUD,
    ITEM_DATABITS,
    ITEM_PARITY,
    ITEM_STOPBITS,
    ITEM_START_BTN,
    ITEM_COUNT
} uart_ui_item_t;

typedef struct
{
    // Persistent settings & hardware handle (survives app close/reopen)
    int port_idx;
    int baud_idx;
    int databits_idx;
    int parity_idx;
    int stopbits_idx;
    uflake_uart_handle_t uart_handle;
    uflake_uart_config_t uart_cfg;

    // Active UI state (valid only while screen is open)
    bool ui_alive;
    bool edit_mode;
    uint32_t last_toggle_tick;
    lv_group_t *active_group;
    lv_obj_t *rows[ITEM_COUNT];
    lv_obj_t *val_labels[5];
    lv_obj_t *start_label;
    lv_obj_t *status_lbl;
    lv_obj_t *footer_hint_center;
} uart_app_state_t;

static uart_app_state_t s_state = {
    .port_idx = 1,     // Default: UART1
    .baud_idx = 4,     // Default: 115200
    .databits_idx = 3, // Default: 8
    .parity_idx = 0,   // Default: None
    .stopbits_idx = 0, // Default: 1
    .uart_handle = {0},
    .ui_alive = false,
    .edit_mode = false,
    .last_toggle_tick = 0,
    .active_group = NULL,
};

// Public accessor so other apps can use the configured & started UART handle
uflake_uart_handle_t *app_uart_get_handle(void)
{
    return s_state.uart_handle.is_initialized ? &s_state.uart_handle : NULL;
}

// ============================================================================
// HELPERS & VISUAL UPDATES
// ============================================================================
static const char *get_option_text(int item_idx)
{
    switch (item_idx)
    {
    case ITEM_PORT:
        return port_names[s_state.port_idx];
    case ITEM_BAUD:
        return baud_names[s_state.baud_idx];
    case ITEM_DATABITS:
        return databits_names[s_state.databits_idx];
    case ITEM_PARITY:
        return parity_names[s_state.parity_idx];
    case ITEM_STOPBITS:
        return stopbits_names[s_state.stopbits_idx];
    default:
        return "";
    }
}

static void set_edit_mode(bool enable)
{
    if (s_state.uart_handle.is_initialized)
    {
        enable = false;
    }
    s_state.edit_mode = enable;

    // Sync with LVGL's group editing state so input driver sets is_editing = true
    if (s_state.active_group && lv_group_get_editing(s_state.active_group) != enable)
    {
        lv_group_set_editing(s_state.active_group, enable);
    }
}

static void update_ui_state(void)
{
    if (!s_state.ui_alive)
    {
        return;
    }

    bool is_running = s_state.uart_handle.is_initialized;
    if (is_running && s_state.edit_mode)
    {
        set_edit_mode(false);
    }

    lv_obj_t *focused_obj = s_state.active_group ? lv_group_get_focused(s_state.active_group) : NULL;

    for (int i = 0; i < 5; i++)
    {
        if (!s_state.rows[i] || !s_state.val_labels[i])
            continue;

        bool is_focused = (s_state.rows[i] == focused_obj);
        const char *txt = get_option_text(i);

        if (is_running)
        {
            lv_label_set_text(s_state.val_labels[i], txt);
            lv_obj_set_style_text_color(s_state.val_labels[i], COLOR_TEXT_MUTED, 0);
            lv_obj_set_style_bg_color(s_state.rows[i], COLOR_ROW_LOCKED_BG, 0);
            lv_obj_set_style_border_color(s_state.rows[i], COLOR_BORDER_IDLE, 0);
            lv_obj_set_style_border_width(s_state.rows[i], is_focused ? 1 : 0, 0);
        }
        else if (is_focused && s_state.edit_mode)
        {
            lv_label_set_text_fmt(s_state.val_labels[i], "< %s >", txt);
            lv_obj_set_style_text_color(s_state.val_labels[i], COLOR_ACCENT_BLUE, 0);
            lv_obj_set_style_bg_color(s_state.rows[i], COLOR_ROW_FOCUS_BG, 0);
            lv_obj_set_style_border_color(s_state.rows[i], COLOR_ACCENT_BLUE, 0);
            lv_obj_set_style_border_width(s_state.rows[i], 2, 0);
        }
        else if (is_focused)
        {
            lv_label_set_text(s_state.val_labels[i], txt);
            lv_obj_set_style_text_color(s_state.val_labels[i], COLOR_TEXT_PRIMARY, 0);
            lv_obj_set_style_bg_color(s_state.rows[i], COLOR_ROW_BG, 0);
            lv_obj_set_style_border_color(s_state.rows[i], COLOR_ACCENT_BLUE, 0);
            lv_obj_set_style_border_width(s_state.rows[i], 1, 0);
        }
        else
        {
            lv_label_set_text(s_state.val_labels[i], txt);
            lv_obj_set_style_text_color(s_state.val_labels[i], COLOR_TEXT_MUTED, 0);
            lv_obj_set_style_bg_color(s_state.rows[i], COLOR_ROW_BG, 0);
            lv_obj_set_style_border_width(s_state.rows[i], 0, 0);
        }
    }

    // Update Start / Stop Button
    if (s_state.rows[ITEM_START_BTN] && s_state.start_label)
    {
        bool btn_focused = (s_state.rows[ITEM_START_BTN] == focused_obj);
        if (is_running)
        {
            lv_label_set_text(s_state.start_label, LV_SYMBOL_STOP "  Stop UART");
            lv_obj_set_style_text_color(s_state.start_label, COLOR_STOP_RED, 0);
            lv_obj_set_style_border_color(s_state.rows[ITEM_START_BTN],
                                          btn_focused ? COLOR_STOP_RED : COLOR_BORDER_IDLE, 0);
        }
        else
        {
            lv_label_set_text(s_state.start_label, LV_SYMBOL_PLAY "  Start UART");
            lv_obj_set_style_text_color(s_state.start_label, COLOR_TEXT_PRIMARY, 0);
            lv_obj_set_style_border_color(s_state.rows[ITEM_START_BTN],
                                          btn_focused ? COLOR_ACCENT_BLUE : COLOR_BORDER_IDLE, 0);
        }
        lv_obj_set_style_border_width(s_state.rows[ITEM_START_BTN], btn_focused ? 2 : 1, 0);
    }

    // Header status badge
    if (s_state.status_lbl)
    {
        if (is_running)
        {
            lv_label_set_text(s_state.status_lbl, "ACTIVE");
            lv_obj_set_style_text_color(s_state.status_lbl, COLOR_RUN_GREEN, 0);
        }
        else
        {
            lv_label_set_text(s_state.status_lbl, "IDLE");
            lv_obj_set_style_text_color(s_state.status_lbl, COLOR_TEXT_MUTED, 0);
        }
    }

    // Footer hint
    if (s_state.footer_hint_center)
    {
        if (is_running)
        {
            lv_label_set_text(s_state.footer_hint_center, "Stop to Edit");
        }
        else if (s_state.edit_mode)
        {
            lv_label_set_text(s_state.footer_hint_center, "OK Save");
        }
        else
        {
            lv_label_set_text(s_state.footer_hint_center, "OK Edit");
        }
    }
}

static void cycle_option(int item_idx, int dir)
{
    if (s_state.uart_handle.is_initialized)
    {
        return;
    }

    switch (item_idx)
    {
    case ITEM_PORT:
        s_state.port_idx = (s_state.port_idx + dir + PORT_COUNT) % PORT_COUNT;
        break;
    case ITEM_BAUD:
        s_state.baud_idx = (s_state.baud_idx + dir + BAUD_COUNT) % BAUD_COUNT;
        break;
    case ITEM_DATABITS:
        s_state.databits_idx = (s_state.databits_idx + dir + DATABITS_COUNT) % DATABITS_COUNT;
        break;
    case ITEM_PARITY:
        s_state.parity_idx = (s_state.parity_idx + dir + PARITY_COUNT) % PARITY_COUNT;
        break;
    case ITEM_STOPBITS:
        s_state.stopbits_idx = (s_state.stopbits_idx + dir + STOPBITS_COUNT) % STOPBITS_COUNT;
        break;
    default:
        break;
    }
    update_ui_state();
}

static void toggle_uart_service(void)
{
    // Debounce guard (300ms) prevents key-repeat or press+release double-toggling
    uint32_t now = lv_tick_get();
    if (lv_tick_elaps(s_state.last_toggle_tick) < 300)
    {
        return;
    }
    s_state.last_toggle_tick = now;

    if (!s_state.uart_handle.is_initialized)
    {
        uart_port_t selected_port = port_opts[s_state.port_idx];
        uflake_uart_get_default_config(&s_state.uart_cfg, selected_port);

        s_state.uart_cfg.baud_rate = baud_opts[s_state.baud_idx];
        s_state.uart_cfg.data_bits = databits_opts[s_state.databits_idx];
        s_state.uart_cfg.parity = parity_opts[s_state.parity_idx];
        s_state.uart_cfg.stop_bits = stopbits_opts[s_state.stopbits_idx];

        uflake_result_t res = uflake_uart_init(&s_state.uart_handle, &s_state.uart_cfg);
        if (res == UFLAKE_OK)
        {
            ESP_LOGI(TAG, "UART%d started @ %d baud", selected_port, s_state.uart_cfg.baud_rate);
        }
        else
        {
            ESP_LOGE(TAG, "Failed to init UART%d (err=%d)", selected_port, res);
        }
    }
    else
    {
        uart_port_t active_port = s_state.uart_handle.port;
        uflake_result_t res = uflake_uart_deinit(&s_state.uart_handle);
        if (res == UFLAKE_OK)
        {
            ESP_LOGI(TAG, "UART%d stopped & deinitialized", active_port);
        }
        else
        {
            ESP_LOGE(TAG, "Failed to deinit UART%d (err=%d)", active_port, res);
        }
    }

    update_ui_state();
}

// ============================================================================
// INPUT EVENT HANDLERS
// ============================================================================
static void row_event_cb(lv_event_t *e)
{
    if (!s_state.ui_alive)
    {
        return;
    }

    lv_event_code_t code = lv_event_get_code(e);
    int item_idx = (int)(intptr_t)lv_event_get_user_data(e);

    if (code == LV_EVENT_FOCUSED)
    {
        update_ui_state();
    }
    else if (code == LV_EVENT_DEFOCUSED)
    {
        if (s_state.edit_mode)
        {
            set_edit_mode(false);
        }
        update_ui_state();
    }
    else if (code == LV_EVENT_KEY)
    {
        uint32_t key = lv_event_get_key(e);

        // Start / Stop button
        if (item_idx == ITEM_START_BTN)
        {
            if (key == LV_KEY_ENTER)
            {
                // Only toggle on initial press, ignore long-press key repeats
                lv_indev_t *indev = lv_indev_active();
                if (!indev || lv_indev_get_key(indev) == LV_KEY_ENTER)
                {
                    toggle_uart_service();
                }
            }
            else if (key == LV_KEY_ESC)
            {
                load_app_by_name("App Launcher");
            }
            return;
        }

        // Settings rows (0..4)
        if (key == LV_KEY_ENTER)
        {
            if (!s_state.uart_handle.is_initialized)
            {
                set_edit_mode(!s_state.edit_mode);
                update_ui_state();
            }
        }
        else if (key == LV_KEY_LEFT || key == LV_KEY_DOWN)
        {
            if (s_state.edit_mode && !s_state.uart_handle.is_initialized)
            {
                cycle_option(item_idx, -1);
            }
        }
        else if (key == LV_KEY_RIGHT || key == LV_KEY_UP)
        {
            if (s_state.edit_mode && !s_state.uart_handle.is_initialized)
            {
                cycle_option(item_idx, +1);
            }
        }
        else if (key == LV_KEY_ESC)
        {
            if (s_state.edit_mode)
            {
                set_edit_mode(false);
                update_ui_state();
            }
            else
            {
                load_app_by_name("App Launcher");
            }
        }
    }
}

// Attached to child container so it ALWAYS fires when app_loader runs lv_obj_clean(scr)
static void ui_cleanup_cb(lv_event_t *e)
{
    (void)e;
    s_state.ui_alive = false;
    s_state.edit_mode = false;
    s_state.active_group = NULL;
    s_state.start_label = NULL;
    s_state.status_lbl = NULL;
    s_state.footer_hint_center = NULL;

    for (int i = 0; i < ITEM_COUNT; i++)
    {
        s_state.rows[i] = NULL;
    }
    for (int i = 0; i < 5; i++)
    {
        s_state.val_labels[i] = NULL;
    }
}

// ============================================================================
// MAIN SCREEN BUILDER (320x240)
// ============================================================================
void uartScreen(lv_obj_t *scr, lv_group_t *input_group)
{
    // Mark UI inactive before cleaning screen so any DEFOCUSED events are safely ignored
    s_state.ui_alive = false;
    s_state.edit_mode = false;

    if (input_group)
    {
        lv_group_set_editing(input_group, false);
        lv_group_remove_all_objs(input_group);
        lv_group_set_wrap(input_group, true);
    }

    lv_obj_clean(scr);
    s_state.active_group = input_group;

    // Root Screen Style
    lv_obj_set_style_bg_color(scr, COLOR_BG_DARK, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // ------------------------------------------------------------------------
    // 1. TOP HEADER BAR (320 x 32)
    // ------------------------------------------------------------------------
    lv_obj_t *header = lv_obj_create(scr);
    lv_obj_set_size(header, 320, 32);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(header, 1, 0);
    lv_obj_set_style_border_side(header, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(header, COLOR_BORDER_IDLE, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_pad_hor(header, 10, 0);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title_lbl = lv_label_create(header);
    lv_label_set_text(title_lbl, LV_SYMBOL_LEFT "  UART setup");
    lv_obj_set_style_text_color(title_lbl, COLOR_TEXT_PRIMARY, 0);
    lv_obj_set_style_text_font(title_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(title_lbl, LV_ALIGN_LEFT_MID, 0, 0);

    s_state.status_lbl = lv_label_create(header);
    lv_obj_set_style_text_font(s_state.status_lbl, &lv_font_montserrat_12, 0);
    lv_obj_align(s_state.status_lbl, LV_ALIGN_RIGHT_MID, 0, 0);

    // ------------------------------------------------------------------------
    // 2. SETTINGS CONTAINER (320 x 182)
    // ------------------------------------------------------------------------
    lv_obj_t *list_cont = lv_obj_create(scr);
    lv_obj_set_size(list_cont, 320, 182);
    lv_obj_align(list_cont, LV_ALIGN_TOP_MID, 0, 33);
    lv_obj_set_style_bg_opa(list_cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list_cont, 0, 0);
    lv_obj_set_style_pad_hor(list_cont, 8, 0);
    lv_obj_set_style_pad_ver(list_cont, 4, 0);
    lv_obj_set_flex_flow(list_cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list_cont, 4, 0);
    lv_obj_clear_flag(list_cont, LV_OBJ_FLAG_SCROLLABLE);

    // Fires reliably when app_loader runs lv_obj_clean(scr) on exit
    lv_obj_add_event_cb(list_cont, ui_cleanup_cb, LV_EVENT_DELETE, NULL);

    const char *row_titles[5] = {"Port", "Baud rate", "Data bits", "Parity", "Stop bits"};

    for (int i = 0; i < 5; i++)
    {
        lv_obj_t *row = lv_obj_create(list_cont);
        lv_obj_set_size(row, 304, 24);
        lv_obj_set_style_bg_color(row, COLOR_ROW_BG, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(row, 5, 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_pad_hor(row, 10, 0);
        lv_obj_set_style_pad_ver(row, 0, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

        // Required so LVGL keypad group allows focusing & entering edit mode
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICK_FOCUSABLE);
        // lv_obj_add_flag(row, LV_OBJ_FLAG_EDITABLE);

        lv_obj_t *lbl_name = lv_label_create(row);
        lv_label_set_text(lbl_name, row_titles[i]);
        lv_obj_set_style_text_color(lbl_name, COLOR_TEXT_PRIMARY, 0);
        lv_obj_set_style_text_font(lbl_name, &lv_font_montserrat_14, 0);
        lv_obj_align(lbl_name, LV_ALIGN_LEFT_MID, 0, 0);

        lv_obj_t *lbl_val = lv_label_create(row);
        lv_label_set_text(lbl_val, get_option_text(i));
        lv_obj_set_style_text_color(lbl_val, COLOR_TEXT_MUTED, 0);
        lv_obj_set_style_text_font(lbl_val, &lv_font_montserrat_14, 0);
        lv_obj_align(lbl_val, LV_ALIGN_RIGHT_MID, 0, 0);

        s_state.rows[i] = row;
        s_state.val_labels[i] = lbl_val;

        lv_obj_add_event_cb(row, row_event_cb, LV_EVENT_ALL, (void *)(intptr_t)i);
        if (input_group)
        {
            lv_group_add_obj(input_group, row);
        }
    }

    // ------------------------------------------------------------------------
    // 3. START / STOP UART ACTION BUTTON
    // ------------------------------------------------------------------------
    lv_obj_t *btn_start = lv_button_create(list_cont);
    lv_obj_set_size(btn_start, 304, 28);
    lv_obj_set_style_bg_color(btn_start, COLOR_BG_DARK, 0);
    lv_obj_set_style_bg_opa(btn_start, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn_start, COLOR_BORDER_IDLE, 0);
    lv_obj_set_style_border_width(btn_start, 1, 0);
    lv_obj_set_style_radius(btn_start, 5, 0);
    lv_obj_set_style_shadow_width(btn_start, 0, 0);

    s_state.start_label = lv_label_create(btn_start);
    lv_obj_set_style_text_font(s_state.start_label, &lv_font_montserrat_14, 0);
    lv_obj_center(s_state.start_label);

    s_state.rows[ITEM_START_BTN] = btn_start;
    lv_obj_add_event_cb(btn_start, row_event_cb, LV_EVENT_ALL, (void *)(intptr_t)ITEM_START_BTN);
    if (input_group)
    {
        lv_group_add_obj(input_group, btn_start);
    }

    // ------------------------------------------------------------------------
    // 4. BOTTOM FOOTER BAR (320 x 24)
    // ------------------------------------------------------------------------
    lv_obj_t *footer = lv_obj_create(scr);
    lv_obj_set_size(footer, 320, 24);
    lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(footer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(footer, 1, 0);
    lv_obj_set_style_border_side(footer, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(footer, COLOR_BORDER_IDLE, 0);
    lv_obj_set_style_radius(footer, 0, 0);
    lv_obj_set_style_pad_hor(footer, 10, 0);
    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *hint_left = lv_label_create(footer);
    lv_label_set_text(hint_left, LV_SYMBOL_UP LV_SYMBOL_DOWN " Move");
    lv_obj_set_style_text_color(hint_left, COLOR_TEXT_MUTED, 0);
    lv_obj_set_style_text_font(hint_left, &lv_font_montserrat_12, 0);
    lv_obj_align(hint_left, LV_ALIGN_LEFT_MID, 0, 0);

    s_state.footer_hint_center = lv_label_create(footer);
    lv_obj_set_style_text_color(s_state.footer_hint_center, COLOR_ACCENT_BLUE, 0);
    lv_obj_set_style_text_font(s_state.footer_hint_center, &lv_font_montserrat_12, 0);
    lv_obj_align(s_state.footer_hint_center, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *hint_right = lv_label_create(footer);
    lv_label_set_text(hint_right, LV_SYMBOL_LEFT " Back");
    lv_obj_set_style_text_color(hint_right, COLOR_TEXT_MUTED, 0);
    lv_obj_set_style_text_font(hint_right, &lv_font_montserrat_12, 0);
    lv_obj_align(hint_right, LV_ALIGN_RIGHT_MID, 0, 0);

    s_state.ui_alive = true;

    if (input_group)
    {
        if (s_state.uart_handle.is_initialized)
        {
            lv_group_focus_obj(s_state.rows[ITEM_START_BTN]);
        }
        else
        {
            lv_group_focus_obj(s_state.rows[ITEM_BAUD]);
        }
    }

    update_ui_state();
}

app_descriptor_t app_uart = {
    .name = "UART",
    .icon = LV_SYMBOL_DIRECTORY,
    // .icon = LV_IMAGE_DECLARE(uart_icon),
    .category = APP,
    .subtype = GUI,
    .type = APP_INTERNAL,
    .entry_gui = uartScreen,
};