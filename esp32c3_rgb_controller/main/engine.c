#include "engine.h"

void engine_init() {
    gpio_set_level(PIN_ENGINE, ENGINE_DISABLED_LEVEL);
    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << PIN_ENGINE,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLDOWN_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE
    };
    gpio_config(&io_conf);
}

static bool saved_state = false;

void engine_setState(bool state) {
    gpio_set_level(PIN_ENGINE, state ? ENGINE_ENABLED_LEVEL : ENGINE_DISABLED_LEVEL);
    saved_state = state;
}

bool engine_getState() {
    return saved_state;
}
