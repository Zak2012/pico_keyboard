#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/time.h"
#include "pico/bootrom.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"

#include "key.pio.h"
#include "rgb.pio.h"

#include "bsp/board_api.h"
#include "tusb.h"

#include "pico/usb_reset_interface.h"
#include "hardware/watchdog.h"
#include "device/usbd_pvt.h"

enum
{
  REPORT_ID_KEYBOARD = 1,
  REPORT_ID_MOUSE,
  REPORT_ID_CONSUMER_CONTROL,
  REPORT_ID_COUNT
};

const PIO pio_rgb = pio0;
static uint offset_rgb;
const uint sm_rgb_strip = 0;
const uint sm_rgb_led = 1;

const PIO pio_key = pio1;
static uint offset_key;
const uint sm_key = 0;

#define RGB2GRB(rgb) (uint32_t) (rgb&0xFF0000) | ((uint32_t) (rgb&0xFF00) << 16) | (uint32_t) (rgb&0xFF)

static inline void rgb_led_put(uint32_t rgb) 
{
    pio_sm_put_blocking(pio_rgb, sm_rgb_led, RGB2GRB(rgb) << 8u);
}

static void rgb_strip_put(  uint32_t rgb0,uint32_t rgb1, uint32_t rgb2, uint32_t rgb3,
                            uint32_t rgb4, uint32_t rgb5, uint32_t rgb6, uint32_t rgb7)
{
    pio_sm_put_blocking(pio_rgb, sm_rgb_strip, RGB2GRB(rgb0) << 8u);
    pio_sm_put_blocking(pio_rgb, sm_rgb_strip, RGB2GRB(rgb1) << 8u);
    pio_sm_put_blocking(pio_rgb, sm_rgb_strip, RGB2GRB(rgb2) << 8u);
    pio_sm_put_blocking(pio_rgb, sm_rgb_strip, RGB2GRB(rgb3) << 8u);
    pio_sm_put_blocking(pio_rgb, sm_rgb_strip, RGB2GRB(rgb4) << 8u);
    pio_sm_put_blocking(pio_rgb, sm_rgb_strip, RGB2GRB(rgb5) << 8u);
    pio_sm_put_blocking(pio_rgb, sm_rgb_strip, RGB2GRB(rgb6) << 8u);
    pio_sm_put_blocking(pio_rgb, sm_rgb_strip, RGB2GRB(rgb7) << 8u);
    
}

static void rgb_program_init(PIO pio, uint sm, uint offset, uint pin, float freq, bool rgbw) 
{

    pio_gpio_init(pio, pin);
    pio_sm_set_consecutive_pindirs(pio, sm, pin, 1, true);

    pio_sm_config c = rgb_program_get_default_config(offset);
    sm_config_set_sideset_pins(&c, pin);
    sm_config_set_out_shift(&c, false, true, rgbw ? 32 : 24);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);

    int cycles_per_bit = rgb_T1 + rgb_T2 + rgb_T3;
    float div = clock_get_hz(clk_sys) / (freq * cycles_per_bit);
    sm_config_set_clkdiv(&c, div);

    pio_sm_init(pio, sm, offset, &c);
    pio_sm_set_enabled(pio, sm, true);
}

typedef union {
    uint8_t row[16];
    uint32_t fifo[4];

} raw_key;

static raw_key prev_key;
static raw_key current_key;
static uint8_t key_list[6] = {0,0,0,0,0,0};
static uint8_t modifier = 0;
static uint8_t key_num = 0;

static uint32_t rgb_led[9];

const uint8_t caps_led_pin = 26;
static bool fn_flag = false;
static bool fn_lock = true;

static void key_add(uint8_t address)
{
    if (key_num >= 6)
    {
        return;
    }
    for (uint8_t i = 0; i < key_num; i++)
    {
        if (address == key_list[i])
        {
            return;
        }
    }
    key_list[key_num++] = address;
}

static inline bool prev_key_read(uint8_t address)
{
    return (bool)(prev_key.row[(0xF0 & address) >> 4] & (0x01 << (0x0F & address) >> 0));
}

