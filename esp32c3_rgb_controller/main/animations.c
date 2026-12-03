
#include "animations.h"
#include "ledstrip.h"

#include <stdatomic.h>
#include <stdint.h>
#include <stddef.h>
#include <math.h>

#define PI       3.14159265358979323846f
#define PI2      6.28318530717958647692f

static _Atomic uint64_t tick = 0;

// --------------------------------------------------
// Common
// --------------------------------------------------

size_t process_led_index(size_t index) {
    if (currentConfig.animation_reverse) {
        return currentConfig.led_count - 1 - index;
    }

    return index;
}

void animation_tick(void) {
    atomic_fetch_add_explicit(
        &tick,
        currentConfig.animation_speed,
        memory_order_relaxed
    );
}

static uint64_t get_animation_tick(void) {
    return atomic_load_explicit(&tick, memory_order_relaxed);
}

// speed = 500 -> normal speed
// speed = 1   -> 500 times slower
// speed = 1000 -> 2 times faster

static double get_time(void) {
    return (double)get_animation_tick() / 500.0;
}

// scale = 1000 -> normal
// scale = 200  -> pattern 5 times larger
// scale = 4000 -> pattern 4 times denser

static float get_scale(void) {
    float scale = (float)currentConfig.animation_scale;

    if (scale < 200.0f)
        scale = 200.0f;

    if (scale > 4000.0f)
        scale = 4000.0f;

    return scale / 1000.0f;
}

static float mod_positive(double value, float period) {
    float result = (float)fmod(value, period);

    if (result < 0.0f)
        result += period;

    return result;
}

static float wave(double value) {
    return (sinf((float)fmod(value, (double)PI2)) + 1.0f) * 0.5f;
}

static uint8_t to_u8(float value) {
    if (!(value > 0.0f))
        return 0;

    if (value >= 255.0f)
        return 255;

    return (uint8_t)(value + 0.5f);
}

static uint8_t to_hue(float value) {
    float result = fmodf(value, 256.0f);

    if (result < 0.0f)
        result += 256.0f;

    return (uint8_t)result;
}

static void set_led(
    size_t index,
    float hue,
    float saturation,
    float brightness
) {
    float value = (float)currentConfig.animation_light * brightness;

    ledstrip_setHSV(
        process_led_index(index),
        to_hue(hue),
        to_u8(saturation),
        to_u8(value)
    );
}

static uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;

    return x;
}

static float hash01(uint32_t x) {
    return (hash32(x) & 0x00FFFFFFu) / 16777215.0f;
}

static float get_pos(size_t index, float scale) {
    return (float)index * scale;
}

// --------------------------------------------------
// 0. Rainbow
// --------------------------------------------------

static void animation_0(size_t i, float pos, double t) {
    set_led(
        i,
        pos * 10.0f + (float)(t * 2.5),
        255,
        1.0f
    );
}

// --------------------------------------------------
// 1. Rainbow Wave
// --------------------------------------------------

static void animation_1(size_t i, float pos, double t) {
    float brightness = 0.15f +
        wave(pos * 0.25f - t * 0.055) * 0.85f;

    set_led(
        i,
        pos * 10.0f + (float)(t * 2.5),
        255,
        brightness
    );
}

// --------------------------------------------------
// 2. Breathing
// --------------------------------------------------

static void animation_2(size_t i, float pos, double t) {
    float brightness = 0.08f +
        wave(t * 0.045 + pos * 0.008f) * 0.92f;

    set_led(
        i,
        160,
        255,
        brightness
    );
}

// --------------------------------------------------
// 3. Color Wipe
// --------------------------------------------------

static void animation_3(size_t i, float pos, double t) {
    float local = mod_positive(pos, 24.0f);
    float progress = mod_positive(t * 0.45, 24.0f);

    float brightness = local < progress ? 1.0f : 0.015f;

    set_led(
        i,
        190.0f + (pos / 24.0f) * 20.0f,
        255,
        brightness
    );
}

