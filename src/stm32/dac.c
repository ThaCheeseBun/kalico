// TODO: currently only tested/works on STM32F446, look into other MCUs

#include "command.h" // shutdown
#include "compiler.h" // ARRAY_SIZE
#include "gpio.h" // gpio_dac_setup
#include "internal.h" // GPIO
#include "sched.h" // sched_shutdown

DECL_CONSTANT("DAC_MAX", 4095);

static const uint8_t dac_pins[] = {
    GPIO('A', 4), GPIO('A', 5),
};

struct gpio_dac
gpio_dac_setup(uint32_t pin, uint16_t val)
{
    int chan;
    for (chan=0; ; chan++) {
        if (chan >= ARRAY_SIZE(dac_pins))
            shutdown("Not a valid DAC pin");
        if (dac_pins[chan] == pin)
            break;
    }

    DAC_TypeDef *dac = DAC1;
    uint32_t dac_base = DAC_BASE;

    // per docs recommendation
    gpio_peripheral(pin, GPIO_ANALOG, 0);

    if (!is_enabled_pclock(dac_base)) {
        enable_pclock(dac_base);
    }

    if (chan == 0) {
        dac->CR |= DAC_CR_EN1;
    } else {
        dac->CR |= DAC_CR_EN2;
    }

    struct gpio_dac g = { .dac = dac, .chan = chan };
    gpio_dac_write(g, val);
    return g;
}

void
gpio_dac_write(struct gpio_dac g, uint16_t val)
{
    DAC_TypeDef *dac = g.dac;
    if (g.chan == 0) {
        dac->DHR12R1 = val & 0xFFF;
    } else {
        dac->DHR12R2 = val & 0xFFF;
    }
}
