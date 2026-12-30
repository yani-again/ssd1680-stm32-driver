#include <assert.h>
#include "ssd1680.h"
//#include "ssd1680_fonts.h"


static void send_data(ssd1680_t *display, uint8_t *data, uint16_t len);
static void send_command(ssd1680_t *display, uint8_t cmd);
static void transfer(ssd1680_t *display, uint8_t cmd, uint8_t data[], uint16_t data_len);
static uint32_t scale_bits(uint8_t byte, uint8_t scale);
static void set_xy_address_bounds(ssd1680_t *display, uint8_t x_start, uint8_t x_end,
        uint16_t y_start, uint16_t y_end);
static void set_xy_address_counter(ssd1680_t *display, uint8_t x, uint16_t y);


/*
 * SSD1680 e-Ink display init
 *
 * @brief Blocking init function to put the screen in a predictable state
 *
 * @param display: pointer to `ssd1680_t` display struct for display control
 *
 * @note Sets the following:
 *       - border waveform control to <TODO>
 *
 * @warn The function is blocking, so it'll wait for the BUSY pin in a `while` loop
 */
void ssd1680_init(ssd1680_t *display)
{
    // wait 10ms
    display->io->set_ena(true);
    display->io->set_cs(true);
    display->io->set_rst(true);
    display->io->wait_ms(10);

    // HW reset
    display->io->set_rst(true);
    display->io->wait_ms(10);
    display->io->set_rst(false);    // RST is active low
    display->io->wait_ms(10);
    display->io->set_rst(true);
    display->io->wait_ms(10);

    send_command(display, 0x12);
    display->io->wait_ms(10);
    // datasheet says BUSY pin will go high during op, so wait for it
    while (display->io->get_bsy() == true)
        ;

    // actual config part
    transfer(display, 0x01, (uint8_t[]){0xF9, 0x00, 0x00}, 3);          // set gate lines
    transfer(display, 0x11, (uint8_t[]){0x03}, 1);                      // counter X & Y increment
    transfer(display, 0x44, (uint8_t[]){0x00, 0x0F}, 2);                // X window address range
    transfer(display, 0x45, (uint8_t[]){0x00, 0x00, 0xF9, 0x00}, 4);    // Y window address range
    transfer(display, 0x4E, (uint8_t[]){0x00}, 1);                      // X addr counter
    transfer(display, 0x4F, (uint8_t[]){0x00, 0x00}, 2);                // Y addr counter
    transfer(display, 0x3C, (uint8_t[]){0x04}, 1);                      // border waveform
    transfer(display, 0x03, (uint8_t[]){0x17}, 1);                      // gate voltage
    transfer(display, 0x18, (uint8_t[]){0x80}, 1);                      // internal temp sensor

    return;
}

/*
 * SSD1680 e-Ink display enter deep sleep mode
 *
 * @brief Blocking deep sleep function
 *
 * @param display: pointer to `ssd1680_t` display struct for display control
 *
 * @warn The screen goes in deep sleep mode 1 - this retains RAM, unlike mode 2, at the
 *       cost of using up 1uA instead of 0.7uA
 */
void ssd1680_sleep(ssd1680_t *display)
{
    // ensure display isn't busy
    while (display->io->get_bsy() == true)
        ;

    // deep sleep mode 1
    transfer(display, 0x10, (uint8_t[]){0x01}, 1);

    // wait for BUSY == high, aka screen has entered deep sleep
    while (display->io->get_bsy() == false)
        ;
}

/*
 * SSD1680 e-Ink display power-off
 *
 * @brief Blocking power-off function
 *
 * @param display: pointer to `ssd1680_t` display struct for display control
 *
 * @warn The screen isn't fully powered off, it just goes in deep sleep mode 1 - once the
 *       function returns, it's safe to power it off via means such as a MOSFET
 */
void ssd1680_power_off(ssd1680_t *display)
{
    ssd1680_sleep(display);

    display->io->disconnect_display();
}

__attribute__((always_inline))
inline void ssd1680_update_full(ssd1680_t *display)
{
    // set display to update in mode 1
    transfer(display, 0x22, (uint8_t[]){0xF7}, 1);
    // update
    send_command(display, 0x20);
}