static inline bool current_key_read(uint8_t address)
{
    return (bool)(current_key.row[(0xF0 & address) >> 4] & (0x01 << (0x0F & address) >> 0));
}

void key_handler()
{
    // bool a = pio_interrupt_get(pio_key, 0);
    // rgb_strip_put(0xFFFFFF*a, 0,0,0,0,0,0,0);
    uint32_t A1 = pio_sm_get_rx_fifo_level(pio_key, sm_key); 
    if (A1 >= 4)
    {
        uint32_t L1 = pio_sm_get_blocking(pio_key, sm_key);
        uint32_t L2 = pio_sm_get_blocking(pio_key, sm_key);
        uint32_t L3 = pio_sm_get_blocking(pio_key, sm_key);
        uint32_t L4 = pio_sm_get_blocking(pio_key, sm_key);
        current_key.fifo[0]= L1;
        current_key.fifo[1]= L2;
        current_key.fifo[2]= L3;
        current_key.fifo[3]= L4;

        // address to access

        // uint32_t T = L1 + L2 + L3 + L4;
        // printf("%d:%d - %08X,%08X,%08X,%08X\n",A1,T>0,L1,L2,L3,L4);
    }
    // printf("a\n");
    pio_sm_clear_fifos(pio_key, sm_key);
    pio_interrupt_clear(pio_key, 0);
}

static void key_program_init(PIO pio, uint sm, uint offset)
{
    for (int i = 3; i <= 15; i++)
    {
        pio_gpio_init(pio, i);
    }
    pio_sm_set_consecutive_pindirs(pio, sm, 3, 5, true);
    pio_sm_set_consecutive_pindirs(pio, sm, 8, 8, false);
    for (int i = 8; i <= 15; i++)
    {
        gpio_pull_down(i);
    }


    pio_sm_config c = key_program_get_default_config(offset);
    sm_config_set_in_pins(&c, 8);
    sm_config_set_out_pins(&c, 3, 4);
    sm_config_set_in_shift(&c, false, false, 0);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);

    sm_config_set_set_pins(&c, 7, 1);
    // pio_sm_set_consecutive_pindirs(pio, sm, 17, 1, true);
    
    pio_set_irq0_source_enabled(pio, pis_interrupt0, true);

    irq_set_exclusive_handler(PIO1_IRQ_0, key_handler);
    irq_set_enabled(PIO1_IRQ_0, true);

    irq_set_pending(PIO1_IRQ_0);

    sm_config_set_clkdiv(&c, 80);

    pio_sm_init(pio, sm, offset, &c);
    pio_sm_set_enabled(pio, sm, true);

}

static void rgb_task()
{
    static uint32_t Start = 0;
    if (to_ms_since_boot(get_absolute_time()) - Start < 50)
    {
        return;
    }
    Start = to_ms_since_boot(get_absolute_time());


    rgb_led_put(rgb_led[8]);
    rgb_strip_put(rgb_led[0], rgb_led[1], rgb_led[2], rgb_led[3], rgb_led[4], rgb_led[5], rgb_led[6], rgb_led[7]);
}

enum {
    KEY_NONE = 0X00,
    KEY_F8,
    KEY_F7,
    KEY_9,
    KEY_O,
    KEY_L,
    KEY_DOT,
    
    KEY_ARROW_UP = 0X10,
    KEY_HOME,
    KEY_NUM_DOT,
    KEY_END,
    
    KEY_NUM_ENTER = 0X15,
    KEY_NUM_MINUS,
    KEY_ARROW_LEFT,
    KEY_NUM_0 = 0X20,
    KEY_DELETE,
    KEY_NUM_ADD,
    KEY_F11,
    KEY_NUM_3,
    KEY_NUM_9,
    KEY_NUM_6,
    KEY_ARROW_DOWN,
    KEY_NUM_1 = 0X30,
    KEY_INSERT,
    KEY_NUM_SLASH,
    KEY_F12,
    KEY_NUM_4,
    KEY_NUM_7,
    KEY_NUM_5,
    KEY_ARROW_RIGHT,
    KEY_F5 = 0X40,
    KEY_F9,
    KEY_BACKSPACE,
    KEY_F10,
    
