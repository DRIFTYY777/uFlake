#include "app_manager.h"
#include "gui.h"
#include "uI2c.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"

#define TAG "I2C_APP"

// ============================================================================
// THEME COLORS
// ============================================================================
#define COLOR_BG_DARK lv_color_hex(0x0D1117)
#define COLOR_ROW_BG lv_color_hex(0x161B22)
#define COLOR_ROW_FOCUS_BG lv_color_hex(0x1D2D44)
#define COLOR_ACCENT_BLUE lv_color_hex(0x58A6FF)
#define COLOR_BORDER_IDLE lv_color_hex(0x30363D)
#define COLOR_TEXT_PRIMARY lv_color_hex(0xF0F6FC)
#define COLOR_TEXT_MUTED lv_color_hex(0x8B949E)
#define COLOR_BADGE_GREEN lv_color_hex(0x3FB950)
#define COLOR_WARN_AMBER lv_color_hex(0xD29922)

// ============================================================================
// PORT OPTIONS & KNOWN DEVICE LOOKUP
// ============================================================================
static const i2c_port_t i2c_ports[] = {UI2C_PORT_0, UI2C_PORT_1};
static const char *i2c_port_names[] = {"I2C0", "I2C1"};
#define I2C_PORT_COUNT 2
#define MAX_SCAN_DEVICES 32

static const char *lookup_known_device(uint8_t addr)
{
    switch (addr)
    {
    case 0x20:
    case 0x21:
    case 0x22:
    case 0x23:
    case 0x24:
    case 0x25:
    case 0x26:
    case 0x27:
        return "PCA9555 / PCF8574";
    case 0x3C:
    case 0x3D:
        return "SSD1306 OLED";
    case 0x40:
        return "INA219 / PCA9685";
    case 0x48:
    case 0x49:
    case 0x4A:
    case 0x4B:
        return "ADS1115 / TMP102";
    case 0x50:
    case 0x51:
    case 0x52:
    case 0x53:
        return "AT24Cxx EEPROM";
    case 0x57:
        return "MAX30102 / EEPROM";
    case 0x68:
        return "MPU6050 / DS3231";
    case 0x69:
        return "MPU6050 / BMI160";
    case 0x76:
    case 0x77:
        return "BME280 / BMP280";
    default:
        return "Unknown Device";
    }
}

// ============================================================================
// APP STATE
// ============================================================================
typedef enum
{
    ITEM_PORT_SELECT = 0,
    ITEM_SCAN_BTN,
    ITEM_STATIC_COUNT
} i2c_fixed_item_t;

typedef struct
{
    int port_idx;
    uint8_t found_addrs[MAX_SCAN_DEVICES];
    size_t found_count;
    esp_err_t last_scan_err;

    bool ui_alive;
    bool edit_mode;
    uint32_t last_action_tick;

    lv_group_t *active_group;
    lv_obj_t *port_row;
    lv_obj_t *port_val_lbl;
    lv_obj_t *scan_btn;
    lv_obj_t *dev_list;
    lv_obj_t *count_lbl;
    lv_obj_t *footer_hint_center;
} i2c_app_state_t;

static i2c_app_state_t s_state = {
    .port_idx = 0, // Default: I2C0
    .found_count = 0,
    .last_scan_err = ESP_OK,
    .ui_alive = false,
    .edit_mode = false,
    .last_action_tick = 0,
    .active_group = NULL,
};

// ============================================================================
// FORWARD DECLARATIONS
// ============================================================================
static void update_ui_state(void);
static void run_bus_scan(void);

