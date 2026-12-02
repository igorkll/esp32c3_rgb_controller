#include "animations.h"
#include "ledstrip.h"
#include <stdatomic.h>

static _Atomic uint64_t tick = 0;

void animation_tick() {
    atomic_fetch_add_explicit(&tick, currentConfig.animation_speed, memory_order_relaxed);
}

static uint64_t get_animation_tick() {
    return atomic_load_explicit(&tick, memory_order_relaxed);
}

static void animation_0(size_t index) {
    int scaledIndex = index * ((float)currentConfig.animation_scale / 1000.0) * 10;
    int val = (scaledIndex + (get_animation_tick() / 200)) % 256;
    ledstrip_setHSV(index, val % 256, 255, currentConfig.animation_light);
}

static void animation_led(size_t index) {
    uint8_t mode = currentConfig.animation_mode[index];

    switch (mode) {
        case 0:
            animation_0(index);
            break;
    }
}

void animation_process() {
    for (size_t i = 0; i < currentConfig.led_count; i++) {
        if (currentConfig.animation_enabled[i]) {
            animation_led(i);
        }
    }
}
