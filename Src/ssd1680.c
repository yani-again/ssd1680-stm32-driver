/* TODO
 *
 */

#include "ssd1680.h"
#include "ssd1680_defs.h"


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
