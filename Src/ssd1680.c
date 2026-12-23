/* TODO:
 *
 * power off function:
 *   - deep sleep w/ 0x10
 *   - power off
 *
 */

#include "ssd1680.h"
#include "ssd1680_defs.h"


static void data(ssd1680_t *display, uint8_t *data, uint8_t len);
static void command(ssd1680_t *display, uint8_t cmd);
__attribute__((always_inline)) static void waitBusy(ssd1680_t *display);


/*
 * SSD1680 e-Ink display init
 *
 * @brief Blocking init function to put the screen in a predictable state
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
        SSD1680_DATA_ENTRY_MODE_SETTING, 1, 0x03,
        SSD1680_SET_RAM_X, 1, 0x00,
        SSD1680_SET_RAM_Y, 2, 0x00, 0x00,
    };

    // wait 10ms
    display->io->wait_ms(10);

    // ensure screen isn't busy
    if (display->io->get_bsy() == true)
        waitBusy(display);

    // HW reset
    display->io->set_rst(true);
    display->io->wait_ms(10);
    display->io->set_rst(false);    // RST is active low
    display->io->wait_ms(10);
    display->io->set_rst(true);
    display->io->wait_ms(10);
    waitBusy(display);

    command(display, SSD1680_SW_RESET);
    display->io->wait_ms(10);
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


// static helpers

static void data(ssd1680_t *display, uint8_t *data, uint8_t len)
{
    if (display->dc_high == false)
        display->io->set_dc(true);

    display->io->spi_write(data, len);
}

static void command(ssd1680_t *display, uint8_t cmd)
{
    if (display->dc_high == true)
        display->io->set_dc(false);

    display->io->spi_write(&cmd, 1);
}

__attribute__((always_inline))
static void waitBusy(ssd1680_t *display)
{
    while (display->io->get_bsy() == true)
        ;
}