__attribute__((always_inline))
inline void ssd1680_update_partial(ssd1680_t *display)
{
    // set display to update in mode 2
    transfer(display, 0x22, (uint8_t[]){0xFF}, 1);
    // update
    send_command(display, 0x20);
}


// ui functions

/*
 * SSD1680 e-Ink display fill buffer
 *
 * @brief Fills the passed frame buffer with a solid color
 */
void ssd1680_fill_buffer(ssd1680_frame_buffer_t *buffer, bool black)
{
    uint8_t fill_val = (black == true) ? 0x00 : 0xFF;
    for (uint16_t i = 0; i < SSD1680_BUFFER_W; ++i)
        for (uint16_t j = 0; j < SSD1680_BUFFER_H; ++j)
            ssd1680_draw_byte(buffer, i, j, black);
}


// shape functions

/*
 * SSD1680 e-Ink display draw pixel
 *
 * @brief Draws a single pixel in the frame buffer
 *
 * @warn Assumes the pixel is in bounds of the frame buffer to avoid branching
 */
__attribute__((always_inline))
inline void ssd1680_draw_pixel(ssd1680_frame_buffer_t *buffer, uint16_t x, uint16_t y, bool black)
{
    if (black == true)
        buffer->buffer[y][x >> 3] &= ~(1U >> (x & 7U));
    else
        buffer->buffer[y][x >> 3] |= 1U >> (x & 7U);
}

/*
 * SSD1680 e-Ink display draw byte (8 pixels)
 *
 * @brief Draws a single pixel in the frame buffer
 *
 * @warn Assumes the byte is in bounds of the frame buffer to avoid branching
 */
__attribute__((always_inline))
inline void ssd1680_draw_byte(ssd1680_frame_buffer_t *buffer, uint16_t x, uint16_t y, bool black)
{
    if (black == true)
        buffer->buffer[y][x >> 3] = 0x00;
    else
        buffer->buffer[y][x >> 3] = 0xFF;
}

/*
 * SSD1680 e-Ink display fill rectangle
 *
 * @brief Draws and fills in a rectangle within the partial frame buffer, is destructive to elements
 *        within the rectangle's walls
 */
void ssd1680_fill_rect(ssd1680_frame_buffer_t *buffer, ssd1680_rect_t rect, bool black)
{
    uint16_t start_y, end_y;

    if (rect.y >= (buffer->start_y + SSD1680_BUFFER_H))
        return; // rect out of bounds (down)
    if ((rect.y + rect.height) <= buffer->start_y)
        return; // rect out of bounds (up)

    start_y = (rect.y <= buffer->start_y) ? 0 : rect.y - buffer->start_y;
    end_y = ((rect.y + rect.height) >= (buffer->start_y + SSD1680_BUFFER_H))
                ?  0 : rect.y + rect.height - buffer->start_y;

    for ( ; start_y < end_y; ++start_y)
        for ( ; rect.x < rect.x + rect.width; ++rect.x)
            ssd1680_draw_pixel(buffer, rect.x, start_y, black);
}

/*
 * SSD1680 e-Ink display draw line
 *
 * @brief Draws a line onto a passed partial frame buffer, if the line is inside the
 *        bounds of the frame buffer
 */
void ssd1680_draw_line(ssd1680_frame_buffer_t *buffer, uint16_t x, uint16_t y, uint16_t len,
        bool horizontal, bool black);

/*
 * SSD1680 e-Ink display draw rectangle
 *
 * @brief Draws hollow rectangle in the partial frame buffer, and is non-destructive to elements
 *        which do not touch the rectangle's walls
 */
void ssd1680_draw_rect(ssd1680_frame_buffer_t *buffer, ssd1680_rect_t rect, bool black);


// text functions

/*
 * SSD1680 e-Ink display draw string
 *
 * @brief Draws a string to the frame buffer using the 8*8 font
 *
 * @warn The x coordinate of the string has to be a multiple of 8, as all characters are drawn to start on
 *       a whole byte for flash efficiency
 *
 * @warn The passed value for scale has to be either 1, 2, 3, or 4
 */
void ssd1680_draw_string(ssd1680_frame_buffer_t *buffer, char *string, uint8_t scale, bool black);


// static helpers