    KEY_BACKSLASH = 0X45,
    KEY_ENTER,
    KEY_SPACE,
    KEY_H = 0X50,
    KEY_6,
    KEY_Y,
    KEY_7,
    KEY_U,
    KEY_J,
    KEY_M,
    KEY_N,
    KEY_F6 = 0X60,
    KEY_ADD,
    KEY_BRACKET_RIGHT,
    KEY_8,
    KEY_I,
    KEY_K,
    KEY_COMMA,
    
    KEY_APOSTROPHE = 0X70,
    KEY_MINUS,
    KEY_BRACKET_LEFT,
    KEY_0,
    KEY_P,
    KEY_SEMICOLON,
    
    KEY_SLASH = 0X77,
    KEY_ALT_LEFT = 0X80,

    KEY_PRINT_SCREEN = 0X83,
    KEY_NUM_LOCK,
    KEY_FN,
    
    KEY_ALT_RIGHT = 0x87,

    KEY_SHIFT_LEFT = 0X92,
    
    KEY_SHIFT_RIGHT = 0x96,
    
    KEY_CONTROL_LEFT = 0XA1,
    
    KEY_CONTROL_RIGHT = 0XA6,
    
    KEY_NUM_8 = 0XB1,

    KEY_GUI_LEFT = 0XB3,
    KEY_PAGE_UP,
    KEY_PAGE_DOWN,
    KEY_NUM_MULTIPLY,
    KEY_NUM_2,
    KEY_G = 0XC0,
    KEY_5,
    KEY_T,
    KEY_4,
    KEY_R,
    KEY_F,
    KEY_V,
    KEY_B,
    KEY_F4 = 0XD0,
    KEY_F2,
    KEY_F3,
    KEY_3,
    KEY_E,
    KEY_D,
    KEY_C,


    KEY_F1 = 0XE1,
    KEY_CAPS_LOCK,
    KEY_2,
    KEY_W,
    KEY_S,
    KEY_X,
    
    KEY_ESCAPE = 0XF0,
    KEY_GRAVE,
    KEY_TAB,
    KEY_1,
    KEY_Q,
    KEY_A,
    KEY_Z,
    
};

