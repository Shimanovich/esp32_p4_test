/*
 * ILI9341 on JC-ESP32P4-M3-DEV, hardware SPI2.
 * LVGL 9 widget demo. The panel has no touch, so values move on a timer.
 *
 * JP1 (odd = outer row):
 *   SCK  GPIO20  pin 17
 *   MOSI GPIO32  pin 19
 *   CS   GPIO33  pin 21
 *   DC   GPIO1   pin 7
 *   RST  GPIO2   pin 9
 * GPIO45/46 do not toggle on this header. Do not drive JP1 pins 20, 22, 24, 26.
 */

#include <string.h>
#include <inttypes.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "lvgl.h"

#define TFT_W  240
#define TFT_H  320
#define TFT_SPI_HZ (20 * 1000 * 1000)

#define PIN_SCK   GPIO_NUM_20
#define PIN_MOSI  GPIO_NUM_32
#define PIN_CS    GPIO_NUM_33
#define PIN_DC    GPIO_NUM_1
#define PIN_RST   GPIO_NUM_2

/* GPSPI bit-length register is 18 bits: one transaction stays under 32 KiB. */
#define SPI_CHUNK   (64 * TFT_W * 2)
#define DRAW_LINES  40

static const char *TAG = "lcd_test";

static const uint8_t s_initcmd[] = {
    0xEF, 3, 0x03, 0x80, 0x02,
    0xCF, 3, 0x00, 0xC1, 0x30,
    0xED, 4, 0x64, 0x03, 0x12, 0x81,
    0xE8, 3, 0x85, 0x00, 0x78,
    0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02,
    0xF7, 1, 0x20,
    0xEA, 2, 0x00, 0x00,
    0xC0, 1, 0x23,
    0xC1, 1, 0x10,
    0xC5, 2, 0x3E, 0x28,
    0xC7, 1, 0x86,
    0x36, 1, 0x48,
    0x37, 1, 0x00,
    0x3A, 1, 0x55,
    0xB1, 2, 0x00, 0x18,
    0xB6, 3, 0x08, 0x82, 0x27,
    0xF2, 1, 0x00,
    0x26, 1, 0x01,
    0xE0, 15, 0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1,
              0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00,
    0xE1, 15, 0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1,
              0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F,
    0x11, 0x80,
    0x29, 0x80,
    0x00
};

static spi_device_handle_t s_spi;

static lv_obj_t *s_arc;
static lv_obj_t *s_arc_value;
static lv_obj_t *s_bar;
static lv_obj_t *s_slider;
static lv_obj_t *s_sw;
static lv_obj_t *s_cb;
static lv_obj_t *s_led;

static void spi_tx(const uint8_t *data, size_t len)
{
    while (len > 0) {
        spi_transaction_t t;
        memset(&t, 0, sizeof(t));
        size_t n = len;
        if (n <= 4) {
            t.flags = SPI_TRANS_USE_TXDATA;
            t.length = n * 8;
            memcpy(t.tx_data, data, n);
        } else {
            t.length = n * 8;
            t.tx_buffer = data;
        }
        ESP_ERROR_CHECK(spi_device_polling_transmit(s_spi, &t));
        data += n;
        len -= n;
    }
}

static void lcd_cmd(uint8_t cmd, const uint8_t *data, size_t len)
{
    uint8_t ram[20];
    if (len > sizeof(ram)) {
        len = sizeof(ram);
    }
    if (len > 0) {
        memcpy(ram, data, len);
    }

    gpio_set_level(PIN_CS, 0);
    gpio_set_level(PIN_DC, 0);
    spi_tx(&cmd, 1);
    if (len > 0) {
        gpio_set_level(PIN_DC, 1);
        spi_tx(ram, len);
    }
    gpio_set_level(PIN_CS, 1);
}