// ============================================================================
// HELPERS & UI REFRESH
// ============================================================================
static void set_edit_mode(bool enable)
{
    s_state.edit_mode = enable;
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

    lv_obj_t *focused_obj = s_state.active_group ? lv_group_get_focused(s_state.active_group) : NULL;

    // 1. Port Selector Row
    if (s_state.port_row && s_state.port_val_lbl)
    {
        bool port_focused = (s_state.port_row == focused_obj);
        const char *pname = i2c_port_names[s_state.port_idx];

        if (port_focused && s_state.edit_mode)
        {
            lv_label_set_text_fmt(s_state.port_val_lbl, "< %s >", pname);
            lv_obj_set_style_text_color(s_state.port_val_lbl, COLOR_ACCENT_BLUE, 0);
            lv_obj_set_style_bg_color(s_state.port_row, COLOR_ROW_FOCUS_BG, 0);
            lv_obj_set_style_border_color(s_state.port_row, COLOR_ACCENT_BLUE, 0);
            lv_obj_set_style_border_width(s_state.port_row, 2, 0);
        }
        else if (port_focused)
        {
            lv_label_set_text(s_state.port_val_lbl, pname);
            lv_obj_set_style_text_color(s_state.port_val_lbl, COLOR_TEXT_PRIMARY, 0);
            lv_obj_set_style_bg_color(s_state.port_row, COLOR_ROW_BG, 0);
            lv_obj_set_style_border_color(s_state.port_row, COLOR_ACCENT_BLUE, 0);
            lv_obj_set_style_border_width(s_state.port_row, 1, 0);
        }
        else
        {
            lv_label_set_text(s_state.port_val_lbl, pname);
            lv_obj_set_style_text_color(s_state.port_val_lbl, COLOR_TEXT_MUTED, 0);
            lv_obj_set_style_bg_color(s_state.port_row, COLOR_ROW_BG, 0);
            lv_obj_set_style_border_width(s_state.port_row, 0, 0);
        }
    }

    // 2. Scan Button
    if (s_state.scan_btn)
    {
        bool btn_focused = (s_state.scan_btn == focused_obj);
        lv_obj_set_style_border_color(s_state.scan_btn,
                                      btn_focused ? COLOR_ACCENT_BLUE : COLOR_BORDER_IDLE, 0);
        lv_obj_set_style_border_width(s_state.scan_btn, btn_focused ? 2 : 1, 0);
    }

    // 3. Header Count Badge
    if (s_state.count_lbl)
    {
        if (s_state.last_scan_err != ESP_OK)
        {
            lv_label_set_text(s_state.count_lbl, "Not Init");
            lv_obj_set_style_text_color(s_state.count_lbl, COLOR_WARN_AMBER, 0);
        }
        else
        {
            lv_label_set_text_fmt(s_state.count_lbl, "%u found", (unsigned int)s_state.found_count);
            lv_obj_set_style_text_color(s_state.count_lbl,
                                        s_state.found_count > 0 ? COLOR_BADGE_GREEN : COLOR_TEXT_MUTED, 0);
        }
    }

    // 4. Footer Center Hint
    if (s_state.footer_hint_center)
    {
        if (focused_obj == s_state.port_row)
        {
            lv_label_set_text(s_state.footer_hint_center, s_state.edit_mode ? "OK Done" : "OK Switch");
        }
        else if (focused_obj == s_state.scan_btn)
        {
            lv_label_set_text(s_state.footer_hint_center, "OK Scan");
        }
        else
        {
            lv_label_set_text(s_state.footer_hint_center, "Device Info");
        }
    }
}