const uint8_t addr_2_keycode[256] = 
{
    HID_KEY_NONE,       HID_KEY_F8,             HID_KEY_F7,                 HID_KEY_9,              HID_KEY_O,                  HID_KEY_L,              HID_KEY_PERIOD,             HID_KEY_NONE,                HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_ARROW_UP,   HID_KEY_HOME,           HID_KEY_KEYPAD_DECIMAL,     HID_KEY_END,            HID_KEY_NONE,               HID_KEY_KEYPAD_ENTER,   HID_KEY_KEYPAD_SUBTRACT,    HID_KEY_ARROW_LEFT,          HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_KEYPAD_0,   HID_KEY_DELETE,         HID_KEY_KEYPAD_ADD,         HID_KEY_F11,            HID_KEY_KEYPAD_3,           HID_KEY_KEYPAD_9,       HID_KEY_KEYPAD_6,           HID_KEY_ARROW_DOWN,          HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_KEYPAD_1,   HID_KEY_INSERT,         HID_KEY_KEYPAD_DIVIDE,      HID_KEY_F12,            HID_KEY_KEYPAD_4,           HID_KEY_KEYPAD_7,       HID_KEY_KEYPAD_5,           HID_KEY_ARROW_RIGHT,         HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_F5,         HID_KEY_F9,             HID_KEY_BACKSPACE,          HID_KEY_F10,            HID_KEY_NONE,               HID_KEY_BACKSLASH,      HID_KEY_ENTER,              HID_KEY_SPACE,               HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_H,          HID_KEY_6,              HID_KEY_Y,                  HID_KEY_7,              HID_KEY_U,                  HID_KEY_J,              HID_KEY_M,                  HID_KEY_N,                   HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_F6,         HID_KEY_EQUAL,          HID_KEY_BRACKET_RIGHT,      HID_KEY_8,              HID_KEY_I,                  HID_KEY_K,              HID_KEY_COMMA,              HID_KEY_NONE,                HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_APOSTROPHE, HID_KEY_MINUS,          HID_KEY_BRACKET_LEFT,       HID_KEY_0,              HID_KEY_P,                  HID_KEY_SEMICOLON,      HID_KEY_NONE,               HID_KEY_SLASH,               HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_ALT_LEFT,   HID_KEY_NONE,           HID_KEY_NONE,               HID_KEY_PRINT_SCREEN,   HID_KEY_NUM_LOCK,           HID_KEY_NONE,           HID_KEY_NONE,               HID_KEY_ALT_RIGHT,           HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_NONE,       HID_KEY_NONE,           HID_KEY_SHIFT_LEFT,         HID_KEY_NONE,           HID_KEY_NONE,               HID_KEY_NONE,           HID_KEY_SHIFT_RIGHT,        HID_KEY_NONE,                HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_NONE,       HID_KEY_CONTROL_LEFT,   HID_KEY_NONE,               HID_KEY_NONE,           HID_KEY_NONE,               HID_KEY_NONE,           HID_KEY_CONTROL_RIGHT,      HID_KEY_NONE,                HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_NONE,       HID_KEY_KEYPAD_8,       HID_KEY_NONE,               HID_KEY_GUI_LEFT,       HID_KEY_PAGE_UP,            HID_KEY_PAGE_DOWN,      HID_KEY_KEYPAD_MULTIPLY,    HID_KEY_KEYPAD_2,            HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_G,          HID_KEY_5,              HID_KEY_T,                  HID_KEY_4,              HID_KEY_R,                  HID_KEY_F,              HID_KEY_V,                  HID_KEY_B,                   HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_F4,         HID_KEY_F2,             HID_KEY_F3,                 HID_KEY_3,              HID_KEY_E,                  HID_KEY_D,              HID_KEY_C,                  HID_KEY_NONE,                HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_NONE,       HID_KEY_F1,             HID_KEY_CAPS_LOCK,          HID_KEY_2,              HID_KEY_W,                  HID_KEY_S,              HID_KEY_X,                  HID_KEY_NONE,                HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
    HID_KEY_ESCAPE,     HID_KEY_GRAVE,          HID_KEY_TAB,                HID_KEY_1,              HID_KEY_Q,                  HID_KEY_A,              HID_KEY_Z,                  HID_KEY_NONE,                HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,HID_KEY_NONE,
};

static inline bool rising_edge_detect(uint8_t addr)
{
    return !prev_key_read(addr) && current_key_read(addr);
}


static inline bool falling_edge_detect(uint8_t addr)
{
    return prev_key_read(addr) && !current_key_read(addr);
}



#define USB_REPORT_ONCE(REPORT)\
{\
    static bool once = true;\
    if (rising_edge_detect(addr))\
    {\
        uint16_t consumer = REPORT;\
        tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &consumer, 2);\
        once = true;\
    }\
    else if (once)\
    {\
        uint16_t empty = 0;\
        tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &empty, 2);\
        once = false;\
    }\
    continue;\
    break;\
}

#define USB_REPORT_INTERVAL(REPORT, INTERVAL_MS)\
{\
    static bool once = true;\
    static uint32_t Start = 0;\
    if (current_key_read(addr))\
    {\
        if (to_ms_since_boot(get_absolute_time()) - Start < INTERVAL_MS)\
        {\
            continue;\
            break;\
        }\
        Start = to_ms_since_boot(get_absolute_time());\
        uint16_t consumer = REPORT;\
        tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &consumer, 2);\
        once = true;\
    }\
    else if (once)\
    {\
        uint16_t empty = 0;\
        tud_hid_report(REPORT_ID_CONSUMER_CONTROL, &empty, 2);\
        once = false;\
    }\
    continue;\
    break;\
}