// --------------------------------------------------
// 4. Comet
// --------------------------------------------------

static void animation_4(
    size_t i,
    float pos,
    float scale,
    double t
) {
    float length = (float)currentConfig.led_count * scale;

    if (length <= 0.0f)
        return;

    float head = mod_positive(t * 0.8, length);
    float distance = mod_positive(head - pos, length);

    float brightness = 0.015f + expf(-distance * 0.7f) * 0.985f;

    set_led(i, 145, 255, brightness);
}

// --------------------------------------------------
// 5. Scanner
// --------------------------------------------------

static void animation_5(
    size_t i,
    float pos,
    float scale,
    double t
) {
    float length = (float)(currentConfig.led_count - 1) * scale;

    if (length <= 0.0f) {
        set_led(i, 0, 255, 1.0f);
        return;
    }

    float period = length * 2.0f;
    float movement = mod_positive(t * 0.8, period);

    float head = movement <= length
        ? movement
        : period - movement;

    float distance = fabsf(pos - head);

    float brightness = 0.015f + expf(-distance * 1.0f) * 0.985f;

    set_led(i, 0, 255, brightness);
}

// --------------------------------------------------
// 6. Twinkle Stars
// --------------------------------------------------

static void animation_6(size_t i, float pos, double t) {
    double q = t * 0.10 + pos * 0.002;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)i * 73856093u ^
        (uint32_t)slot * 19349663u
    );

    float event = hash01(seed) > 0.80f;

    float sparkle = powf(sinf(PI * phase), 8.0f);

    float brightness = 0.025f + event * sparkle * 0.975f;

    set_led(i, 155, 70, brightness);
}

// --------------------------------------------------
// 7. Christmas Lights
// --------------------------------------------------

static void animation_7(size_t i, float pos, double t) {
    int block = (int)(pos / 3.0f);

    float hue;

    switch ((block % 3 + 3) % 3) {
        case 0: hue = 0;  break;
        case 1: hue = 85; break;
        default: hue = 42; break;
    }

    double q = t * 0.08 + block * 0.31;

    uint64_t slot = (uint64_t)floor(q);

    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)block * 92821u ^
        (uint32_t)slot * 68917u
    );

    float sparkle = hash01(seed) > 0.96f
        ? powf(sinf(PI * phase), 4.0f)
        : 0.0f;

    if (sparkle > 0.1f) {
        set_led(i, 0, 0, sparkle);
    } else {
        set_led(i, hue, 255, 0.8f);
    }
}

// --------------------------------------------------
// 8. Snowfall
// --------------------------------------------------

static void animation_8(size_t i, float pos, double t) {
    double q = t * 0.09 - pos * 0.025;

    float brightness = 0.04f +
        powf(wave(q), 12.0f) * 0.96f;

    set_led(i, 150, 35, brightness);
}

// --------------------------------------------------
// 9. Fire
// --------------------------------------------------

static void animation_9(size_t i, float pos, double t) {
    double q = t * 0.35 + pos * 0.25;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)i * 92821u ^
        (uint32_t)slot * 68917u
    );

    float a = hash01(seed);
    float b = hash01(seed + 1u);

    float smooth = phase * phase * (3.0f - 2.0f * phase);

    float noise = a + (b - a) * smooth;

    float heat = 0.15f +
        noise * 0.70f +
        wave(pos * 0.45f - t * 0.05) * 0.15f;

    if (heat > 1.0f)
        heat = 1.0f;

    set_led(
        i,
        5.0f + heat * 32.0f,
        255,
        0.2f + heat * 0.8f
    );
}

// --------------------------------------------------
// 10. Ocean
// --------------------------------------------------

static void animation_10(size_t i, float pos, double t) {
    float w = wave(pos * 0.16f - t * 0.04);

    set_led(
        i,
        135.0f + w * 35.0f,
        255,
        0.2f + w * 0.8f
    );
}

// --------------------------------------------------
// 11. Aurora
// --------------------------------------------------