static void dev_item_event_cb(lv_event_t *e)
{
    if (!s_state.ui_alive)
        return;

    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *row = lv_event_get_target(e);

    if (code == LV_EVENT_FOCUSED)
    {
        lv_obj_set_style_border_color(row, COLOR_ACCENT_BLUE, 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_scroll_to_view(row, LV_ANIM_ON);
        update_ui_state();
    }
    else if (code == LV_EVENT_DEFOCUSED)
    {
        lv_obj_set_style_border_width(row, 0, 0);
        update_ui_state();
    }
    else if (code == LV_EVENT_KEY)
    {
        uint32_t key = lv_event_get_key(e);
        if (key == LV_KEY_ESC)
        {
            load_app_by_name("App Launcher");
        }
    }
}

static void rebuild_device_list(void)
{
    if (!s_state.ui_alive || !s_state.dev_list)
    {
        return;
    }

    // Remove previous device items from group before cleaning container
    if (s_state.active_group)
    {
        uint32_t child_cnt = lv_obj_get_child_count(s_state.dev_list);
        for (uint32_t i = 0; i < child_cnt; i++)
        {
            lv_obj_t *child = lv_obj_get_child(s_state.dev_list, i);
            if (child)
            {
                lv_group_remove_obj(child);
            }
        }
    }

    lv_obj_clean(s_state.dev_list);

    // Status message if bus uninitialized or empty
    if (s_state.last_scan_err != ESP_OK || s_state.found_count == 0)
    {
        lv_obj_t *empty_lbl = lv_label_create(s_state.dev_list);
        if (s_state.last_scan_err != ESP_OK)
        {
            lv_label_set_text_fmt(empty_lbl, "%s bus not initialized\n(%s)",
                                  i2c_port_names[s_state.port_idx],
                                  esp_err_to_name(s_state.last_scan_err));
        }
        else
        {
            lv_label_set_text_fmt(empty_lbl, "No I2C devices found on %s",
                                  i2c_port_names[s_state.port_idx]);
        }
        lv_obj_set_style_text_color(empty_lbl, COLOR_TEXT_MUTED, 0);
        lv_obj_set_style_text_font(empty_lbl, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_align(empty_lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_width(empty_lbl, 290);
        return;
    }

    // Populate found I2C devices
    for (size_t i = 0; i < s_state.found_count; i++)
    {
        uint8_t addr = s_state.found_addrs[i];

        lv_obj_t *item = lv_obj_create(s_state.dev_list);
        lv_obj_set_size(item, 304, 24);
        lv_obj_set_style_bg_color(item, COLOR_ROW_BG, 0);
        lv_obj_set_style_bg_opa(item, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(item, 5, 0);
        lv_obj_set_style_border_width(item, 0, 0);
        lv_obj_set_style_pad_hor(item, 10, 0);
        lv_obj_set_style_pad_ver(item, 0, 0);
        lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(item, LV_OBJ_FLAG_CLICK_FOCUSABLE);

        // Hex Address Badge (Left)
        lv_obj_t *addr_lbl = lv_label_create(item);
        lv_label_set_text_fmt(addr_lbl, "0x%02X", addr);
        lv_obj_set_style_text_color(addr_lbl, COLOR_ACCENT_BLUE, 0);
        lv_obj_set_style_text_font(addr_lbl, &lv_font_montserrat_14, 0);
        lv_obj_align(addr_lbl, LV_ALIGN_LEFT_MID, 0, 0);

        // Device Name / Chip Hint (Right)
        lv_obj_t *name_lbl = lv_label_create(item);
        lv_label_set_text(name_lbl, lookup_known_device(addr));
        lv_obj_set_style_text_color(name_lbl, COLOR_TEXT_PRIMARY, 0);
        lv_obj_set_style_text_font(name_lbl, &lv_font_montserrat_12, 0);
        lv_obj_align(name_lbl, LV_ALIGN_RIGHT_MID, 0, 0);

        lv_obj_add_event_cb(item, dev_item_event_cb, LV_EVENT_ALL, NULL);
        if (s_state.active_group)
        {
            lv_group_add_obj(s_state.active_group, item);
        }
    }
}

static void run_bus_scan(void)
{
    i2c_port_t port = i2c_ports[s_state.port_idx];
    s_state.found_count = 0;
    memset(s_state.found_addrs, 0, sizeof(s_state.found_addrs));

    s_state.last_scan_err = i2c_bus_manager_scan(port, s_state.found_addrs,
                                                 MAX_SCAN_DEVICES, &s_state.found_count);

    if (s_state.last_scan_err == ESP_OK)
    {
        ESP_LOGI(TAG, "%s scan complete: %u device(s) found",
                 i2c_port_names[s_state.port_idx], (unsigned int)s_state.found_count);
    }
    else
    {
        ESP_LOGW(TAG, "%s scan failed: %s",
                 i2c_port_names[s_state.port_idx], esp_err_to_name(s_state.last_scan_err));
    }

    rebuild_device_list();
    update_ui_state();
}

static void switch_i2c_port(int dir)
{
    s_state.port_idx = (s_state.port_idx + dir + I2C_PORT_COUNT) % I2C_PORT_COUNT;
    run_bus_scan();
}

// ============================================================================
// CONTROL EVENT HANDLERS
// ============================================================================
static void control_event_cb(lv_event_t *e)
{
    if (!s_state.ui_alive)
        return;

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

        if (key == LV_KEY_ESC)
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
            return;
        }

        // Port Selector Row
        if (item_idx == ITEM_PORT_SELECT)
        {
            if (key == LV_KEY_ENTER)
            {
                uint32_t now = lv_tick_get();
                if (lv_tick_elaps(s_state.last_action_tick) < 250)
                    return;
                s_state.last_action_tick = now;

                set_edit_mode(!s_state.edit_mode);
                update_ui_state();
            }
            else if (s_state.edit_mode && (key == LV_KEY_LEFT || key == LV_KEY_DOWN))
            {
                switch_i2c_port(-1);
            }
            else if (s_state.edit_mode && (key == LV_KEY_RIGHT || key == LV_KEY_UP))
            {
                switch_i2c_port(+1);
            }
        }
        // Scan Button
        else if (item_idx == ITEM_SCAN_BTN)
        {
            if (key == LV_KEY_ENTER)
            {
                uint32_t now = lv_tick_get();
                if (lv_tick_elaps(s_state.last_action_tick) < 300)
                    return;
                s_state.last_action_tick = now;

                run_bus_scan();
            }
        }
    }
}

static void ui_cleanup_cb(lv_event_t *e)
{
    (void)e;
    s_state.ui_alive = false;
    s_state.edit_mode = false;
    s_state.active_group = NULL;
    s_state.port_row = NULL;
    s_state.port_val_lbl = NULL;
    s_state.scan_btn = NULL;
    s_state.dev_list = NULL;
    s_state.count_lbl = NULL;
    s_state.footer_hint_center = NULL;
}

// ============================================================================
// MAIN SCREEN BUILDER (320x240)
// ============================================================================
void i2cScreen(lv_obj_t *scr, lv_group_t *input_group)
{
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
    lv_label_set_text(title_lbl, LV_SYMBOL_LEFT "  I2C Scanner");
    lv_obj_set_style_text_color(title_lbl, COLOR_TEXT_PRIMARY, 0);
    lv_obj_set_style_text_font(title_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(title_lbl, LV_ALIGN_LEFT_MID, 0, 0);

    s_state.count_lbl = lv_label_create(header);
    lv_obj_set_style_text_font(s_state.count_lbl, &lv_font_montserrat_12, 0);
    lv_obj_align(s_state.count_lbl, LV_ALIGN_RIGHT_MID, 0, 0);

    // ------------------------------------------------------------------------
    // 2. MAIN BODY CONTAINER (320 x 182)
    // ------------------------------------------------------------------------
    lv_obj_t *body = lv_obj_create(scr);
    lv_obj_set_size(body, 320, 182);
    lv_obj_align(body, LV_ALIGN_TOP_MID, 0, 33);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_hor(body, 8, 0);
    lv_obj_set_style_pad_ver(body, 4, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, 5, 0);
    lv_obj_clear_flag(body, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_add_event_cb(body, ui_cleanup_cb, LV_EVENT_DELETE, NULL);

    // --- Top Controls Row (Port Selector + Scan Button side-by-side) ---
    lv_obj_t *ctrl_bar = lv_obj_create(body);
    lv_obj_set_size(ctrl_bar, 304, 28);
    lv_obj_set_style_bg_opa(ctrl_bar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ctrl_bar, 0, 0);
    lv_obj_set_style_pad_all(ctrl_bar, 0, 0);
    lv_obj_set_flex_flow(ctrl_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(ctrl_bar, 6, 0);
    lv_obj_clear_flag(ctrl_bar, LV_OBJ_FLAG_SCROLLABLE);

    // Port Selector Widget (Width: 194)
    lv_obj_t *port_row = lv_obj_create(ctrl_bar);
    lv_obj_set_size(port_row, 194, 28);
    lv_obj_set_style_bg_color(port_row, COLOR_ROW_BG, 0);
    lv_obj_set_style_bg_opa(port_row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(port_row, 5, 0);
    lv_obj_set_style_border_width(port_row, 0, 0);
    lv_obj_set_style_pad_hor(port_row, 10, 0);
    lv_obj_set_style_pad_ver(port_row, 0, 0);
    lv_obj_clear_flag(port_row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_add_flag(port_row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(port_row, LV_OBJ_FLAG_CLICK_FOCUSABLE);
    // lv_obj_add_flag(port_row, LV_OBJ_FLAG_EDITABLE);

    lv_obj_t *port_name_lbl = lv_label_create(port_row);
    lv_label_set_text(port_name_lbl, "I2C Bus");
    lv_obj_set_style_text_color(port_name_lbl, COLOR_TEXT_PRIMARY, 0);
    lv_obj_set_style_text_font(port_name_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(port_name_lbl, LV_ALIGN_LEFT_MID, 0, 0);

    s_state.port_val_lbl = lv_label_create(port_row);
    lv_obj_set_style_text_font(s_state.port_val_lbl, &lv_font_montserrat_14, 0);
    lv_obj_align(s_state.port_val_lbl, LV_ALIGN_RIGHT_MID, 0, 0);

    s_state.port_row = port_row;
    lv_obj_add_event_cb(port_row, control_event_cb, LV_EVENT_ALL, (void *)(intptr_t)ITEM_PORT_SELECT);
    if (input_group)
    {
        lv_group_add_obj(input_group, port_row);
    }

    // Rescan Button (Width: 104)
    lv_obj_t *scan_btn = lv_button_create(ctrl_bar);
    lv_obj_set_size(scan_btn, 104, 28);
    lv_obj_set_style_bg_color(scan_btn, COLOR_ROW_BG, 0);
    lv_obj_set_style_bg_opa(scan_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(scan_btn, COLOR_BORDER_IDLE, 0);
    lv_obj_set_style_border_width(scan_btn, 1, 0);
    lv_obj_set_style_radius(scan_btn, 5, 0);
    lv_obj_set_style_shadow_width(scan_btn, 0, 0);

    lv_obj_t *scan_lbl = lv_label_create(scan_btn);
    lv_label_set_text(scan_lbl, LV_SYMBOL_REFRESH " Scan");
    lv_obj_set_style_text_color(scan_lbl, COLOR_TEXT_PRIMARY, 0);
    lv_obj_set_style_text_font(scan_lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(scan_lbl);

    s_state.scan_btn = scan_btn;
    lv_obj_add_event_cb(scan_btn, control_event_cb, LV_EVENT_ALL, (void *)(intptr_t)ITEM_SCAN_BTN);
    if (input_group)
    {
        lv_group_add_obj(input_group, scan_btn);
    }

    // --- Scrollable Discovered Devices List (304 x 141) ---
    lv_obj_t *dev_list = lv_obj_create(body);
    lv_obj_set_size(dev_list, 304, 141);
    lv_obj_set_style_bg_opa(dev_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(dev_list, 0, 0);
    lv_obj_set_style_pad_all(dev_list, 0, 0);
    lv_obj_set_flex_flow(dev_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(dev_list, 4, 0);
    lv_obj_set_scrollbar_mode(dev_list, LV_SCROLLBAR_MODE_AUTO);
    s_state.dev_list = dev_list;

    // ------------------------------------------------------------------------
    // 3. BOTTOM FOOTER BAR (320 x 24)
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
        lv_group_focus_obj(s_state.port_row);
    }

    // Automatically scan default bus on launch
    run_bus_scan();
}

app_descriptor_t app_i2c = {
    .name = "I2C Scanner",
    .icon = LV_SYMBOL_LOOP,
    .category = APP,
    .subtype = GUI,
    .type = APP_INTERNAL,
    .entry_gui = i2cScreen,
};