int main() 
{
    // stdio_init_all();
    board_init();
    tud_init(BOARD_TUD_RHPORT);

    if (board_init_after_tusb) {
        board_init_after_tusb();
    }

    stdio_usb_init();


    offset_rgb = pio_add_program(pio_rgb, &rgb_program);
    pio_sm_claim(pio_rgb, sm_rgb_strip);
    pio_sm_claim(pio_rgb, sm_rgb_led);
    rgb_program_init(pio_rgb, sm_rgb_strip, offset_rgb, 2, 800000, false);
    rgb_program_init(pio_rgb, sm_rgb_led, offset_rgb, 16, 800000, false);

    rgb_strip_put(0, 0, 0, 0, 0, 0, 0, 0);
    rgb_led_put(0);

    offset_key = pio_add_program(pio_key, &key_program);
    pio_sm_claim(pio_key, sm_key);
    key_program_init(pio_key, sm_key, offset_key);


    gpio_init(caps_led_pin);
    gpio_set_dir(caps_led_pin, true);
    gpio_put(caps_led_pin, false);
    




    // PIO pio;
    // uint sm;
    // uint offset;

    // pio_claim_free_sm_and_add_program_for_gpio_range(&key_program, &pio, &sm, &offset, 0, 32, true);

    // key_program_init(pio, sm, offset);

    bool fn_lock_timer = false;

    while (1)
    {
        rgb_task();
        tud_task(); // tinyusb device task

        if ( tud_suspended() )
        {
            // Wake up host if we are in suspend mode
            // and REMOTE_WAKEUP feature is enabled by host
            tud_remote_wakeup();
        }
        if ( !tud_hid_ready() ) continue;
        // sleep_ms(50);
        for ( uint8_t i = 0; i < key_num; i++)
        {
            if (current_key_read(key_list[i]))
            {
                continue;
            }
            else
            {
                memmove(&key_list[i], &key_list[i+1], (key_num-1));
                key_list[--key_num] = 0;
            }
        }

        modifier = 0;

        if (current_key_read(KEY_FN) && current_key_read(KEY_ESCAPE) && !fn_lock_timer)
        {
            fn_lock_timer =true;
            fn_lock = !fn_lock;
        }
        else if (!(current_key_read(KEY_FN) && current_key_read(KEY_ESCAPE)))
        {
            fn_lock_timer = false;
        }

        fn_flag = fn_lock ^ current_key_read(KEY_FN);

        // printf("%d. %d, %d\n", fn_flag, fn_lock, current_key_read(KEY_FN));
// tud_hid_mouse_report(REPORT_ID_MOUSE, 0x00, delta, delta, 0, 0);

        for ( uint8_t i = 0; i <= 0xF0; i++)
        {
            for ( uint8_t j = 0; j <= 0x07; j++)
            {
                uint8_t addr = (i|j);
                if (fn_flag)
                {
                    switch (addr)
                    {
                    case KEY_F1:
                        USB_REPORT_ONCE(HID_USAGE_CONSUMER_MUTE)

                    case KEY_F2:
                        USB_REPORT_INTERVAL(HID_USAGE_CONSUMER_VOLUME_DECREMENT, 100)

                    case KEY_F3:
                        USB_REPORT_INTERVAL(HID_USAGE_CONSUMER_VOLUME_INCREMENT, 100)

                    case KEY_F5:
                        USB_REPORT_ONCE(HID_USAGE_CONSUMER_PLAY_PAUSE)

                    case KEY_F7:
                        USB_REPORT_INTERVAL(HID_USAGE_CONSUMER_BRIGHTNESS_DECREMENT, 300)

                    case KEY_F8:
                        USB_REPORT_INTERVAL(HID_USAGE_CONSUMER_BRIGHTNESS_INCREMENT, 300)

                    case KEY_F4:
                    {
                        static bool once = true;
                        static bool toggle = false;
                        static bool rise = true;
                        static uint32_t Start = 0;
                        if (rising_edge_detect(addr))
                        {
                            toggle = !toggle;
                            memset(rgb_led, 0xFF*toggle, sizeof(uint32_t)*9);
                        }
                        continue;
                        break;
                    }

                    case KEY_F6:
                    {
                        static bool once = true;
                        static bool toggle = false;
                        static bool rise = true;
                        static uint32_t Start = 0;
                        if (rising_edge_detect(addr))
                        {
                            toggle = !toggle;
                        }
                        if (!toggle && once)
                        {
                            memset(rgb_led, 0, sizeof(uint32_t)*9);
                            once = false;
                            rise = true;
                        }
                        if (toggle && rise)
                        {
                            if (to_ms_since_boot(get_absolute_time()) - Start < 50)
                            {
                                continue;
                                break;
                            }
                            Start = to_ms_since_boot(get_absolute_time());
                            tud_hid_mouse_report(REPORT_ID_MOUSE, MOUSE_BUTTON_LEFT, 0, 0, 0, 0);
                            once = true;
                            rise = false;
                        }
                        if (toggle && !rise)
                        {
                            if (to_ms_since_boot(get_absolute_time()) - Start < 10)
                            {
                                continue;
                                break;
                            }
                            Start = to_ms_since_boot(get_absolute_time());
                            tud_hid_mouse_report(REPORT_ID_MOUSE, 0, 0, 0, 0, 0);
                            once = true;
                            rise = true;
                        }
                        continue;
                        break;
                    }

                    default:
                        break;

                    }
                }

                if (current_key_read(addr))
                {
                    
                    if (addr == KEY_CONTROL_LEFT || addr == KEY_CONTROL_RIGHT || 
                        addr == KEY_SHIFT_LEFT   || addr == KEY_SHIFT_RIGHT ||
                        addr == KEY_ALT_LEFT     || addr == KEY_ALT_RIGHT || 
                        addr == KEY_GUI_LEFT)
                    {
                        modifier |= 0x01 << (0x0f & addr_2_keycode[addr]);
                    }
                    else
                    {
                        key_add(addr_2_keycode[addr]);
                    }
                }
            }
        }

        tud_hid_keyboard_report(REPORT_ID_KEYBOARD, modifier, key_list);
        prev_key = current_key;
    }

    pio_remove_program(pio_rgb, &rgb_program, offset_rgb);
    pio_sm_unclaim(pio_rgb, sm_rgb_strip);
    pio_sm_unclaim(pio_rgb, sm_rgb_led);
    pio_remove_program_and_unclaim_sm(&key_program, pio_key, sm_key, offset_key);
}