/*
 * SSD1680 e-Ink display helper function to send data
 *
 * @note The 60ns-100ns delays are implemented assuming the fastest possible SYSCLK speed
 *       on the STM32G031K8 (64MHz when using the PLL) - anything slower will work just as
 *       well and be unlikely to cause a noticeable time delay
 */
static void send_data(ssd1680_t *display, uint8_t *data, uint16_t len)
{
    display->io->set_dc(true);
    display->io->set_cs(false);
    for (uint8_t i = 0; i < 4; ++i)
        __asm__ volatile ("nop"); // 60ns delay

    display->io->spi_write(data, len);

    for (uint8_t i = 0; i < 5; ++i)
        __asm__ volatile ("nop"); // 65ns delay
    display->io->set_cs(true);
    for (uint8_t i = 0; i < 7; ++i)
        __asm__ volatile ("nop"); // 100ns delay (in case of back-to-back transfers)
}

/*
 * SSD1680 e-Ink display helper function to send (a) command to the display
 *
 * @note The 60ns-100ns delays are implemented assuming the fastest possible SYSCLK speed
 *       on the STM32G031K8 (64MHz when using the PLL) - anything slower will work just as
 *       well and be unlikely to cause a noticeable time delay
 */
static void send_command(ssd1680_t *display, uint8_t cmd)
{
    display->io->set_dc(false);
    display->io->set_cs(false);
    for (uint8_t i = 0; i < 4; ++i)
        __asm__ volatile ("nop"); // 60ns delay

    display->io->spi_write(&cmd, 1);

    for (uint8_t i = 0; i < 5; ++i)
        __asm__ volatile ("nop"); // 65ns delay
    display->io->set_cs(true);
    for (uint8_t i = 0; i < 7; ++i)
        __asm__ volatile ("nop"); // 100ns delay (in case of back-to-back transfers)
}

static void transfer(ssd1680_t *display, uint8_t cmd, uint8_t data[], uint16_t data_len)
{
    send_command(display, cmd);
    send_data(display, data, data_len);
}

/*
 * Read a byte of the SSD1680 display's RAM
 *
 * @param red_ram selects if you want to read the red RAM or black/white RAM
 */
static uint8_t read_display_ram(ssd1680_t *display, bool red_ram, uint8_t x, uint16_t y)
{
    set_xy_address_counter(display, x, y);

    uint8_t ram_select = red_ram ? 1 : 0;
    transfer(display, 0x41, &ram_select, 1);
    send_command(display, 0x27);

    // clock out 2 bytes
    send_data(display, (uint8_t[]){0x00, 0x00}, 2);

    (void) display->io->spi_read(); // first value is dummy
    return display->io->spi_read();
}

static void set_xy_address_bounds(ssd1680_t *display, uint8_t x_start, uint8_t x_end, uint16_t y_start, uint16_t y_end)
{
    assert(x_start >= 0 && x_start <= 0x15);
    assert(x_end >= 0 && x_end <= 0x15);
    assert(y_start >= 0 && y_start <= 0x127);
    assert(y_end >= 0 && y_end <= 0x127);
    assert(x_start <= x_end);
    assert(y_start <= y_end);

    transfer(display, 0x44, (uint8_t[]){x_start & 0x3F, x_end & 0x3F}, 2);
    transfer(display, 0x45, (uint8_t[]){y_start & 0xFF, (y_start >> 8) & 0x01, y_end & 0xFF, (y_end >> 8) & 0x01}, 4);
}

static void set_xy_address_counter(ssd1680_t *display, uint8_t x, uint16_t y)
{
    assert(x >= 0 && x <= 0x15);
    assert(y >= 0 && y <= 0x127);

    transfer(display, 0x4E, (uint8_t[]){x & 0x3F}, 1);
    transfer(display, 0x4F, (uint8_t[]){y & 0xFF, (y >> 8) & 0x01}, 2);
}

/*
 * @warn Assumes scale of 1, 2, 3, or 4 - NOTHING ELSE
 */
static uint32_t scale_bits(uint8_t byte, uint8_t scale)
{
    uint32_t scaled_byte = 0;
    uint32_t mask = (1UL << scale) - 1;

    for (uint8_t i = 0; i < 8; ++i)
        if ((byte >> i) & 1)
            scaled_byte |= mask << (i * scale);

    return scaled_byte;
}
