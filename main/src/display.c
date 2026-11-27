/** @file display.c
 *  @brief Shows the road and crosswalk state on the SSD1306 OLED.
 */

/****************************************************************************

The display task waits for road and crosswalk events from the controller
and redraws the OLED only when something changed. The frame buffer is kept
in the panel's native page format (one byte per 8 vertical pixels, bit
y = pixel row y), so a flush is a direct draw_bitmap of the whole 128x64
frame.

Board: LILYGO T3 LoRa32 V1.6.1, on-board 0.96" SSD1306 OLED (128x64) on
I2C bus 0 (SDA 21 / SCL 22), address 0x3C. The MCP23017 lives on the same
bus; the i2c_master driver serialises the transactions.

 ****************************************************************************/
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_ssd1306.h"
#include "driver/i2c_master.h"
#include "types.h"
#include "events.h"
#include "externals.h"
#include "display.h"

static const char *TAG = "display";

TaskHandle_t xHandleDisplay = NULL;

#define DISPLAY_I2C_PORT         0
#define DISPLAY_I2C_ADDRESS      0x3C
#define DISPLAY_SCL_SPEED_HZ     (400 * 1000)
#define DISPLAY_H_RES            128
#define DISPLAY_V_RES            64
#define DISPLAY_PAGES            (DISPLAY_V_RES / 8)

#define FONT_WIDTH               6  /* 5 pixel glyph + 1 pixel spacing */
#define FONT_HEIGHT              8  /* one page */
#define DISPLAY_TEXT_COLUMNS     (DISPLAY_H_RES / FONT_WIDTH)
#define DISPLAY_TASK_STACK_SIZE  4096
#define DISPLAY_POLL_PERIOD_MS   100

static esp_lcd_panel_io_handle_t panel_io_handle;
static esp_lcd_panel_handle_t panel_handle;

/* Frame buffer in panel page format: [page][column]. */
static uint8_t frame_buffer[DISPLAY_PAGES][DISPLAY_H_RES];

static const char *state_a_string[] = { "STOP", "PREPARE", "GO", "SLOW" };
static const char *state_b_string[] = { "HALT", "WALK", "HURRY" };

/****************************************************************************
 * Typedefs : font
 *
 * 5x7 glyphs, column-wise, bit y = pixel row y. Only the characters used
 * by the UI are defined; unknown characters render as space.
 ****************************************************************************/
typedef struct
{
    char c;
    uint8_t glyph[5];
} font_entry_t;

static const font_entry_t font[] =
{
    { ' ', { 0x00, 0x00, 0x00, 0x00, 0x00 } },
    { ':', { 0x00, 0x00, 0x36, 0x00, 0x00 } },
    { 'A', { 0x7E, 0x49, 0x49, 0x49, 0x7E } },
    { 'C', { 0x3E, 0x41, 0x41, 0x41, 0x41 } },
    { 'D', { 0x7F, 0x41, 0x41, 0x41, 0x3E } },
    { 'E', { 0x7F, 0x49, 0x49, 0x49, 0x49 } },
    { 'G', { 0x3E, 0x41, 0x41, 0x49, 0x3A } },
    { 'H', { 0x7F, 0x08, 0x08, 0x08, 0x7F } },
    { 'K', { 0x7F, 0x08, 0x14, 0x22, 0x41 } },
    { 'L', { 0x7F, 0x40, 0x40, 0x40, 0x40 } },
    { 'O', { 0x3E, 0x41, 0x41, 0x41, 0x3E } },
    { 'P', { 0x7F, 0x09, 0x09, 0x09, 0x06 } },
    { 'R', { 0x7F, 0x09, 0x19, 0x29, 0x46 } },
    { 'S', { 0x46, 0x49, 0x49, 0x49, 0x31 } },
    { 'T', { 0x01, 0x01, 0x7F, 0x01, 0x01 } },
    { 'U', { 0x3F, 0x40, 0x40, 0x40, 0x3F } },
    { 'W', { 0x7F, 0x60, 0x60, 0x60, 0x7F } },
    { 'Y', { 0x03, 0x04, 0x7F, 0x04, 0x03 } },
};

/****************************************************************************
 * Function : font_lookup()
 *
 * Returns the glyph of a character, space for unknown characters.
 ****************************************************************************/
static const uint8_t *font_lookup(char c)
{
    for (size_t i = 0; i < sizeof(font) / sizeof(font[0]); i++)
    {
        if (font[i].c == c)
        {
            return font[i].glyph;
        }
    }
    return font[0].glyph;
}

/****************************************************************************
 * Function : display_clear_row()
 *
 * Clears one text row (one page) in the frame buffer.
 ****************************************************************************/
