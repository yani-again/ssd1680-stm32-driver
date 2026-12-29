#include <assert.h>
#include "ssd1680.h"
#include "ssd1680_defs.h"
#include "ssd1680_fonts.h"


static void data(ssd1680_t *display, uint8_t *data, uint8_t len);
static void command(ssd1680_t *display, uint8_t cmd);
__attribute__((always_inline)) static inline void waitBusy(ssd1680_t *display);
__attribute__((always_inline)) static inline void wait_ms(uint32_t cpu_clock_period_ns, uint32_t ms);
__attribute__((always_inline)) static inline void wait_ns(uint32_t cpu_clock_period_ns, uint32_t us);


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
    /*
     * init_sequence is structured like:
     * { command, data count, data1, data2, data3, ... }
     */
    uint8_t init_sequence[] = {
        SSD1680_BORDER_WAVEFORM_CONTROL, 1, 0x04,
        SSD1680_GATE_DRIVING_VOLTAGE_CONTROL, 1, 0x17,
        SSD1680_TEMPERATURE_SENSOR_CONTROL, 1, 0x80,
        SSD1680_DATA_ENTRY_MODE_SETTING, 1, 0x03,
        SSD1680_SET_RAM_X, 1, 0x00,
        SSD1680_SET_RAM_Y, 2, 0x00, 0x00,
    };

    // calc. clock period first as it's needed for `wait_` functions
    ssd1680_set_cpu_clock_period(display);

    // wait 10ms
    display->io->set_ena(true);
    display->io->set_cs(true);
    display->io->set_rst(true);
    wait_ms(display->config->cpu_clock_period_ns, 10);

    // ensure screen isn't busy
    if (display->io->get_bsy() == true)
        waitBusy(display);

    // HW reset
    display->io->set_rst(true);
    wait_ms(display->config->cpu_clock_period_ns, 10);
    display->io->set_rst(false);    // RST is active low
    wait_ms(display->config->cpu_clock_period_ns, 10);
    display->io->set_rst(true);
    wait_ms(display->config->cpu_clock_period_ns, 10);
    waitBusy(display);

    command(display, SSD1680_SW_RESET);
    wait_ms(display->config->cpu_clock_period_ns, 10);
    // datasheet says BUSY pin will go high, so wait for it to avoid skipping
    waitBusy(display);

    // actual config part
    for (uint8_t i = 0; i < sizeof(init_sequence); i += (2 + init_sequence[i + 1]))
    {
        if (init_sequence[i + 1] == 0)
        {
            command(display, init_sequence[i]);
        }
        else
        {
            command(display, init_sequence[i]);
            data(display, init_sequence + i + 2, init_sequence[i + 1]);
        }
    }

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
    uint8_t power_off_sequence[] = {
        SSD1680_DEEP_SLEEP_MODE, 0x01,
    };

    if (display->io->get_bsy() == true)
        waitBusy(display);

    command(display, power_off_sequence[0]);
    data(display, power_off_sequence + 1, 1);

    // datasheet says BUSY will go high while in deep sleep mode
    // wait for BUSY == high, aka screen has entered deep sleep
    while (display->io->get_bsy() == false)
        ;
}

/* SSD1680 e-Ink display wake-up function
 *
 * @brief Calls the `ssd1680_init` function as the wake-up sequence is the same,
 *        refer to that function's documentation
 */
