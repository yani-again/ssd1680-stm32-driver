/* TODO:
 *
 * power off function:
 *   - deep sleep w/ 0x10
 *   - power off
 *
 */

#include "ssd1680.h"
#include "ssd1680_defs.h"


static void command(ssd1680_t *display, uint8_t cmd);


/*
 * SSD1680 e-Ink display init
 *
 * @brief Blocking init function to put the screen in a predictable state
 *
 * @warn The function is blocking, so it'll wait for the BUSY pin in a `while` loop
 */
void ssd1680_init(ssd1680_t *display)
{
    /* TODO - init sequence
     * 1. supply power and wait 10ms
     * 2. hw reset - NOTE RST IS ACTIVE LOW!!!
     *    - wait for BSY
     * 3. sw reset w/ 0x12
     * 4. wait 10ms
     *    - wait for BSY
     * 5. init commands: 0x01, 0x11, 0x44, 0x45
     * 6. do border w/ 0x3C
     */
    uint8_t init_sequence[] = {
        SSD1680_SW_RESET, 0,
        SSD1680_BORDER_WAVEFORM_CONTROL, 1, 0x04,
        SSD1680_GATE_DRIVING_VOLTAGE_CONTROL, 1, 0x17,
        SSD1680_DATA_ENTRY_MODE_SETTING, 1, 0x03,
        SSD1680_SET_RAM_X, 1, 0x00,
        SSD1680_SET_RAM_Y, 2, 0x00, 0x00,
    };

    while (display->io->get_bsy() == true)
        ;

    command(display, SSD1680_SW_RESET);

    // datasheet says BUSY pin will go high, so wait for it to avoid skipping
    display->io->wait_ms(2);
    while (display->io->get_bsy() == true)
        ;

#ifdef SSD1680_BLACK_BORDER
#else
#endif

    // optional config

    return;
}


// static helpers

static void send(ssd1680_t *display, uint8_t *data, uint8_t len, bool dc_high)
{
    if (dc_high == true)
        display->io->set_dc(true);
    else
        display->io->set_dc(false);

    display->io->spi_write(data, len);
}

static void command(ssd1680_t *display, uint8_t cmd)
{
    send(display, &cmd, 1, false);
}
