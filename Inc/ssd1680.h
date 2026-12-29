#ifndef SSD1680
#define SSD1680


#include <stdint.h>
#include <stdbool.h>


// metadata
#define SSD1680_SCREEN_W        122U    // note to self: this is the X direction
#define SSD1680_SCREEN_H        250U
#define SSD1680_STRING_LEN      30U

#define SSD1680_BUFFER_W        4U  // NOTE! screen width is controlled in byte chunks

// ------------------------------------
// DANGER ZONE - DO NOT CHANGE THIS!!!
#define SSD1680_BUFFER_H        SSD1680_SCREEN_H
// ------------------------------------


// generic structs
typedef struct
{
    void (*spi_write)(const uint8_t *data, uint16_t len);
    uint8_t (*spi_read)(void);
    void (*set_ena)(bool level);
    void (*set_rst)(bool level);
    void (*set_dc)(bool level);
    void (*set_cs)(bool level);
    bool (*get_bsy)(void);
    uint32_t (*get_cpu_clock_hz)(void);
    void (*disconnect_display)(void);
} ssd1680_io_t;

typedef struct
{
    uint32_t cpu_clock_period_ns;
    uint8_t ram_option;
    uint8_t update_sequence;
} ssd1680_config_t;

typedef struct
{
    uint8_t start_x;
    uint8_t buffer[SSD1680_BUFFER_H][SSD1680_BUFFER_W];
}
ssd1680_frame_buffer_t;

typedef struct
{
    ssd1680_config_t *config;
    ssd1680_io_t *io;
} ssd1680_t;


// ui datatypes
typedef enum
{
    SSD1680_COLOR_WHITE = 0,
    SSD1680_COLOR_BLACK = 1,
    SSD1680_COLOR_RED = 2
} ssd1680_color;

typedef struct
{
    uint8_t x, width, height;
    uint16_t y;
} ssd1680_rect_t;

typedef struct
{
    uint8_t x, width;
    uint16_t y;
} ssd1680_hline_t;

typedef struct
{
    uint8_t x, height;
    uint16_t y;
} ssd1680_vline_t;

typedef struct
{
    char string[SSD1680_STRING_LEN];
    uint8_t len;
    uint8_t x_byte; // NOTE: x is the byte the string starts on, not the individual x coordinate
    uint16_t y;
} ssd1680_string_t;


// setup functions
void ssd1680_init(ssd1680_t *display);
void ssd1680_sleep(ssd1680_t *display);
__attribute__((always_inline)) void ssd1680_wake(ssd1680_t *display);
void ssd1680_power_off(ssd1680_t *display);
void ssd1680_set_cpu_clock_period(ssd1680_t *display);

// update functions
void ssd1680_update_full(ssd1680_t *display);
void ssd1680_update_partial(ssd1680_t *display);

// shape functions
void ssd1680_draw_rect(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, ssd1680_rect_t rect, ssd1680_color color);
void ssd1680_fill_rect(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, ssd1680_rect_t rect, ssd1680_color color);
void ssd1680_draw_hline(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, ssd1680_hline_t hline, ssd1680_color color);
void ssd1680_draw_vline(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, ssd1680_vline_t vline, ssd1680_color color);
void ssd1680_draw_pixel(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, uint8_t x, uint16_t y, ssd1680_color color);

// text functions
void ssd1680_draw_string(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, ssd1680_string_t string, uint8_t scale, ssd1680_color color);


#endif