static void animation_11(size_t i, float pos, double t) {
    float a = wave(pos * 0.08f - t * 0.025);
    float b = wave(pos * 0.17f + t * 0.018);

    float brightness = 0.12f + a * b * 0.88f;

    set_led(
        i,
        80.0f + a * 70.0f,
        220,
        brightness
    );
}

// --------------------------------------------------
// 12. Meteor Rain
// --------------------------------------------------

static void animation_12(
    size_t i,
    float pos,
    float scale,
    double t
) {
    float length = (float)currentConfig.led_count * scale;

    if (length <= 0.0f)
        return;

    float brightness = 0.01f;

    for (int k = 0; k < 3; k++) {
        float head = mod_positive(
            t * 1.1 + length * k / 3.0,
            length
        );

        float distance = mod_positive(head - pos, length);

        float meteor = expf(-distance * 0.9f);

        if (meteor > brightness)
            brightness = meteor;
    }

    set_led(i, 155, 100, brightness);
}

// --------------------------------------------------
// 13. Color Waves
// --------------------------------------------------

static void animation_13(size_t i, float pos, double t) {
    float a = wave(pos * 0.12f - t * 0.03);
    float b = wave(pos * 0.23f + t * 0.04);

    set_led(
        i,
        128.0f + a * 110.0f,
        255,
        0.2f + b * 0.8f
    );
}

// --------------------------------------------------
// 14. Theater Chase
// --------------------------------------------------

static void animation_14(size_t i, float pos, double t) {
    int block = (int)(pos / 3.0f);
    int shift = (int)(t * 0.3);

    int phase = (block + shift) % 3;

    set_led(
        i,
        38,
        255,
        phase == 0 ? 1.0f : 0.015f
    );
}

// --------------------------------------------------
// 15. Police Lights
// --------------------------------------------------

static void animation_15(size_t i, float pos, double t) {
    int block = (int)(pos / 5.0f);

    float hue = (block % 2) ? 170.0f : 0.0f;

    float phase = mod_positive(t * 0.16, 1.0f);

    int on =
        phase < 0.16f ||
        (phase >= 0.28f && phase < 0.44f);

    set_led(
        i,
        hue,
        255,
        on ? 1.0f : 0.015f
    );
}

// --------------------------------------------------
// 16. Strobe
// --------------------------------------------------

static void animation_16(size_t i, float pos, double t) {
    float phase = mod_positive(
        t * 0.24 + pos * 0.025f,
        1.0f
    );

    set_led(
        i,
        0,
        0,
        phase < 0.12f ? 1.0f : 0.0f
    );
}

// --------------------------------------------------
// 17. Pulse
// --------------------------------------------------

static void animation_17(size_t i, float pos, double t) {
    float p = wave(pos * 0.12f - t * 0.045);

    float brightness = 0.02f + powf(p, 6.0f) * 0.98f;

    set_led(i, 190, 255, brightness);
}

// --------------------------------------------------
// 18. Sparkle
// --------------------------------------------------

static void animation_18(size_t i, float pos, double t) {
    double q = t * 0.12 + pos * 0.005;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)i * 1234567u ^
        (uint32_t)slot * 7654321u
    );

    float event = hash01(seed) > 0.88f;

    float sparkle = powf(sinf(PI * phase), 5.0f);

    float brightness = 0.025f + event * sparkle * 0.975f;

    set_led(
        i,
        35,
        25,
        brightness
    );
}

// --------------------------------------------------
// 19. Sunset
// --------------------------------------------------

static void animation_19(size_t i, float pos, double t) {
    float a = wave(pos * 0.07f + t * 0.008);
    float b = wave(pos * 0.12f - t * 0.02);

    set_led(
        i,
        4.0f + a * 42.0f,
        245,
        0.35f + b * 0.65f
    );
}

// --------------------------------------------------
// 20. Dual Color Chase
// --------------------------------------------------