__attribute__((always_inline))
void ssd1680_wake(ssd1680_t *display)
{
    ssd1680_init(display);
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

/*
 * Sets the CPU clock period in the display struct for use in delay functions
 */
void ssd1680_set_cpu_clock_hz(ssd1680_t *display)
{
    uint32_t cpu_clock_speed_hz = display->io->get_cpu_clock_hz();

    if (cpu_clock_speed_hz == 0)
    {
        display->io->set_ena(false);
        return;
    }

    display->config->cpu_clock_period_ns = 1000000000U / cpu_clock_speed_hz;

    // don't allow a clock period of 0
    if (display->config->cpu_clock_period_ns == 0)
        display->config->cpu_clock_period_ns = 1U;
}

void ssd1680_update_full(ssd1680_t *display)
{
    uint8_t update_sequence[] = {
        SSD1680_DISPLAY_UPDATE_CONTROL2, 0xF7,
        SSD1680_MASTER_ACTIVATION,
    };

    // set display to update in mode 1
    command(display, update_sequence[0]);
    data(display, update_sequence + 1, 1);

    // update
    command(display, update_sequence[2]);
}

void ssd1680_update_partial(ssd1680_t *display)
{
    uint8_t update_sequence[] = {
        SSD1680_DISPLAY_UPDATE_CONTROL2, 0xFF,
        SSD1680_MASTER_ACTIVATION,
    };

    // set display to update in mode 2
    command(display, update_sequence[0]);
    data(display, update_sequence + 1, 1);

    // update
    command(display, update_sequence[2]);
}


// shape functions

/*
 * SSD1680 e-Ink display draw rectangle
 *
 * @brief Draws hollow rectangle in the partial frame buffer, and is non-destructive to elements
 *        which do not touch the rectangle's walls
 */
void ssd1680_draw_rect(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, ssd1680_rect_t rect, ssd1680_color color)
{
    ssd1680_hline_t hline;
    ssd1680_vline_t vline;

    // rect out of bounds (left)
    if ((rect.x + rect.width - 1) < frame_buffer->start_x)
        return;
    // rect out of bounds (right)
    if (rect.x > (frame_buffer->start_x + SSD1680_BUFFER_W - 1))
        return;

    // draw top wall
    hline.x = rect.x;
    hline.y = rect.y;
    hline.width = rect.width;
    ssd1680_draw_hline(display, frame_buffer, hline, color);

    // draw bottom wall
    hline.y = rect.y + rect.height - 1;
    hline.width = rect.width;
    ssd1680_draw_hline(display, frame_buffer, hline, color);

    // draw left wall
    vline.x = rect.x;
    vline.y = rect.y;
    vline.height = rect.height;
    ssd1680_draw_vline(display, frame_buffer, vline, color);

    // draw right wall
    vline.x = rect.x + rect.width - 1;
    ssd1680_draw_vline(display, frame_buffer, vline, color);
}

/*
 * SSD1680 e-Ink display fill rectangle
 *
 * @brief Draws and fills in a rectangle within the partial frame buffer, is destructive to elements
 *        within the rectangle's walls
 */
void ssd1680_fill_rect(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, ssd1680_rect_t rect, ssd1680_color color)
{
    // rect out of bounds (left)
    if ((rect.x + rect.width - 1) < frame_buffer->start_x)
        return;
    // rect out of bounds (right)
    if (rect.x > (frame_buffer->start_x + SSD1680_BUFFER_W - 1))
        return;

    uint8_t x_offset = (rect.x > frame_buffer->start_x) ? rect.x - frame_buffer->start_x : 0;
    uint8_t start_byte = 0xFFU >> (x_offset & 7U);

    // edge case: very short line that ends on the same byte
    if (((x_offset & 7U) + rect.width - 1) < 7U)
        start_byte &= ~(0xFFU >> ((x_offset & 7U) + rect.width));

    // draw edge bytes for whole height
    if (color == SSD1680_COLOR_BLACK)
        for (uint8_t i = rect.y; i < rect.y + rect.height; ++i)
            frame_buffer->buffer[rect.y + i][x_offset >> 3] &= ~start_byte;
    else
        for (uint8_t i = rect.y; i < rect.y + rect.height; ++i)
            frame_buffer->buffer[rect.y + i][x_offset >> 3] |= start_byte;

    // rest of line (without end byte) multiplied by height
    // loop for as long as next byte is fully part of the line
    for (uint8_t i = rect.x - (rect.x & 7U); i + 8 <= rect.x + rect.width - 1; i += 8)
    {
        x_offset += 8;
        if (x_offset >= SSD1680_BUFFER_W) // end of buffer
            return;

        if (color == SSD1680_COLOR_BLACK)
            for (uint8_t i = rect.y; i < rect.y + rect.height; ++i)
                frame_buffer->buffer[rect.y + i][x_offset >> 3] = 0x00;
        else
            for (uint8_t i = rect.y; i < rect.y + rect.height; ++i)
                frame_buffer->buffer[rect.y + i][x_offset >> 3] = 0xFF;
    }
    x_offset += 8;
    if (x_offset >= SSD1680_BUFFER_W) // end of buffer
        return;

    // end of line
    uint8_t end_byte = 0xFF << (7 - ((rect.x + rect.width - 1) & 7U));
    if (color == SSD1680_COLOR_BLACK)
        for (uint8_t i = rect.y; i < rect.y + rect.height; ++i)
            frame_buffer->buffer[rect.y + i][x_offset >> 3] &= ~end_byte;
    else
        for (uint8_t i = rect.y; i < rect.y + rect.height; ++i)
            frame_buffer->buffer[rect.y + i][x_offset >> 3] |= end_byte;
}

/*
 * SSD1680 e-Ink display draw horizontal line
 *
 * @brief Draws a horizontal line onto a passed partial frame buffer, if the line is inside the
 *        bounds of the frame buffer
 */
void ssd1680_draw_hline(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, ssd1680_hline_t hline, ssd1680_color color)
{
    // line out of bounds (left)
    if ((hline.x + hline.width - 1) < frame_buffer->start_x)
        return;
    // line out of bounds (right)
    if (hline.x > (frame_buffer->start_x + SSD1680_BUFFER_W - 1))
        return;

    uint8_t x_offset = (hline.x > frame_buffer->start_x) ? hline.x - frame_buffer->start_x : 0;
    uint8_t start_byte = 0xFFU >> (x_offset & 7U);

    // edge case: very short line that ends on the same byte
    if (((x_offset & 7U) + hline.width - 1) < 7U)
        start_byte &= ~(0xFFU >> ((x_offset & 7U) + hline.width));

    if (color == SSD1680_COLOR_BLACK)
        frame_buffer->buffer[hline.y][x_offset >> 3] &= ~start_byte;
    else
        frame_buffer->buffer[hline.y][x_offset >> 3] |= start_byte;

    // rest of line (without end byte)
    // loop for as long as next byte is fully part of the line
    for (uint8_t i = hline.x - (hline.x & 7U); i + 8 <= hline.x + hline.width - 1; i += 8)
    {
        x_offset += 8;
        if (x_offset >= SSD1680_BUFFER_W) // end of buffer
            return;

        if (color == SSD1680_COLOR_BLACK)
            frame_buffer->buffer[hline.y][x_offset >> 3] = 0x00;
        else
            frame_buffer->buffer[hline.y][x_offset >> 3] = 0xFF;
    }
    x_offset += 8;
    if (x_offset >= SSD1680_BUFFER_W) // end of buffer
        return;

    // end of line
    uint8_t end_byte = 0xFF << (7 - ((hline.x + hline.width - 1) & 7U));
    if (color == SSD1680_COLOR_BLACK)
        frame_buffer->buffer[hline.y][x_offset >> 3] &= ~end_byte;
    else
        frame_buffer->buffer[hline.y][x_offset >> 3] |= end_byte;
}

/*
 * SSD1680 e-Ink display draw vertical line
 *
 * @brief Draws a vertical line onto a passed partial frame buffer, if the line is inside the
 *        bounds of the frame buffer
 */
void ssd1680_draw_vline(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, ssd1680_vline_t vline, ssd1680_color color)
{
    // line out of bounds (left)
    if (vline.x < frame_buffer->start_x)
        return;
    // line out of bounds (right)
    if (vline.x > (frame_buffer->start_x + SSD1680_BUFFER_W - 1))
        return;

    uint8_t x_offset = vline.x - frame_buffer->start_x;
    if (color == SSD1680_COLOR_BLACK)
        for (uint16_t i = 0; i < vline.height; ++i)
            frame_buffer->buffer[vline.y + i][x_offset >> 3] &= ~(0x80U >> (x_offset & 7));
    else
        for (uint16_t i = 0; i < vline.height; ++i)
            frame_buffer->buffer[vline.y + i][x_offset >> 3] |= 0x80U >> (x_offset & 7);
}

// TODO: docs
/*
 * SSD1680 e-Ink display draw pixel
 *
 * @brief Draws a single pixel in the frame buffer (if in bounds)
 */
void ssd1680_draw_pixel(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, uint8_t x, uint16_t y, ssd1680_color color)
{
    // pixel out of bounds (left)
    if (x < frame_buffer->start_x)
        return;
    // pixel out of bounds (right)
    if (x > (frame_buffer->start_x + SSD1680_BUFFER_W - 1))
        return;

    // else pixel in bounds
    uint8_t x_offset = x - frame_buffer->start_x;
    if (color == SSD1680_COLOR_BLACK)
        frame_buffer->buffer[y][x_offset >> 3] &= ~(0x80U >> (x_offset & 7));
    else
        frame_buffer->buffer[y][x_offset >> 3] |= 0x80U >> (x_offset & 7);
}

// text functions
// TODO
void ssd1680_draw_string(ssd1680_t *display, ssd1680_frame_buffer_t *frame_buffer, ssd1680_string_t string, uint8_t scale, ssd1680_color color)
{
    uint8_t x_offset;

    // string out of bounds (left)
    if((string.x_byte + string.len - 1) < (frame_buffer->start_x >> 3))
        return;
    // string out of bounds (right)
    if (string.x_byte > ((frame_buffer->start_x + SSD1680_BUFFER_W - 1) >> 3))
        return;

    x_offset = (string.x_byte > (frame_buffer->start_x >> 3)) ? string.x_byte - (frame_buffer->start_x >> 3) : 0;
    for (uint8_t i = 0; i < string.len; ++i)
    {
        if ((x_offset + i) >= SSD1680_BUFFER_W)
            break;

        for (uint8_t j = 0; j < 8; ++i)
        {
            // space is the first character in fonts_8x8
            frame_buffer->buffer[string.y + j][x_offset + i] = fonts_8x8[string.string[i] - ' '][j];
        }
    }
}


// static helpers

static void data(ssd1680_t *display, uint8_t *data, uint8_t len)
{
    display->io->set_dc(true);
    display->io->set_cs(false);
    wait_ns(display->config->cpu_clock_period_ns, 60);

    display->io->spi_write(data, len);

    wait_ns(display->config->cpu_clock_period_ns, 65);
    display->io->set_cs(true);
    wait_ns(display->config->cpu_clock_period_ns, 100);
}

static void command(ssd1680_t *display, uint8_t cmd)
{
    display->io->set_dc(false);
    display->io->set_cs(false);
    wait_ns(display->config->cpu_clock_period_ns, 60);

    display->io->spi_write(&cmd, 1);

    wait_ns(display->config->cpu_clock_period_ns, 65);
    display->io->set_cs(true);
    wait_ns(display->config->cpu_clock_period_ns, 100);
}

__attribute__((always_inline))
static inline void waitBusy(ssd1680_t *display)
{
    while (display->io->get_bsy() == true)
        ;
}

/*
 * Wait a specified amount of milliseconds
 *
 * @param cpu_clock_period_ns is the clock period in nanoseconds, not milliseconds
 *
 * @warn The function doesn't guarantee to wait the exact amount of ms, only that it'll wait AT
 *       LEAST that many ms.
 *
 * @warn The passed ms parameter must not exceed 4,294 (4.29 seconds)
 */
__attribute__((always_inline))
static inline void wait_ms(uint32_t cpu_clock_period_ns, uint32_t ms)
{
    uint32_t ns = ms * 1000000;
    volatile uint32_t time = 0;
    while (time < ns)
        time += cpu_clock_period_ns;
}

/*
 * Wait a specified amount of nanoseconds
 *
 * @warn The function doesn't guarantee to wait the exact amount of ns, only that
 *       it'll wait AT LEAST that many ns.
 */
__attribute__((always_inline))
static inline void wait_ns(uint32_t cpu_clock_period_ns, uint32_t ns)
{
    volatile uint32_t time = 0;
    while (time < ns)
        time += cpu_clock_period_ns;
}

/*
 * Read a byte of the SSD1680 display's RAM
 *
 * @param red_ram selects if you want to read the red RAM or black/white RAM
 */
static uint8_t read_display_ram(ssd1680_t *display, bool red_ram)
{
    command(display, SSD1680_READ_RAM_OPTION);
    uint8_t ram_select = red_ram == false ? 0 : 1;
    data(display, &ram_select, 1);

    // TODO

    return 0;
}

static void set_xy_address_bounds(ssd1680_t *display, uint8_t x_start, uint8_t x_end, uint16_t y_start, uint16_t y_end)
{
    assert(x_start >= 0 && x_start <= 0x15);
    assert(x_end >= 0 && x_end <= 0x15);
    assert(y_start >= 0 && y_start <= 0x127);
    assert(y_end >= 0 && y_end <= 0x127);
    assert(x_start <= x_end);
    assert(y_start <= y_end);

    uint8_t set_address_sequence[] = {
        SSD1680_SET_RAM_X, x_start, x_end,
        SSD1680_SET_RAM_Y, y_start & 0xFF, (y_start >> 8) & 0xFF, y_end & 0xFF, (y_end >> 8) & 0xFF,
    };

    command(display, set_address_sequence[0]);
    data(display, set_address_sequence + 1, 2);
    command(display, set_address_sequence[3]);
    data(display, set_address_sequence + 4, 4);
}

static void set_xy_address_counter(ssd1680_t *display, uint8_t x, uint16_t y)
{
    assert(x >= 0 && x <= 0x15);
    assert(y >= 0 && y <= 0x127);

    uint8_t set_address_sequence[] = {
        SSD1680_SET_RAM_X, x,
        SSD1680_SET_RAM_Y, y & 0xFF, (y >> 8) & 0xFF,
    };

    command(display, set_address_sequence[0]);
    data(display, set_address_sequence + 1, 1);
    command(display, set_address_sequence[2]);
    data(display, set_address_sequence + 3, 2);
}