static void lcd_hw_reset(void)
{
    gpio_set_level(PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level(PIN_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level(PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(200));
}

static void lcd_begin(void)
{
    const uint8_t *p = s_initcmd;
    while (*p != 0) {
        uint8_t cmd = *p++;
        uint8_t packed = *p++;
        uint8_t n = packed & 0x7F;
        lcd_cmd(cmd, p, n);
        p += n;
        if (packed & 0x80) {
            vTaskDelay(pdMS_TO_TICKS(150));
        }
    }
}

static void lcd_window(int x, int y, int w, int h)
{
    uint8_t b[4];
    uint8_t cmd;
    int x2 = x + w - 1;
    int y2 = y + h - 1;

    cmd = 0x2A;
    gpio_set_level(PIN_DC, 0);
    spi_tx(&cmd, 1);
    gpio_set_level(PIN_DC, 1);
    b[0] = (uint8_t)(x >> 8);
    b[1] = (uint8_t)x;
    b[2] = (uint8_t)(x2 >> 8);
    b[3] = (uint8_t)x2;
    spi_tx(b, 4);

    cmd = 0x2B;
    gpio_set_level(PIN_DC, 0);
    spi_tx(&cmd, 1);
    gpio_set_level(PIN_DC, 1);
    b[0] = (uint8_t)(y >> 8);
    b[1] = (uint8_t)y;
    b[2] = (uint8_t)(y2 >> 8);
    b[3] = (uint8_t)y2;
    spi_tx(b, 4);

    cmd = 0x2C;
    gpio_set_level(PIN_DC, 0);
    spi_tx(&cmd, 1);
    gpio_set_level(PIN_DC, 1);
}

static void lcd_bus_init(void)
{
    gpio_config_t out = {
        .pin_bit_mask = (1ULL << PIN_CS) | (1ULL << PIN_DC) | (1ULL << PIN_RST),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&out));
    gpio_set_level(PIN_CS, 1);
    gpio_set_level(PIN_DC, 1);
    gpio_set_level(PIN_RST, 1);

    spi_bus_config_t bus = {
        .mosi_io_num = PIN_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = SPI_CHUNK,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev = {
        .clock_speed_hz = TFT_SPI_HZ,
        .mode = 0,
        .spics_io_num = -1,
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev, &s_spi));
    gpio_set_drive_capability(PIN_SCK, GPIO_DRIVE_CAP_3);
    gpio_set_drive_capability(PIN_MOSI, GPIO_DRIVE_CAP_3);
    gpio_set_drive_capability(PIN_CS, GPIO_DRIVE_CAP_3);
    gpio_set_drive_capability(PIN_DC, GPIO_DRIVE_CAP_3);
    gpio_set_drive_capability(PIN_RST, GPIO_DRIVE_CAP_3);
}

static void lvgl_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    int w = area->x2 - area->x1 + 1;
    int h = area->y2 - area->y1 + 1;
    size_t pixels = (size_t)w * (size_t)h;
    size_t left = pixels * 2;
    const uint8_t *p = px_map;

    lv_draw_sw_rgb565_swap(px_map, pixels);

    gpio_set_level(PIN_CS, 0);
    lcd_window(area->x1, area->y1, w, h);
    while (left > 0) {
        size_t n = (left > SPI_CHUNK) ? SPI_CHUNK : left;
        spi_tx(p, n);
        p += n;
        left -= n;
    }
    gpio_set_level(PIN_CS, 1);
    lv_display_flush_ready(disp);
}

static uint32_t lvgl_tick_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void demo_timer(lv_timer_t *timer)
{
    static int value;
    static int step = 2;
    LV_UNUSED(timer);

    value += step;
    if (value >= 100) {
        value = 100;
        step = -2;
    } else if (value <= 0) {
        value = 0;
        step = 2;
    }

    lv_arc_set_value(s_arc, value);
    lv_label_set_text_fmt(s_arc_value, "%d", value);
    lv_bar_set_value(s_bar, value, LV_ANIM_OFF);
    lv_slider_set_value(s_slider, value, LV_ANIM_OFF);
    lv_led_set_brightness(s_led, (value * 255) / 100);

    if (value == 0 || value == 100) {
        if (lv_obj_has_state(s_sw, LV_STATE_CHECKED)) {
            lv_obj_remove_state(s_sw, LV_STATE_CHECKED);
            lv_obj_remove_state(s_cb, LV_STATE_CHECKED);
        } else {
            lv_obj_add_state(s_sw, LV_STATE_CHECKED);
            lv_obj_add_state(s_cb, LV_STATE_CHECKED);
        }
    }
}

static lv_obj_t *bare_row(lv_obj_t *parent)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(row, false);
    return row;
}