static void animation_20(size_t i, float pos, double t) {
    int block = (int)(pos / 4.0f);
    int shift = (int)(t * 0.25);

    int phase = (block + shift) % 4;

    float hue = (block % 2) ? 170.0f : 0.0f;

    set_led(
        i,
        hue,
        255,
        phase < 2 ? 1.0f : 0.02f
    );
}

// --------------------------------------------------
// 21. Candy Cane
// --------------------------------------------------

static void animation_21(size_t i, float pos, double t) {
    int stripe = (int)((pos + t * 2.0) / 4.0f);

    if (stripe % 2 == 0) {
        set_led(i, 0, 255, 1.0f);
    } else {
        set_led(i, 0, 0, 1.0f);
    }
}

// --------------------------------------------------
// 22. Lightning
// --------------------------------------------------

static void animation_22(size_t i, float pos, double t) {
    int block = (int)(pos / 12.0f);

    double q = t * 0.2 + block * 0.37;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)block * 92821u ^
        (uint32_t)slot * 68917u
    );

    int event = hash01(seed) > 0.965f;

    int flash = event &&
        (phase < 0.06f ||
         (phase > 0.12f && phase < 0.16f));

    set_led(
        i,
        160,
        180,
        flash ? 1.0f : 0.015f
    );
}

// --------------------------------------------------
// 23. Lava
// --------------------------------------------------

static void animation_23(size_t i, float pos, double t) {
    float a = wave(pos * 0.11f + t * 0.018);
    float b = wave(pos * 0.23f - t * 0.025);

    float heat = a * 0.65f + b * 0.35f;

    set_led(
        i,
        2.0f + heat * 30.0f,
        255,
        0.12f + powf(heat, 3.0f) * 0.88f
    );
}

// --------------------------------------------------
// 24. Confetti
// --------------------------------------------------

static void animation_24(size_t i, float pos, double t) {
    double q = t * 0.07 + pos * 0.004;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)i * 92821u ^
        (uint32_t)slot * 68917u
    );

    float event = hash01(seed);

    float brightness = 0.0f;

    if (event > 0.65f) {
        brightness = (1.0f - phase);
        brightness *= brightness;
    }

    float hue = hash01(seed + 1u) * 255.0f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// Animation dispatcher
// --------------------------------------------------

static void animation_led(
    size_t index,
    float pos,
    float scale,
    double t
) {
    switch (currentConfig.animation_mode[index]) {
        case 0:  animation_0(index, pos, t); break;
        case 1:  animation_1(index, pos, t); break;
        case 2:  animation_2(index, pos, t); break;
        case 3:  animation_3(index, pos, t); break;
        case 4:  animation_4(index, pos, scale, t); break;
        case 5:  animation_5(index, pos, scale, t); break;
        case 6:  animation_6(index, pos, t); break;
        case 7:  animation_7(index, pos, t); break;
        case 8:  animation_8(index, pos, t); break;
        case 9:  animation_9(index, pos, t); break;
        case 10: animation_10(index, pos, t); break;
        case 11: animation_11(index, pos, t); break;
        case 12: animation_12(index, pos, scale, t); break;
        case 13: animation_13(index, pos, t); break;
        case 14: animation_14(index, pos, t); break;
        case 15: animation_15(index, pos, t); break;
        case 16: animation_16(index, pos, t); break;
        case 17: animation_17(index, pos, t); break;
        case 18: animation_18(index, pos, t); break;
        case 19: animation_19(index, pos, t); break;
        case 20: animation_20(index, pos, t); break;
        case 21: animation_21(index, pos, t); break;
        case 22: animation_22(index, pos, t); break;
        case 23: animation_23(index, pos, t); break;
        case 24: animation_24(index, pos, t); break;
    }
}

// --------------------------------------------------
// Main
// --------------------------------------------------

void animation_process(void) {
    float scale = get_scale();
    double t = get_time();

    for (size_t i = 0; i < currentConfig.led_count; i++) {
        if (currentConfig.animation_enabled[i]) {
            float pos = get_pos(i, scale);

            animation_led(i, pos, scale, t);
        }
    }
}