static void display_clear_row(uint8_t row)
{
    memset(frame_buffer[row], 0, DISPLAY_H_RES);
}

/****************************************************************************
 * Function : display_draw_string()
 *
 * Draws a string into the frame buffer; caller guarantees it fits within
 * DISPLAY_TEXT_COLUMNS starting at column.
 ****************************************************************************/
static void display_draw_string(uint8_t row, uint8_t column, const char *text)
{
    uint8_t x = column * FONT_WIDTH;

    for (; *text != '\0'; text++)
    {
        const uint8_t *glyph = font_lookup(*text);
        for (uint8_t i = 0; i < 5; i++)
        {
            frame_buffer[row][x + i] = glyph[i];
        }
        frame_buffer[row][x + 5] = 0x00; /* letter spacing */
        x += FONT_WIDTH;
    }
}

/****************************************************************************
 * Function : display_flush()
 *
 * Pushes the frame buffer to the panel.
 ****************************************************************************/
static void display_flush(void)
{
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel_handle, 0, 0, DISPLAY_H_RES, DISPLAY_V_RES, frame_buffer));
}

/****************************************************************************
 * Function : display_render()
 *
 * Renders both state lines into the frame buffer and flushes.
 ****************************************************************************/
static void display_render(t_state_machine_A road_state, t_state_machine_B crosswalk_state, bool call)
{
    display_clear_row(1);
    display_draw_string(1, 0, "ROAD:");
    display_draw_string(1, 11, state_a_string[road_state]);

    display_clear_row(2);
    if (call)
    {
        display_draw_string(2, 0, "CALL");
    }

    display_clear_row(4);
    display_draw_string(4, 0, "CROSSWALK:");
    display_draw_string(4, 11, state_b_string[crosswalk_state]);

    display_flush();
}

/****************************************************************************
 * Function : display_task()
 *
 * Renders on events from the controller. The notification timeout keeps
 * the CALL indicator live: a button press during the road GO phase
 * generates no controller event, only the shared flag.
 ****************************************************************************/
void display_task(void *arg)
{
    t_state_machine_A road_state = STOP;
    t_state_machine_B crosswalk_state = HALT;
    bool call_shown = false;

    while (true)
    {
        uint32_t events = ulTaskNotifyTake( pdTRUE, pdMS_TO_TICKS(DISPLAY_POLL_PERIOD_MS));
        bool redraw = false;

        if (events & EVENT_ROAD_MASK)
        {
            road_state = (t_state_machine_A)__builtin_ctz(events & EVENT_ROAD_MASK);
            redraw = true;
        }
        if (events & EVENT_CROSSWALK_MASK)
        {
            crosswalk_state = (t_state_machine_B)__builtin_ctz((events & EVENT_CROSSWALK_MASK) >> 8);
            redraw = true;
        }
        if (button_pressed != call_shown)
        {
            call_shown = button_pressed;
            redraw = true;
        }

        if (redraw)
        {
            ESP_LOGI(TAG, "redraw: road=%d crosswalk=%d call=%d", road_state, crosswalk_state, call_shown);
            display_render(road_state, crosswalk_state, call_shown);
        }
    }
}

/****************************************************************************
 * Function : display_init()
 *
 * Adds the SSD1306 to I2C bus 0 and brings the panel up.
 ****************************************************************************/
int display_init()
{
    i2c_master_bus_handle_t bus_handle;

    ESP_ERROR_CHECK(i2c_master_get_bus_handle(DISPLAY_I2C_PORT, &bus_handle));

    esp_lcd_panel_io_i2c_config_t io_config = {
        .scl_speed_hz = DISPLAY_SCL_SPEED_HZ,
        .dev_addr = DISPLAY_I2C_ADDRESS,
        .control_phase_bytes = 1,
        .dc_bit_offset = 6, /* data control byte 0x40, command 0x00 */
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(bus_handle, &io_config, &panel_io_handle));

    esp_lcd_panel_dev_config_t panel_config = {
        .bits_per_pixel = 1,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_ssd1306(panel_io_handle, &panel_config, &panel_handle));

    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_handle, true));

    memset(frame_buffer, 0, sizeof(frame_buffer));
    display_flush();

    ESP_LOGI(TAG, "display initialized");
    return 0;
}

/****************************************************************************
 * Function : launch_display()
 ****************************************************************************/
int launch_display()
{
    display_init();

    esp_err_t ret = xTaskCreate( display_task, "Display", DISPLAY_TASK_STACK_SIZE, NULL, 1, &xHandleDisplay );
    configASSERT( xHandleDisplay );

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Task creation failed: %s", esp_err_to_name(ret));
    }

    return 0;
}