// Invoked when device is mounted
void tud_mount_cb(void)
{
}

// Invoked when device is unmounted
void tud_umount_cb(void)
{
}

// Invoked when usb bus is suspended
// remote_wakeup_en : if host allow us  to perform remote wakeup
// Within 7ms, device must draw an average of current less than 2.5 mA from bus
void tud_suspend_cb(bool remote_wakeup_en)
{
  (void)remote_wakeup_en;
}

// Invoked when usb bus is resumed
void tud_resume_cb(void)
{
}

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
  (void) itf;
  (void) rts;

  // TODO set some indicator
  if (dtr) {
    // Terminal connected
  } else {
    // Terminal disconnected
  }
}

void tud_cdc_line_coding_cb(__unused uint8_t itf, cdc_line_coding_t const* p_line_coding) {
    if (p_line_coding->bit_rate == PICO_STDIO_USB_RESET_MAGIC_BAUD_RATE) 
    {
        int gpio = -1;
        bool active_low = false;
        rom_reset_usb_boot_extra(gpio, PICO_STDIO_USB_RESET_BOOTSEL_INTERFACE_DISABLE_MASK, active_low);
    }
}

void tud_cdc_rx_cb(uint8_t itf) {
  (void) itf;
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t* buffer, uint16_t reqlen)
{
  // TODO not Implemented
  (void) instance;
  (void) report_id;
  (void) report_type;
  (void) buffer;
  (void) reqlen;

  return 0;
}

// Invoked when received SET_REPORT control request or
// received data on OUT endpoint ( Report ID = 0, Type = 0 )
void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t const* buffer, uint16_t bufsize)
{
    (void) instance;
    hid_keyboard_led_bm_t report;
    if (report_type == HID_REPORT_TYPE_OUTPUT && bufsize == 1)
    {
        report = *((hid_keyboard_led_bm_t*)buffer);
        gpio_put(caps_led_pin, (bool)(report & KEYBOARD_LED_CAPSLOCK));
    }
}

void tud_hid_report_complete_cb(uint8_t instance, uint8_t const* report, uint16_t len)
{
  (void) instance;
  (void) len;
}