static void ui_create(lv_display_t *disp)
{
    lv_theme_t *theme = lv_theme_default_init(disp,
                                               lv_palette_main(LV_PALETTE_BLUE),
                                               lv_palette_main(LV_PALETTE_AMBER),
                                               true,
                                               LV_FONT_DEFAULT);
    lv_display_set_theme(disp, theme);

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(scr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(scr, 10, 0);
    lv_obj_set_style_pad_row(scr, 8, 0);
    lv_obj_set_scrollable(scr, false);

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "LVGL");

    lv_obj_t *top = bare_row(scr);

    s_arc = lv_arc_create(top);
    lv_obj_set_size(s_arc, 88, 88);
    lv_arc_set_range(s_arc, 0, 100);
    lv_arc_set_value(s_arc, 0);
    lv_arc_set_rotation(s_arc, 135);
    lv_arc_set_bg_angles(s_arc, 0, 270);
    lv_obj_remove_style(s_arc, NULL, LV_PART_KNOB);
    lv_obj_set_clickable(s_arc, false);
    s_arc_value = lv_label_create(s_arc);
    lv_label_set_text(s_arc_value, "0");
    lv_obj_center(s_arc_value);

    lv_obj_t *spin = lv_spinner_create(top);
    lv_obj_set_size(spin, 56, 56);
    lv_spinner_set_anim_params(spin, 1000, 200);

    s_led = lv_led_create(top);
    lv_obj_set_size(s_led, 24, 24);
    lv_led_set_color(s_led, lv_palette_main(LV_PALETTE_GREEN));
    lv_led_off(s_led);

    s_bar = lv_bar_create(scr);
    lv_obj_set_width(s_bar, lv_pct(100));
    lv_obj_set_height(s_bar, 12);
    lv_bar_set_range(s_bar, 0, 100);
    lv_bar_set_value(s_bar, 0, LV_ANIM_OFF);

    s_slider = lv_slider_create(scr);
    lv_obj_set_width(s_slider, lv_pct(100));
    lv_slider_set_range(s_slider, 0, 100);
    lv_slider_set_value(s_slider, 0, LV_ANIM_OFF);
    lv_obj_set_clickable(s_slider, false);

    lv_obj_t *row = bare_row(scr);
    s_sw = lv_switch_create(row);
    s_cb = lv_checkbox_create(row);
    lv_checkbox_set_text(s_cb, "Ready");

    lv_obj_t *btn = lv_button_create(scr);
    lv_obj_set_width(btn, lv_pct(100));
    lv_obj_set_height(btn, 40);
    lv_obj_t *btn_lbl = lv_label_create(btn);
    lv_label_set_text(btn_lbl, LV_SYMBOL_OK " OK");
    lv_obj_center(btn_lbl);

    lv_timer_create(demo_timer, 40, NULL);
}

static void lvgl_task(void *arg)
{
    const size_t draw_bytes = TFT_W * DRAW_LINES * sizeof(uint16_t);
    void *buf1 = spi_bus_dma_memory_alloc(SPI2_HOST, draw_bytes, 0);
    void *buf2 = spi_bus_dma_memory_alloc(SPI2_HOST, draw_bytes, 0);
    ESP_ERROR_CHECK(buf1 && buf2 ? ESP_OK : ESP_ERR_NO_MEM);

    lv_init();
    lv_tick_set_cb(lvgl_tick_ms);

    lv_display_t *disp = lv_display_create(TFT_W, TFT_H);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(disp, buf1, buf2, draw_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, lvgl_flush);

    ui_create(disp);
    ESP_LOGI(TAG, "LVGL widgets ready");

    while (true) {
        uint32_t wait_ms = lv_timer_handler();
        if (wait_ms < 5) {
            wait_ms = 5;
        } else if (wait_ms > 30) {
            wait_ms = 30;
        }
        vTaskDelay(pdMS_TO_TICKS(wait_ms));
    }
}

#if 0
/* Logic-analyzer probe: 100 Hz, 2 s on each display pin. */
static void gpio_pin_probe(void)
{
    static const struct {
        gpio_num_t gpio;
        int jp1;
        const char *name;
    } pins[] = {
        {PIN_SCK, 17, "SCK"},
        {PIN_MOSI, 19, "MOSI"},
        {PIN_CS, 21, "CS"},
        {PIN_DC, 7, "DC"},
        {PIN_RST, 9, "RST"},
    };

    uint64_t mask = 0;
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); i++) {
        mask |= 1ULL << pins[i].gpio;
    }
    gpio_config_t cfg = {
        .pin_bit_mask = mask,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); i++) {
        gpio_set_level(pins[i].gpio, 0);
    }

    ESP_LOGI(TAG, "GPIO probe: 100 Hz, 2 s each, display pins only");
    while (true) {
        for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); i++) {
            ESP_LOGI(TAG, "wiggle GPIO%d  JP1 pin %d  %s",
                     pins[i].gpio, pins[i].jp1, pins[i].name);
            int64_t start = esp_timer_get_time();
            while ((esp_timer_get_time() - start) < 2000000) {
                gpio_set_level(pins[i].gpio, 1);
                esp_rom_delay_us(5000);
                gpio_set_level(pins[i].gpio, 0);
                esp_rom_delay_us(5000);
            }
            gpio_set_level(pins[i].gpio, 0);
            vTaskDelay(1);
        }
    }
}
#endif

void app_main(void)
{
    ESP_LOGI(TAG, "LCD graphics test");
    ESP_LOGI(TAG, "LVGL demo  %dx%d  SPI %d Hz", TFT_W, TFT_H, TFT_SPI_HZ);
    /* gpio_pin_probe(); */

    lcd_bus_init();
    lcd_hw_reset();
    lcd_begin();

    ESP_ERROR_CHECK(xTaskCreate(lvgl_task, "lvgl", 16384, NULL, 5, NULL) == pdPASS
                        ? ESP_OK
                        : ESP_ERR_NO_MEM);
}
