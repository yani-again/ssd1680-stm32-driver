#ifndef SSD1680_H
#define SSD1680_H


#include <stdint.h>
#include <stdbool.h>


// user definitions
// change these!
#define SSD1680_SCREEN_W_Def    122U        // Screen width in pixels
#define SSD1680_SCREEN_H_Def    250U        // Screen height in pixels
#define SSD1680_BUFFER_H_Def    8U          // Buffer height in bits

// metadata
// ----------------------------
// DO NOT CHANGE! -------------
// ----------------------------
#define SSD1680_SCREEN_W        SSD1680_SCREEN_W_Def
#define SSD1680_SCREEN_H        SSD1680_SCREEN_H_Def
#define SSD1680_RAM_X_MAX       (SSD1680_SCREEN_W >> 3U)
#define SSD1680_RAM_Y_MAX       (SSD1680_SCREEN_H - 1U)
#define SSD1680_BUFFER_W        SSD1680_SCREEN_W
#define SSD1680_BUFFER_H        SSD1680_BUFFER_H_Def
// ----------------------------


// generic structs
typedef struct
{
    // bus functions
    void (*spi_write)(const uint8_t *data, uint16_t len);
    uint8_t (*spi_read)(void);
    void (*set_ena)(bool level);
    void (*set_rst)(bool level);
    void (*set_dc)(bool level);
    void (*set_cs)(bool level);
    bool (*get_bsy)(void);
    void (*wait_ms)(uint32_t ms);
    void (*disconnect_display)(void);
} ssd1680_io_t;

typedef struct
{
    uint8_t start_y; // NOTE - start_y is a BIT offset
    uint8_t buffer[SSD1680_BUFFER_H][SSD1680_BUFFER_W];
}
ssd1680_frame_buffer_t;

typedef struct
{
    ssd1680_io_t *io;
} ssd1680_t;


// ui datatypes
typedef struct
{
    uint16_t x, y, width, height;
} ssd1680_rect_t;


// setup functions
void ssd1680_init(ssd1680_t *display);
void ssd1680_sleep(ssd1680_t *display);
void ssd1680_power_off(ssd1680_t *display);

// update functions
__attribute__((always_inline)) inline void ssd1680_update_full(ssd1680_t *display);
__attribute__((always_inline)) inline void ssd1680_update_partial(ssd1680_t *display);

// ui functions
void ssd1680_fill_ram(ssd1680_t *display, uint8_t ram_option, bool black);

// shape functions
__attribute__((always_inline)) inline void ssd1680_draw_pixel(ssd1680_frame_buffer_t *buffer,
        uint16_t x, uint16_t y, bool black);
__attribute__((always_inline)) inline void ssd1680_draw_byte(ssd1680_frame_buffer_t *buffer,
        uint16_t x, uint16_t y, bool black);
void ssd1680_fill_rect(ssd1680_frame_buffer_t *buffer, ssd1680_rect_t rect, bool black);
void ssd1680_draw_line(ssd1680_frame_buffer_t *buffer, uint16_t x, uint16_t y, uint16_t len,
        bool horizontal, bool black);
void ssd1680_draw_rect(ssd1680_frame_buffer_t *buffer, ssd1680_rect_t rect, bool black);

// text functions
void ssd1680_draw_string(ssd1680_frame_buffer_t *buffer, char *string, uint8_t scale, bool black);


#endif // SSD1680_H
