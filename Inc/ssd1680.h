#ifndef SSD1680
#define SSD1680


#include <stdint.h>
#include <stdbool.h>


// metadata
#define SSD1680_SCREEN_W 250U
#define SSD1680_SCREEN_H 122U


typedef struct
{
    void (*spi_write)(const uint8_t *data, uint16_t len);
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
    ssd1680_config_t *config;
    ssd1680_io_t *io;
} ssd1680_t;


// setup functions
void ssd1680_init(ssd1680_t *display);
void ssd1680_sleep(ssd1680_t *display);
__attribute__((always_inline)) void ssd1680_wake(ssd1680_t *display);
void ssd1680_power_off(ssd1680_t *display);
void ssd1680_set_cpu_clock_period(ssd1680_t *display);

// update functions
void ssd1680_update_full(ssd1680_t *display);
void ssd1680_update_partial(ssd1680_t *display);


#endif
