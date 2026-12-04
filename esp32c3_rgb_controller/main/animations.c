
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
// 25. Candlelight
// --------------------------------------------------

static void animation_25(size_t i, float pos, double t) {
    int candle = (int)floorf(pos / 5.0f);

    double q = t * 0.18 + candle * 2.73;
    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)candle * 73856093u ^
        (uint32_t)slot * 19349663u
    );

    float a = hash01(seed);
    float b = hash01(seed + 1u);
    float smooth = phase * phase * (3.0f - 2.0f * phase);
    float flicker = a + (b - a) * smooth;

    float local = mod_positive(pos, 5.0f);
    float brightness = 0.48f + flicker * 0.42f;

    if (local < 0.65f)
        brightness += 0.1f;

    set_led(i, 24.0f + flicker * 9.0f, 210, brightness);
}

// --------------------------------------------------
// 26. Holly Garland
// --------------------------------------------------

static void animation_26(size_t i, float pos, double t) {
    int branch = (int)floorf(pos / 8.0f);
    float local = mod_positive(pos, 8.0f);

    float pulse = 0.82f +
        wave(t * 0.035 + branch * 0.4) * 0.16f;

    if (local < 1.7f || local >= 6.3f) {
        set_led(i, 92, 245, pulse);
    } else if (local > 2.5f && local < 5.5f) {
        float berry = 0.78f +
            wave(t * 0.08 + branch * 1.7) * 0.2f;

        set_led(i, 0, 255, berry);
    } else {
        set_led(i, 36, 180, 0.85f);
    }
}

// --------------------------------------------------
// 27. Crystal Icicles
// --------------------------------------------------

static void animation_27(size_t i, float pos, double t) {
    int icicle = (int)floorf(pos / 12.0f);
    float local = mod_positive(pos, 12.0f);

    float length = 3.0f +
        wave(t * 0.045 + icicle * 0.83) * 2.4f;

    float brightness = 0.015f;

    if (local <= length) {
        float depth = 1.0f - local / length;

        brightness = 0.12f + depth * 0.42f;
        brightness += expf(-fabsf(local - length) * 2.4f) * 0.42f;
    }

    set_led(
        i,
        145.0f + wave(t * 0.025 + icicle) * 12.0f,
        65,
        brightness
    );
}

// --------------------------------------------------
// 28. Gift Boxes
// --------------------------------------------------

static void animation_28(size_t i, float pos, double t) {
    int gift = (int)floorf(pos / 12.0f);
    float local = mod_positive(pos, 12.0f);

    int color = (gift % 4 + 4) % 4;

    float hue = 0;

    switch (color) {
        case 0: hue = 0;   break;
        case 1: hue = 85;  break;
        case 2: hue = 155; break;
        default: hue = 205; break;
    }

    float shimmer = 0.88f +
        wave(t * 0.045 + gift * 0.7) * 0.1f;

    if (local < 0.7f || local > 11.3f) {
        set_led(i, 42, 210, 0.65f);
    } else if (fabsf(local - 6.0f) < 0.85f) {
        set_led(i, 42, 255, 1.0f);
    } else if (fabsf(local - 3.0f) < 0.65f ||
               fabsf(local - 9.0f) < 0.65f) {
        set_led(i, 45, 80, 1.0f);
    } else {
        set_led(i, hue, 240, shimmer);
    }
}

// --------------------------------------------------
// 29. Mini Christmas Trees
// --------------------------------------------------

static void animation_29(size_t i, float pos, double t) {
    int tree = (int)floorf(pos / 14.0f);
    float local = mod_positive(pos, 14.0f);

    if (local < 1.0f) {
        float star = 0.85f +
            wave(t * 0.1 + tree) * 0.15f;

        set_led(i, 42, 15, star);
        return;
    }

    if (local > 11.5f) {
        set_led(i, 22, 210, 0.35f);
        return;
    }

    int branch = (int)floorf(local);

    if ((branch + tree * 3) % 5 == 0) {
        switch ((branch + tree) % 3) {
            case 0: set_led(i, 0, 255, 1.0f);   break;
            case 1: set_led(i, 42, 255, 1.0f);  break;
            default: set_led(i, 155, 255, 1.0f); break;
        }
    } else {
        float brightness = 0.48f +
            wave(t * 0.035 + branch * 0.3f + tree) * 0.18f;

        set_led(i, 91, 255, brightness);
    }
}

// --------------------------------------------------
// 30. Golden Bells
// --------------------------------------------------

static void animation_30(size_t i, float pos, double t) {
    int bell = (int)floorf(pos / 9.0f);
    float local = mod_positive(pos, 9.0f);

    float phase = mod_positive(
        t * 0.12 + bell * 0.23,
        1.0f
    );

    float ring = expf(-phase * 6.0f);
    float shape = 1.0f - fabsf(local - 4.5f) / 4.5f;

    if (shape < 0.0f)
        shape = 0.0f;

    float brightness = (0.18f + ring * 0.82f) *
        (0.4f + shape * 0.6f);

    set_led(i, 36, 240, brightness);
}

// --------------------------------------------------
// 31. Stained Glass
// --------------------------------------------------

static void animation_31(size_t i, float pos, double t) {
    int panel = (int)floorf(pos / 4.0f);
    float local = mod_positive(pos, 4.0f);

    float hue;

    switch ((panel % 6 + 6) % 6) {
        case 0: hue = 0;   break;
        case 1: hue = 155; break;
        case 2: hue = 85;  break;
        case 3: hue = 42;  break;
        case 4: hue = 190; break;
        default: hue = 220; break;
    }

    float facet = local < 1.0f || local > 3.0f
        ? 0.55f
        : 1.0f;

    float brightness = facet *
        (0.55f + wave(t * 0.025 + panel * 0.31) * 0.2f);

    set_led(i, hue, 245, brightness);
}

// --------------------------------------------------
// 32. Poinsettia
// --------------------------------------------------

static void animation_32(size_t i, float pos, double t) {
    int flower = (int)floorf(pos / 12.0f);
    float local = mod_positive(pos, 12.0f);

    float pulse = 0.85f +
        wave(t * 0.045 + flower * 0.8f) * 0.15f;

    if (local < 1.5f || local > 10.5f) {
        set_led(i, 91, 255, 0.65f);
    } else if (local < 4.5f || local > 7.5f) {
        set_led(i, 0, 255, pulse);
    } else {
        set_led(i, 42, 200, 1.0f);
    }
}

// --------------------------------------------------
// 33. Glass Baubles
// --------------------------------------------------

static void animation_33(size_t i, float pos, double t) {
    int ball = (int)floorf(pos / 10.0f);
    float local = mod_positive(pos, 10.0f);

    float hue;

    switch ((ball % 4 + 4) % 4) {
        case 0: hue = 0;   break;
        case 1: hue = 42;  break;
        case 2: hue = 85;  break;
        default: hue = 155; break;
    }

    if (local < 1.0f || local > 9.0f) {
        set_led(i, 42, 220, 0.9f);
        return;
    }

    float sphere = 1.0f - fabsf(local - 5.0f) / 4.0f;

    float brightness = 0.25f + sphere * 0.7f;
    brightness *= 0.92f + wave(t * 0.025 + ball) * 0.08f;

    if (fabsf(local - 3.0f) < 0.55f) {
        set_led(i, 0, 0, 1.0f);
    } else {
        set_led(i, hue, 240, brightness);
    }
}

// --------------------------------------------------
// 34. Festive Lanterns
// --------------------------------------------------

static void animation_34(size_t i, float pos, double t) {
    int lantern = (int)floorf(pos / 12.0f);
    float local = mod_positive(pos, 12.0f);

    if (local < 1.5f || local > 10.5f) {
        set_led(i, 38, 255, 0.8f);
        return;
    }

    float center = 1.0f -
        fabsf(local - 6.0f) / 4.5f;

    float brightness = 0.35f + center * 0.45f;
    brightness += wave(t * 0.055 + lantern * 0.9f) * 0.15f;

    set_led(i, 34, 135, brightness);
}

// --------------------------------------------------
// 35. Christmas Village
// --------------------------------------------------

static void animation_35(size_t i, float pos, double t) {
    int house = (int)floorf(pos / 18.0f);
    float local = mod_positive(pos, 18.0f);

    float wallHue = (house % 2) ? 0.0f : 165.0f;

    if (local < 2.0f) {
        set_led(i, 0, 255, 0.22f);
    } else if ((local >= 3.5f && local < 5.5f) ||
               (local >= 12.0f && local < 14.0f)) {
        set_led(i, 0, 20, 0.85f);
    } else if (local >= 5.5f && local < 12.0f) {
        int window = (int)floorf(local);

        if (window == 7 || window == 10) {
            float light = 0.8f +
                wave(t * 0.045 + house + window) * 0.2f;

            set_led(i, 35, 100, light);
        } else {
            set_led(i, wallHue, 230, 0.65f);
        }
    } else {
        set_led(i, 155, 35, 0.3f);
    }
}

// --------------------------------------------------
// 36. Nutcracker Parade
// --------------------------------------------------

static void animation_36(size_t i, float pos, double t) {
    int soldier = (int)floorf(pos / 14.0f);
    float local = mod_positive(pos, 14.0f);

    float uniformHue = (soldier % 2) ? 165.0f : 0.0f;

    if (local < 2.0f) {
        set_led(i, uniformHue, 255, 0.9f);
    } else if (local < 4.0f) {
        set_led(i, 25, 80, 0.85f);
    } else if (local < 5.0f) {
        set_led(i, 0, 0, 0.75f);
    } else if (local < 10.0f) {
        set_led(i, uniformHue, 255, 0.8f);
    } else if (local < 12.0f) {
        set_led(i, 42, 255, 1.0f);
    } else {
        set_led(i, 20, 200, 0.25f);
    }
}

// --------------------------------------------------
// 37. Stocking Line
// --------------------------------------------------

static void animation_37(size_t i, float pos, double t) {
    int stocking = (int)floorf(pos / 12.0f);
    float local = mod_positive(pos, 12.0f);

    float hue = (stocking % 2) ? 85.0f : 0.0f;

    if (local < 1.7f) {
        set_led(i, 0, 0, 1.0f);
    } else if (local > 7.0f && local < 10.0f) {
        set_led(i, 42, 255, 0.95f);
    } else {
        float brightness = 0.75f +
            wave(t * 0.035 + stocking) * 0.2f;

        set_led(i, hue, 255, brightness);
    }
}

// --------------------------------------------------
// 38. Reindeer Parade
// --------------------------------------------------

static void animation_38(size_t i, float pos, double t) {
    int deer = (int)floorf(pos / 16.0f);
    float local = mod_positive(pos, 16.0f);

    if (local < 3.0f) {
        set_led(i, 32, 180, 0.95f);
    } else if (local < 5.0f) {
        set_led(i, 22, 220, 0.75f);
    } else if (local < 6.0f) {
        float nose = 0.8f +
            wave(t * 0.12 + deer) * 0.2f;

        set_led(i, 0, 255, nose);
    } else if (local < 12.0f) {
        set_led(i, 20, 210, 0.7f);
    } else {
        set_led(i, 22, 230, 0.28f);
    }
}

// --------------------------------------------------
// 39. Snowflake Lace
// --------------------------------------------------

static void animation_39(size_t i, float pos, double t) {
    float local = mod_positive(pos, 12.0f);

    int p = (int)floorf(local);

    int distance = p <= 5
        ? p
        : 11 - p;

    float brightness;

    if (distance == 0) {
        brightness = 1.0f;
    } else if (distance == 2 || distance == 4) {
        brightness = 0.85f;
    } else {
        brightness = 0.16f;
    }

    brightness *= 0.9f +
        wave(t * 0.025) * 0.1f;

    set_led(i, 155, 35, brightness);
}

// --------------------------------------------------
// 40. Firework Finale
// --------------------------------------------------

static void animation_40(size_t i, float pos, double t) {
    int shell = (int)floorf(pos / 16.0f);
    float local = mod_positive(pos, 16.0f);

    double q = t * 0.12 + shell * 0.29;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)shell * 92821u ^
        (uint32_t)slot * 68917u
    );

    float active = hash01(seed) > 0.42f;

    float center = 2.0f + hash01(seed + 1u) * 12.0f;
    float radius = phase * 8.0f;

    float distance = fabsf(fabsf(local - center) - radius);

    float burst = expf(-distance * 1.35f) *
        (1.0f - phase);

    float hue = hash01(seed + 2u) * 255.0f;

    float brightness = 0.015f +
        active * burst * 0.98f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 41. Velvet Bows
// --------------------------------------------------

static void animation_41(size_t i, float pos, double t) {
    int bow = (int)floorf(pos / 12.0f);
    float local = mod_positive(pos, 12.0f);

    float shine = 0.8f +
        wave(t * 0.035 + bow * 0.7f) * 0.2f;

    if ((local >= 2.0f && local < 4.5f) ||
        (local >= 7.5f && local < 10.0f)) {
        set_led(i, 0, 255, shine);
    } else if (local >= 4.5f && local < 7.5f) {
        set_led(i, 42, 255, 1.0f);
    } else {
        set_led(i, 0, 255, 0.5f);
    }
}

// --------------------------------------------------
// 42. Gumdrop Candies
// --------------------------------------------------

static void animation_42(size_t i, float pos, double t) {
    int candy = (int)floorf(pos / 6.0f);
    float local = mod_positive(pos, 6.0f);

    float hue;

    switch ((candy % 5 + 5) % 5) {
        case 0: hue = 0;   break;
        case 1: hue = 85;  break;
        case 2: hue = 35;  break;
        case 3: hue = 155; break;
        default: hue = 205; break;
    }

    float shape = 1.0f -
        fabsf(local - 3.0f) / 3.0f;

    float brightness = 0.3f + shape * 0.65f;
    brightness *= 0.92f +
        wave(t * 0.025 + candy) * 0.08f;

    if (fabsf(local - 2.0f) < 0.45f) {
        set_led(i, 0, 0, 1.0f);
    } else {
        set_led(i, hue, 230, brightness);
    }
}

// --------------------------------------------------
// 43. Christmas Express
// --------------------------------------------------

static void animation_43(size_t i, float pos, double t) {
    float movement = pos + (float)(t * 0.35);
    int train = (int)floorf(movement / 20.0f);
    float local = mod_positive(movement, 20.0f);

    if (local < 1.0f) {
        set_led(i, 42, 0, 1.0f);
    } else if (local < 4.0f) {
        set_led(i, 0, 255, 0.85f);
    } else if (local < 10.0f) {
        set_led(i, 0, 230, 0.7f);
    } else if (local < 12.0f) {
        set_led(i, 42, 255, 0.9f);
    } else if (local < 18.0f) {
        float window = (local < 14.0f || local > 16.0f)
            ? 0.95f
            : 0.45f;

        set_led(i, 85, 230, window);
    } else {
        float wheel = wave(t * 0.25 + train);
        set_led(i, 22, 220, 0.15f + wheel * 0.35f);
    }
}

// --------------------------------------------------
// 44. Gingerbread Men
// --------------------------------------------------

static void animation_44(size_t i, float pos, double t) {
    int cookie = (int)floorf(pos / 12.0f);
    float local = mod_positive(pos, 12.0f);

    if (local < 1.0f || local > 10.5f) {
        set_led(i, 30, 190, 0.4f);
    } else if (fabsf(local - 3.0f) < 0.5f ||
               fabsf(local - 8.0f) < 0.5f) {
        set_led(i, 0, 0, 1.0f);
    } else if (fabsf(local - 5.5f) < 0.7f) {
        set_led(i, (cookie % 2) ? 85 : 0, 255, 1.0f);
    } else if (local < 9.5f) {
        set_led(i, 25, 220, 0.8f);
    } else {
        set_led(i, 0, 0, 0.9f);
    }
}

// --------------------------------------------------
// 45. Ice Palace
// --------------------------------------------------

static void animation_45(size_t i, float pos, double t) {
    int tower = (int)floorf(pos / 16.0f);
    float local = mod_positive(pos, 16.0f);

    int point = (int)floorf(local);

    if (point % 4 == 0) {
        float crystal = 0.8f +
            wave(t * 0.035 + tower * 0.8f) * 0.2f;

        set_led(i, 150, 25, crystal);
    } else if (point == 5 || point == 11) {
        set_led(i, 42, 180, 1.0f);
    } else {
        set_led(i, 155, 80, 0.4f + (point % 3) * 0.15f);
    }
}

// --------------------------------------------------
// 46. Golden Tinsel
// --------------------------------------------------

static void animation_46(size_t i, float pos, double t) {
    int strand = (int)floorf(pos / 2.0f);

    uint32_t seed = hash32(
        (uint32_t)strand * 92821u +
        68917u
    );

    float reflection = 0.45f +
        hash01(seed) * 0.55f;

    float shimmer = 0.85f +
        wave(t * 0.055 + strand * 0.71f) * 0.15f;

    float brightness = reflection * shimmer;

    if (strand % 3 == 0) {
        set_led(i, 0, 0, brightness);
    } else {
        set_led(i, 38, 235, brightness);
    }
}

// --------------------------------------------------
// 47. Advent Candles
// --------------------------------------------------

static void animation_47(size_t i, float pos, double t) {
    int candle = (int)floorf(pos / 6.0f);
    float local = mod_positive(pos, 6.0f);

    float hue = (candle % 4 == 3) ? 235.0f : 190.0f;

    if (local < 4.5f) {
        set_led(i, hue, 220, 0.65f);
        return;
    }

    double q = t * 0.17 + candle * 2.31;
    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)candle * 73856093u ^
        (uint32_t)slot * 19349663u
    );

    float a = hash01(seed);
    float b = hash01(seed + 1u);
    float smooth = phase * phase * (3.0f - 2.0f * phase);

    float flame = a + (b - a) * smooth;

    set_led(
        i,
        25.0f + flame * 10.0f,
        180,
        0.65f + flame * 0.35f
    );
}

// --------------------------------------------------
// 48. Midnight Chimes
// --------------------------------------------------

static void animation_48(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 4.0f);

    float phase = mod_positive(
        t * 0.12 + group * 0.25,
        1.0f
    );

    float chime = expf(-phase * 5.0f);

    float hue;

    switch ((group % 4 + 4) % 4) {
        case 0: hue = 42;  break;
        case 1: hue = 155; break;
        case 2: hue = 0;   break;
        default: hue = 85; break;
    }

    float brightness = 0.08f + chime * 0.92f;

    set_led(i, hue, 240, brightness);
}

// --------------------------------------------------
// 49. Snow Globe
// --------------------------------------------------

static void animation_49(size_t i, float pos, double t) {
    int globe = (int)floorf(pos / 18.0f);
    float local = mod_positive(pos, 18.0f);

    if (local >= 15.0f) {
        set_led(i, 42, 240, 0.55f);
        return;
    }

    if (local < 2.0f || local > 13.0f) {
        set_led(i, 150, 70, 0.9f);
        return;
    }

    if (local >= 6.0f && local <= 9.0f) {
        set_led(i, 91, 255, 0.55f);
        return;
    }

    if (local == 4.0f || local == 11.0f) {
        set_led(i, 0, 0, 0.95f);
        return;
    }

    float glow = 0.18f +
        wave(t * 0.035 + globe * 0.6f) * 0.12f;

    set_led(i, 155, 90, glow);
}

// --------------------------------------------------
// 50. Warm White Classic
// --------------------------------------------------

static void animation_50(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 2.2f);

    uint32_t seed = hash32((uint32_t)bulb * 73856093u);
    float variation = hash01(seed);
    float shimmer = wave(t * 0.025 + bulb * 0.21f);

    float brightness = 0.72f +
        variation * 0.10f +
        shimmer * 0.06f;

    set_led(i, 22.0f + variation * 5.0f, 65, brightness);
}

// --------------------------------------------------
// 51. Cool White Pearl
// --------------------------------------------------

static void animation_51(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 1.7f);

    uint32_t seed = hash32((uint32_t)bulb * 19349663u);

    float variation = hash01(seed);
    float shimmer = wave(t * 0.035 + bulb * 0.31f);

    float brightness = 0.67f +
        variation * 0.12f +
        shimmer * 0.08f;

    set_led(i, 155, 22, brightness);
}

// --------------------------------------------------
// 52. RGBW Holiday
// --------------------------------------------------

static void animation_52(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 9.0f);
    float local = mod_positive(pos, 9.0f);

    if (local < 1.15f || local > 7.85f) {
        float hue;

        switch ((group % 4 + 4) % 4) {
            case 0: hue = 0;   break;
            case 1: hue = 85;  break;
            case 2: hue = 155; break;
            default: hue = 42; break;
        }

        float brightness = 0.72f +
            wave(t * 0.045 + group * 0.7f) * 0.25f;

        set_led(i, hue, 255, brightness);
    } else {
        float brightness = 0.72f +
            wave(t * 0.025 + group * 0.5f) * 0.05f;

        set_led(i, 28, 55, brightness);
    }
}

// --------------------------------------------------
// 53. Holiday Plaid
// --------------------------------------------------

static void animation_53(size_t i, float pos, double t) {
    int cell = (int)floorf(pos / 3.2f);
    int band = (int)floorf(pos / 12.8f);

    float local = mod_positive(pos, 12.8f);

    float pulse = 0.78f +
        wave(t * 0.025 + cell * 0.4f) * 0.12f;

    if (local < 0.42f ||
        (cell % 4 == 0 && local > 6.0f && local < 6.45f)) {

        set_led(i, 42, 230, 0.9f);
        return;
    }

    int color = (cell + band) % 4;

    switch (color) {
        case 0:
        case 2:
            set_led(i, 0, 245, pulse);
            break;

        default:
            set_led(i, 88, 245, pulse);
            break;
    }
}

// --------------------------------------------------
// 54. Sparkling Beams
// --------------------------------------------------

static void animation_54(size_t i, float pos, double t) {
    const float period = 20.0f;

    float local = mod_positive(pos, period);

    float headA = mod_positive(t * 0.45, period);
    float headB = mod_positive(period - t * 0.31, period);

    float da = fabsf(local - headA);
    float db = fabsf(local - headB);

    if (da > period * 0.5f)
        da = period - da;

    if (db > period * 0.5f)
        db = period - db;

    float beamA = expf(-da * da * 0.9f);
    float beamB = expf(-db * db * 0.9f);

    float beam = fmaxf(beamA, beamB);

    float brightness = 0.14f + beam * 0.82f;
    float saturation = 220.0f - beam * 190.0f;

    set_led(i, 38, saturation, brightness);
}

// --------------------------------------------------
// 55. Spring Pastel Gradient
// --------------------------------------------------

static void animation_55(size_t i, float pos, double t) {
    static const float palette[] = {
        95, 125, 155, 185, 215, 245, 280
    };

    double q = mod_positive(
        pos * 0.035f + t * 0.006,
        6.0f
    );

    int index = (int)floor(q);
    float fraction = (float)(q - index);

    float hue = palette[index] +
        (palette[index + 1] - palette[index]) * fraction;

    float brightness = 0.76f +
        wave(t * 0.02 + pos * 0.01f) * 0.06f;

    set_led(i, hue, 115, brightness);
}

// --------------------------------------------------
// 56. Level Increase Flash
// --------------------------------------------------

static void animation_56(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 5.0f);

    float phase = mod_positive(
        t * 0.14 + group * 0.11f,
        1.0f
    );

    int level = (int)floorf(phase * 5.0f);

    float brightness = 0.16f + level * 0.18f;

    if (phase > 0.92f) {
        brightness *= 1.0f - (phase - 0.92f) * 10.0f;
    }

    float hue = (group % 2) ? 0.0f : 42.0f;

    set_led(i, hue, 245, brightness);
}

// --------------------------------------------------
// 57. Waterfall Cascade
// --------------------------------------------------

static void animation_57(size_t i, float pos, double t) {
    int lane = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    float head = mod_positive(
        t * 0.48 + lane * 1.37,
        5.0f
    );

    float distance = local - head;

    float front = expf(-fabsf(distance) * 1.5f);

    float tail = local < head
        ? expf(-(head - local) * 0.55f)
        : 0.0f;

    float brightness = 0.035f +
        front * 0.67f +
        tail * 0.23f;

    float hue = (lane % 2) ? 155.0f : 170.0f;

    set_led(i, hue, 90, brightness);
}

// --------------------------------------------------
// 58. Glow Mosaic
// --------------------------------------------------

static void animation_58(size_t i, float pos, double t) {
    static const float palette[] = {
        0, 34, 85, 145, 170, 205, 235
    };

    int group = (int)floorf(pos / 2.0f);

    uint32_t seed = hash32(
        (uint32_t)group * 92821u
    );

    int color = (int)(seed % 7u);

    float brightness = 0.48f +
        wave(t * 0.022 + group * 0.41f) * 0.12f;

    set_led(i, palette[color], 225, brightness);
}

// --------------------------------------------------
// 59. White Snow
// --------------------------------------------------

static void animation_59(size_t i, float pos, double t) {
    int cluster = (int)floorf(pos / 1.8f);

    uint32_t seed = hash32(
        (uint32_t)cluster * 1234567u
    );

    float random = hash01(seed);

    float brightness = 0.20f +
        random * 0.30f +
        wave(t * 0.025 + cluster * 0.48f) * 0.18f;

    float saturation = 18.0f;

    if (random > 0.82f) {
        brightness += 0.20f;
        saturation = 5.0f;
    }

    set_led(i, 155, saturation, brightness);
}

// --------------------------------------------------
// 60. Updown
// --------------------------------------------------

static void animation_60(size_t i, float pos, double t) {
    float length = (float)currentConfig.led_count *
        get_scale();

    if (length <= 0.0f)
        return;

    float position = pos / length;

    if (position > 1.0f)
        position = 1.0f;

    float hue = 170.0f + position * 86.0f;

    float brightness = 0.76f +
        wave(t * 0.03 + position * PI2) * 0.08f;

    set_led(i, hue, 225, brightness);
}

// --------------------------------------------------
// 61. Winter Tricolor
// --------------------------------------------------

static void animation_61(size_t i, float pos, double t) {
    int band = (int)floorf(pos / 4.0f);

    float hue;
    float saturation;

    switch ((band % 3 + 3) % 3) {
        case 0:
            hue = 170;
            saturation = 245;
            break;

        case 1:
            hue = 0;
            saturation = 0;
            break;

        default:
            hue = 0;
            saturation = 245;
            break;
    }

    float brightness = 0.72f +
        wave(t * 0.025 + band * 0.3f) * 0.10f;

    set_led(i, hue, saturation, brightness);
}

// --------------------------------------------------
// 62. RGBW Split
// --------------------------------------------------

static void animation_62(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 12.0f);
    float local = mod_positive(pos, 12.0f);

    float brightness = 0.66f +
        wave(t * 0.025 + group * 0.77f) * 0.14f;

    if (local < 6.0f) {
        set_led(i, 28, 45, brightness);
        return;
    }

    float hue;

    switch ((group % 4 + 4) % 4) {
        case 0: hue = 0;   break;
        case 1: hue = 85;  break;
        case 2: hue = 155; break;
        default: hue = 205; break;
    }

    set_led(i, hue, 245, brightness);
}

// --------------------------------------------------
// 63. Pastel Mosaic
// --------------------------------------------------

static void animation_63(size_t i, float pos, double t) {
    static const float palette[] = {
        130, 155, 180, 205, 225, 245, 12
    };

    int group = (int)floorf(pos / 2.8f);

    uint32_t seed = hash32(
        (uint32_t)group * 73856093u
    );

    int color = (int)(seed % 7u);

    float brightness = 0.68f +
        wave(t * 0.03 + group * 0.53f) * 0.09f;

    set_led(i, palette[color], 105, brightness);
}

// --------------------------------------------------
// 64. Ruby Velvet
// --------------------------------------------------

static void animation_64(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 9.0f);
    float local = mod_positive(pos, 9.0f);

    float glow = wave(t * 0.025 + group * 0.7f);

    if (local < 0.65f || local > 8.35f) {
        set_led(i, 36, 210, 0.92f);
    } else {
        float brightness = 0.55f + glow * 0.14f;

        set_led(i, 0, 245, brightness);
    }
}

// --------------------------------------------------
// 65. Emerald Champagne
// --------------------------------------------------

static void animation_65(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 10.0f);
    float local = mod_positive(pos, 10.0f);

    float pulse = 0.80f +
        wave(t * 0.035 + group * 0.65f) * 0.15f;

    if (local < 0.9f || local > 9.1f) {
        set_led(i, 36, 180, 0.95f);
    } else if (local > 4.0f && local < 5.0f) {
        set_led(i, 42, 20, 1.0f);
    } else {
        set_led(i, 88, 245, pulse);
    }
}

// --------------------------------------------------
// 66. Sapphire Silver
// --------------------------------------------------

static void animation_66(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 10.0f);
    float local = mod_positive(pos, 10.0f);

    float pulse = 0.72f +
        wave(t * 0.025 + group * 0.8f) * 0.12f;

    if (local < 1.0f || local > 9.0f) {
        set_led(i, 155, 18, 0.95f);
    } else if (local > 4.5f && local < 5.5f) {
        set_led(i, 155, 0, 1.0f);
    } else {
        set_led(i, 170, 245, pulse);
    }
}

// --------------------------------------------------
// 67. Rose Champagne
// --------------------------------------------------

static void animation_67(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 8.0f);
    float local = mod_positive(pos, 8.0f);

    float pulse = 0.75f +
        wave(t * 0.025 + group * 0.4f) * 0.12f;

    if (local < 4.0f) {
        set_led(i, 245, 155, pulse);
    } else {
        set_led(i, 30, 115, pulse);
    }
}

// --------------------------------------------------
// 68. Violet Ice
// --------------------------------------------------

static void animation_68(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 8.0f);
    float local = mod_positive(pos, 8.0f);

    float pulse = 0.65f +
        wave(t * 0.035 + group * 0.55f) * 0.16f;

    if (local < 1.0f || local > 7.0f) {
        set_led(i, 155, 15, 0.95f);
    } else if (local > 3.5f && local < 4.5f) {
        set_led(i, 185, 25, 1.0f);
    } else {
        set_led(i, 215, 205, pulse);
    }
}

// --------------------------------------------------
// 69. Pearl Garland
// --------------------------------------------------

static void animation_69(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 7.0f);
    float local = mod_positive(pos, 7.0f);

    float distance = fabsf(local - 3.5f);

    float pearl = 1.0f -
        distance / 3.5f;

    float brightness = 0.28f +
        powf(pearl, 4.0f) * 0.68f;

    brightness *= 0.92f +
        wave(t * 0.025 + group * 0.7f) * 0.08f;

    if (pearl > 0.78f) {
        set_led(i, 155, 12, brightness);
    } else {
        set_led(i, 34, 155, brightness);
    }
}

// --------------------------------------------------
// 70. Color Carousel
// --------------------------------------------------

static void animation_70(size_t i, float pos, double t) {
    static const float palette[] = {
        0, 42, 85, 145, 170, 205, 235
    };

    int block = (int)floorf(pos / 4.5f);
    int advance = (int)floor(t * 0.004);

    int color = (block + advance) % 7;

    float brightness = 0.70f +
        wave(t * 0.02 + block * 0.3f) * 0.08f;

    set_led(i, palette[color], 235, brightness);
}

// --------------------------------------------------
// 71. Dual White Weave
// --------------------------------------------------

static void animation_71(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 3.0f);

    float phase = wave(
        t * 0.035 + group * 0.75f
    );

    float brightness = 0.66f + phase * 0.18f;

    if ((group % 2) == 0) {
        set_led(i, 27, 55, brightness);
    } else {
        set_led(i, 155, 22, brightness);
    }
}

// --------------------------------------------------
// 72. Warm Color Crossfade
// --------------------------------------------------

static void animation_72(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 6.0f);

    float phase = wave(
        t * 0.03 + group * 0.67f
    );

    float colorHue;

    switch ((group % 4 + 4) % 4) {
        case 0: colorHue = 0;   break;
        case 1: colorHue = 85;  break;
        case 2: colorHue = 155; break;
        default: colorHue = 205; break;
    }

    float hue = 28.0f +
        (colorHue - 28.0f) * phase;

    float saturation = 45.0f +
        210.0f * phase;

    float brightness = 0.55f +
        phase * 0.28f;

    set_led(i, hue, saturation, brightness);
}

// --------------------------------------------------
// 73. Seasonal Palette Shift
// --------------------------------------------------

static void animation_73(size_t i, float pos, double t) {
    static const float palettes[4][4] = {
        {  0,  36,   0,  42 },
        { 85,  42,  95,  36 },
        {170, 155, 195, 180 },
        {235, 250, 220,  30 }
    };

    int group = (int)floorf(pos / 4.0f);
    int cell = group % 4;

    double stage = mod_positive(t * 0.003, 4.0f);

    int from = (int)floor(stage);
    int to = (from + 1) % 4;

    float mix = (float)(stage - from);

    float hueA = palettes[from][cell];
    float hueB = palettes[to][cell];

    float delta = hueB - hueA;

    if (delta > 128.0f)
        delta -= 256.0f;

    if (delta < -128.0f)
        delta += 256.0f;

    float hue = hueA + delta * mix;

    float brightness = 0.72f +
        wave(t * 0.02 + group * 0.3f) * 0.08f;

    set_led(i, hue, 225, brightness);
}

// --------------------------------------------------
// 74. Factory Combination
// --------------------------------------------------

static void animation_74(size_t i, float pos, double t) {
    int stage = (int)floorf(
        mod_positive(t * 0.006, 8.0f)
    );

    switch (stage) {
        case 0: animation_53(i, pos, t); break;
        case 1: animation_54(i, pos, t); break;
        case 2: animation_55(i, pos, t); break;
        case 3: animation_57(i, pos, t); break;
        case 4: animation_58(i, pos, t); break;
        case 5: animation_59(i, pos, t); break;
        case 6: animation_60(i, pos, t); break;
        default: animation_73(i, pos, t); break;
    }
}

// --------------------------------------------------
// 75. Classic Red Green
// --------------------------------------------------

static void animation_75(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 4.0f);
    float local = mod_positive(pos, 4.0f);

    float hue = (bulb % 2) ? 85.0f : 0.0f;

    if (local > 0.45f) {
        set_led(i, hue, 255, 0.0f);
        return;
    }

    float brightness = 0.76f +
        wave(t * 0.035 + bulb * 0.48f) * 0.16f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 76. Vintage Amber
// --------------------------------------------------

static void animation_76(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    if (local > 0.45f) {
        set_led(i, 28, 230, 0.0f);
        return;
    }

    double q = t * 0.12 + bulb * 0.37;
    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)bulb * 73856093u ^
        (uint32_t)slot * 19349663u
    );

    float a = hash01(seed);
    float b = hash01(seed + 1u);

    float smooth = phase * phase * (3.0f - 2.0f * phase);

    float flicker = a + (b - a) * smooth;

    float brightness = 0.54f + flicker * 0.38f;

    set_led(i, 28, 230, brightness);
}

// --------------------------------------------------
// 77. Ruby Afterglow
// --------------------------------------------------

static void animation_77(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 4.0f);
    float local = mod_positive(pos, 4.0f);

    if (local > 0.45f) {
        set_led(i, 0, 255, 0.012f);
        return;
    }

    float pulse = wave(t * 0.045 + bulb * 0.73f);

    float brightness = 0.12f + pulse * 0.78f;

    set_led(i, 0, 255, brightness);
}

// --------------------------------------------------
// 78. Evergreen Twinkle
// --------------------------------------------------

static void animation_78(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    if (local > 0.45f) {
        set_led(i, 85, 255, 0.0f);
        return;
    }

    double q = t * 0.075 + bulb * 0.13;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)bulb * 92821u ^
        (uint32_t)slot * 68917u
    );

    float event = hash01(seed) > 0.55f;

    float sparkle = powf(sinf(PI * phase), 3.0f);

    float brightness = 0.035f +
        event * sparkle * 0.92f;

    set_led(i, 85, 255, brightness);
}

// --------------------------------------------------
// 79. Sapphire Alternating
// --------------------------------------------------

static void animation_79(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 4.0f);
    float local = mod_positive(pos, 4.0f);

    float hue = (bulb % 2) ? 205.0f : 170.0f;

    if (local > 0.45f) {
        set_led(i, hue, 245, 0.018f);
        return;
    }

    float brightness = 0.22f +
        wave(t * 0.04 + bulb * 0.61f) * 0.70f;

    set_led(i, hue, 245, brightness);
}

// --------------------------------------------------
// 80. Red Green Wave Chase
// --------------------------------------------------

static void animation_80(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 4.0f);
    float local = mod_positive(pos, 4.0f);

    float hue = (bulb % 2) ? 85.0f : 0.0f;

    float brightness = 0.02f;

    float phase = wave(t * 0.10 - bulb * 0.28f);

    brightness += powf(phase, 3.0f) * 0.92f;

    if (local > 0.45f)
        brightness *= 0.08f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 81. Golden Cascade
// --------------------------------------------------

static void animation_81(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    float phase = mod_positive(
        t * 0.075 - bulb * 0.14f,
        2.0f
    );

    float brightness = 0.025f +
        expf(-phase * 2.7f) * 0.91f;

    if (local > 0.45f)
        brightness *= 0.06f;

    set_led(i, 38, 235, brightness);
}

// --------------------------------------------------
// 82. Paired Ruby Emerald
// --------------------------------------------------

static void animation_82(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 6.0f);
    float local = mod_positive(pos, 6.0f);

    float hue;

    if (local < 0.45f) {
        hue = 0.0f;
    } else if (fabsf(local - 3.0f) < 0.45f) {
        hue = 85.0f;
    } else {
        set_led(i, 0, 255, 0.0f);
        return;
    }

    float phase = wave(t * 0.045 + group * 0.65f);

    float brightness = 0.12f + phase * 0.83f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 83. Candy Cane Dots
// --------------------------------------------------

static void animation_83(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 4.0f);
    float local = mod_positive(pos, 4.0f);

    float hue = (bulb % 2) ? 0.0f : 85.0f;

    double q = t * 0.09 + bulb * 0.23f;
    float phase = mod_positive(q, 1.0f);

    float brightness = phase < 0.35f
        ? 0.92f
        : 0.035f;

    if (local > 0.45f)
        brightness = 0.0f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 84. Champagne Glow
// --------------------------------------------------

static void animation_84(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 6.0f);
    float local = mod_positive(pos, 6.0f);

    float brightness = 0.20f +
        wave(t * 0.035 + bulb * 0.53f) * 0.58f;

    if (local > 0.45f)
        brightness = 0.008f;

    set_led(i, 32, 185, brightness);
}

// --------------------------------------------------
// 85. Teal Running Lights
// --------------------------------------------------

static void animation_85(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    float phase = mod_positive(
        t * 0.13 - bulb * 0.16f,
        1.0f
    );

    float brightness = 0.015f +
        expf(-phase * 5.0f) * 0.90f;

    if (local > 0.45f)
        brightness *= 0.05f;

    set_led(i, 155, 255, brightness);
}

// --------------------------------------------------
// 86. Violet Blue Pair
// --------------------------------------------------

static void animation_86(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 4.0f);
    float local = mod_positive(pos, 4.0f);

    float hue = (bulb % 2) ? 215.0f : 185.0f;

    float brightness = 0.08f +
        wave(t * 0.035 + bulb * 0.52f) * 0.72f;

    if (local > 0.45f)
        brightness *= 0.06f;

    set_led(i, hue, 245, brightness);
}

// --------------------------------------------------
// 87. Ruby Cluster Twinkle
// --------------------------------------------------

static void animation_87(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 6.0f);
    float local = mod_positive(pos, 6.0f);

    if (local > 0.45f &&
        fabsf(local - 2.0f) > 0.45f) {
        set_led(i, 0, 255, 0.0f);
        return;
    }

    int bulb = group * 2 +
        (local > 1.0f ? 1 : 0);

    double q = t * 0.08 + bulb * 0.19;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)bulb * 1234567u ^
        (uint32_t)slot * 7654321u
    );

    float event = hash01(seed) > 0.48f;

    float sparkle = powf(sinf(PI * phase), 4.0f);

    float brightness = 0.035f +
        event * sparkle * 0.92f;

    set_led(i, 0, 255, brightness);
}

// --------------------------------------------------
// 88. Green Breathing Bulbs
// --------------------------------------------------

static void animation_88(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 4.0f);
    float local = mod_positive(pos, 4.0f);

    float brightness = 0.12f +
        wave(t * 0.035 + bulb * 0.31f) * 0.72f;

    if (local > 0.45f)
        brightness *= 0.025f;

    set_led(i, 85, 255, brightness);
}

// --------------------------------------------------
// 89. Ruby Gold Sparkle
// --------------------------------------------------

static void animation_89(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    float hue = (bulb % 2) ? 0.0f : 38.0f;

    double q = t * 0.055 + bulb * 0.17;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)bulb * 92821u ^
        (uint32_t)slot * 68917u
    );

    float event = hash01(seed) > 0.65f;

    float sparkle = powf(sinf(PI * phase), 3.0f);

    float brightness = 0.48f +
        event * sparkle * 0.48f;

    if (local > 0.45f)
        brightness *= 0.025f;

    set_led(i, hue, 245, brightness);
}

// --------------------------------------------------
// 90. Emerald Cascade
// --------------------------------------------------

static void animation_90(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    float phase = mod_positive(
        t * 0.10 - bulb * 0.16f,
        3.0f
    );

    float brightness = 0.035f +
        expf(-phase * 1.75f) * 0.80f;

    if (local > 0.45f)
        brightness *= 0.04f;

    set_led(i, 85, 255, brightness);
}

// --------------------------------------------------
// 91. Ruby Slow Pulse
// --------------------------------------------------

static void animation_91(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    float phase = wave(
        t * 0.025 + bulb * 0.38f
    );

    float brightness = 0.09f +
        powf(phase, 2.0f) * 0.83f;

    if (local > 0.45f)
        brightness = 0.006f;

    set_led(i, 0, 255, brightness);
}

// --------------------------------------------------
// 92. Blue Firefly
// --------------------------------------------------

static void animation_92(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 6.0f);
    float local = mod_positive(pos, 6.0f);

    if (local > 0.45f) {
        set_led(i, 170, 255, 0.006f);
        return;
    }

    double q = t * 0.065 + bulb * 0.21;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)bulb * 73856093u ^
        (uint32_t)slot * 19349663u
    );

    float event = hash01(seed) > 0.68f;

    float flash = powf(sinf(PI * phase), 5.0f);

    float brightness = 0.025f +
        event * flash * 0.90f;

    set_led(i, 170, 255, brightness);
}

// --------------------------------------------------
// 93. Double Flash
// --------------------------------------------------

static void animation_93(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    float hue = (bulb % 2) ? 85.0f : 0.0f;

    float phase = mod_positive(
        t * 0.115 + bulb * 0.18f,
        1.0f
    );

    float brightness = 0.035f;

    if (phase < 0.12f ||
        (phase > 0.25f && phase < 0.37f)) {
        brightness = 0.95f;
    }

    if (local > 0.45f)
        brightness = 0.0f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 94. Amber Emerald Pair
// --------------------------------------------------

static void animation_94(size_t i, float pos, double t) {
    int group = (int)floorf(pos / 7.0f);
    float local = mod_positive(pos, 7.0f);

    float hue;

    if (local < 0.45f) {
        hue = 38.0f;
    } else if (fabsf(local - 3.0f) < 0.45f) {
        hue = 85.0f;
    } else {
        set_led(i, 38, 225, 0.0f);
        return;
    }

    float phase = wave(
        t * 0.055 + group * 0.74f
    );

    float brightness = 0.15f +
        powf(phase, 3.0f) * 0.78f;

    set_led(i, hue, 245, brightness);
}

// --------------------------------------------------
// 95. Ruby Train
// --------------------------------------------------

static void animation_95(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 4.0f);
    float local = mod_positive(pos, 4.0f);

    float phase = mod_positive(
        t * 0.075 - bulb * 0.11f,
        2.5f
    );

    float brightness = 0.025f +
        expf(-phase * 2.1f) * 0.90f;

    if (local > 0.45f)
        brightness *= 0.015f;

    set_led(i, 0, 255, brightness);
}

// --------------------------------------------------
// 96. Green Ruby Twinkle
// --------------------------------------------------

static void animation_96(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    float hue = (bulb % 2) ? 85.0f : 0.0f;

    if (local > 0.45f) {
        set_led(i, hue, 255, 0.008f);
        return;
    }

    double q = t * 0.06 + bulb * 0.15;

    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)bulb * 92821u ^
        (uint32_t)slot * 68917u
    );

    float event = hash01(seed) > 0.52f;

    float flash = powf(sinf(PI * phase), 4.0f);

    float brightness = 0.14f +
        event * flash * 0.78f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 97. Magenta Jewel
// --------------------------------------------------

static void animation_97(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 6.0f);
    float local = mod_positive(pos, 6.0f);

    float pulse = wave(
        t * 0.045 + bulb * 0.47f
    );

    float brightness = 0.08f +
        pulse * 0.80f;

    if (local > 0.45f)
        brightness *= 0.035f;

    set_led(i, 220, 245, brightness);
}

// --------------------------------------------------
// 98. Ruby Sapphire Alternation
// --------------------------------------------------

static void animation_98(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 4.0f);
    float local = mod_positive(pos, 4.0f);

    float hue = (bulb % 2) ? 170.0f : 0.0f;

    float phase = wave(
        t * 0.04 + bulb * 0.62f
    );

    float brightness = 0.16f +
        phase * 0.76f;

    if (local > 0.45f)
        brightness *= 0.025f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 99. Classic Two Color Fade
// --------------------------------------------------

static void animation_99(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 5.0f);
    float local = mod_positive(pos, 5.0f);

    float hue = (bulb % 2) ? 85.0f : 0.0f;

    float phase = wave(
        t * 0.022 + bulb * 0.57f
    );

    float brightness = 0.045f +
        powf(phase, 1.5f) * 0.88f;

    if (local > 0.45f)
        brightness = 0.0f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 100. Dual Holiday Shift
// --------------------------------------------------

static void animation_100(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(5.0f / unit) * unit;
    float offset = unit * 0.35f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA = (bulb % 2) ? 85.0f : 0.0f;
    float hueB = (bulb % 2) ? 170.0f : 85.0f;

    float phase = mod_positive(t * 0.035 + bulb * 0.17f, 1.0f);
    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.58f +
        wave(t * 0.045 + bulb * 0.43f) * 0.32f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.0f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 101. Three Color Families
// --------------------------------------------------

static void animation_101(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(6.0f / unit) * unit;
    float offset = unit * 1.15f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 3) {
        case 0: hueA = 0;   hueB = 42;  break;
        case 1: hueA = 42;  hueB = 170; break;
        default: hueA = 85; hueB = 210; break;
    }

    float phase = mod_positive(t * 0.026 + bulb * 0.21f, 1.0f);
    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.48f +
        wave(t * 0.038 + bulb * 0.57f) * 0.42f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.0f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 102. Jewel Duet
// --------------------------------------------------

static void animation_102(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(5.5f / unit) * unit;
    float offset = unit * 0.72f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 4) {
        case 0: hueA = 0;   hueB = 42;  break;
        case 1: hueA = 85;  hueB = 128; break;
        case 2: hueA = 170; hueB = 210; break;
        default: hueA = 220; hueB = 30; break;
    }

    float phase = mod_positive(t * 0.045 + bulb * 0.13f, 1.0f);
    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.32f +
        wave(t * 0.055 + bulb * 0.31f) * 0.59f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 240, 0.008f);
        return;
    }

    set_led(i, hue, 250, brightness);
}

// --------------------------------------------------
// 103. Triple Jewel Cycle
// --------------------------------------------------

static void animation_103(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(6.5f / unit) * unit;
    float offset = unit * 1.35f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float palette[3];

    switch (bulb % 3) {
        case 0:
            palette[0] = 0;
            palette[1] = 42;
            palette[2] = 85;
            break;

        case 1:
            palette[0] = 155;
            palette[1] = 170;
            palette[2] = 210;
            break;

        default:
            palette[0] = 220;
            palette[1] = 245;
            palette[2] = 30;
            break;
    }

    int color = (int)floorf(
        mod_positive(t * 0.027 + bulb * 0.09f, 3.0f)
    );

    float brightness = 0.55f +
        wave(t * 0.04 + bulb * 0.37f) * 0.35f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, palette[color], 255, 0.0f);
        return;
    }

    set_led(i, palette[color], 255, brightness);
}

// --------------------------------------------------
// 104. Ruby Sapphire Breathing
// --------------------------------------------------

static void animation_104(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(4.8f / unit) * unit;
    float offset = unit * 0.55f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA = (bulb % 2) ? 170.0f : 0.0f;
    float hueB = (bulb % 2) ? 210.0f : 42.0f;

    float phase = mod_positive(t * 0.022 + bulb * 0.28f, 1.0f);
    float hue = phase < 0.5f ? hueA : hueB;

    float breathing = wave(t * 0.045 + bulb * 0.63f);
    float brightness = 0.10f + powf(breathing, 2.0f) * 0.85f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.006f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 105. Paired Color Switch
// --------------------------------------------------

static void animation_105(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(7.0f / unit) * unit;
    float offset = unit * 1.7f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);
    int pair = bulb / 2;

    float hueA;
    float hueB;

    switch (pair % 3) {
        case 0: hueA = 0;   hueB = 85;  break;
        case 1: hueA = 170; hueB = 205; break;
        default: hueA = 38; hueB = 210; break;
    }

    float phase = mod_positive(
        t * 0.035 + pair * 0.19f + (bulb % 2) * 0.5f,
        1.0f
    );

    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.54f +
        wave(t * 0.04 + bulb * 0.42f) * 0.37f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.0f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 106. Random Jewel Twinkle
// --------------------------------------------------

static void animation_106(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(5.8f / unit) * unit;
    float offset = unit * 0.85f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 4) {
        case 0: hueA = 0;   hueB = 42;  break;
        case 1: hueA = 85;  hueB = 155; break;
        case 2: hueA = 170; hueB = 210; break;
        default: hueA = 220; hueB = 30; break;
    }

    double q = t * 0.075 + bulb * 0.17;
    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)bulb * 73856093u ^
        (uint32_t)slot * 19349663u
    );

    float hue = hash01(seed + 1u) < 0.5f ? hueA : hueB;
    float event = hash01(seed) > 0.48f;
    float sparkle = powf(sinf(PI * phase), 4.0f);

    float brightness = 0.025f + event * sparkle * 0.91f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.004f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 107. Christmas Color Groups
// --------------------------------------------------

static void animation_107(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(6.2f / unit) * unit;
    float offset = unit * 1.25f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 3) {
        case 0: hueA = 38; hueB = 0;   break;
        case 1: hueA = 170; hueB = 155; break;
        default: hueA = 85; hueB = 42; break;
    }

    float phase = mod_positive(t * 0.019 + bulb * 0.31f, 1.0f);
    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.38f +
        wave(t * 0.035 + bulb * 0.48f) * 0.52f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 245, 0.012f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 108. Triple Palette Parade
// --------------------------------------------------

static void animation_108(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(7.5f / unit) * unit;
    float offset = unit * 0.65f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float palette[3];

    switch (bulb % 4) {
        case 0:
            palette[0] = 0;
            palette[1] = 42;
            palette[2] = 85;
            break;

        case 1:
            palette[0] = 155;
            palette[1] = 170;
            palette[2] = 210;
            break;

        case 2:
            palette[0] = 220;
            palette[1] = 245;
            palette[2] = 30;
            break;

        default:
            palette[0] = 85;
            palette[1] = 128;
            palette[2] = 170;
            break;
    }

    int color = (int)floorf(
        mod_positive(t * 0.018 + bulb * 0.13f, 3.0f)
    );

    float brightness = 0.44f +
        wave(t * 0.047 + bulb * 0.51f) * 0.48f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, palette[color], 255, 0.0f);
        return;
    }

    set_led(i, palette[color], 255, brightness);
}

// --------------------------------------------------
// 109. Slow Two Tone
// --------------------------------------------------

static void animation_109(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(5.2f / unit) * unit;
    float offset = unit * 1.45f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 3) {
        case 0: hueA = 0;   hueB = 85;  break;
        case 1: hueA = 170; hueB = 210; break;
        default: hueA = 38; hueB = 155; break;
    }

    float phase = mod_positive(t * 0.012 + bulb * 0.23f, 1.0f);
    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.18f +
        wave(t * 0.026 + bulb * 0.41f) * 0.75f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.0f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 110. Two Tone Moving Pulse
// --------------------------------------------------

static void animation_110(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(6.8f / unit) * unit;
    float offset = unit * 0.4f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 4) {
        case 0: hueA = 0;   hueB = 42;  break;
        case 1: hueA = 85;  hueB = 128; break;
        case 2: hueA = 170; hueB = 210; break;
        default: hueA = 220; hueB = 245; break;
    }

    float phase = wave(t * 0.05 - bulb * 0.22f);
    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.12f +
        powf(phase, 1.6f) * 0.84f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.008f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 111. Three Jewel Spark
// --------------------------------------------------

static void animation_111(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(5.6f / unit) * unit;
    float offset = unit * 1.8f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float palette[3];

    switch (bulb % 4) {
        case 0:
            palette[0] = 0;
            palette[1] = 42;
            palette[2] = 85;
            break;

        case 1:
            palette[0] = 170;
            palette[1] = 155;
            palette[2] = 210;
            break;

        case 2:
            palette[0] = 220;
            palette[1] = 245;
            palette[2] = 30;
            break;

        default:
            palette[0] = 85;
            palette[1] = 128;
            palette[2] = 0;
            break;
    }

    double q = t * 0.035 + bulb * 0.19;
    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)bulb * 92821u ^
        (uint32_t)slot * 68917u
    );

    int color = (int)(seed % 3u);
    float sparkle = powf(sinf(PI * phase), 2.0f);

    float brightness = 0.30f + sparkle * 0.62f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, palette[color], 255, 0.005f);
        return;
    }

    set_led(i, palette[color], 255, brightness);
}

// --------------------------------------------------
// 112. Double Color Flash
// --------------------------------------------------

static void animation_112(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(7.2f / unit) * unit;
    float offset = unit * 0.95f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 3) {
        case 0: hueA = 0;   hueB = 42;  break;
        case 1: hueA = 155; hueB = 170; break;
        default: hueA = 85; hueB = 128; break;
    }

    float phase = mod_positive(
        t * 0.075 + bulb * 0.13f,
        1.0f
    );

    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.035f;

    if (phase < 0.13f ||
        (phase > 0.25f && phase < 0.38f)) {
        brightness = 0.96f;
    }

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.0f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 113. Colored Afterglow
// --------------------------------------------------

static void animation_113(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(4.9f / unit) * unit;
    float offset = unit * 1.1f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 3) {
        case 0: hueA = 0;   hueB = 85;  break;
        case 1: hueA = 170; hueB = 210; break;
        default: hueA = 38; hueB = 42; break;
    }

    float phase = mod_positive(t * 0.032 + bulb * 0.27f, 1.0f);
    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.10f +
        wave(t * 0.05 + bulb * 0.59f) * 0.82f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.025f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 114. Complementary Pairs
// --------------------------------------------------

static void animation_114(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(6.4f / unit) * unit;
    float offset = unit * 1.55f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);
    int pair = bulb / 2;

    float hueA;
    float hueB;

    switch (pair % 3) {
        case 0: hueA = 0;   hueB = 85;  break;
        case 1: hueA = 170; hueB = 210; break;
        default: hueA = 42; hueB = 155; break;
    }

    float phase = mod_positive(
        t * 0.028 + pair * 0.21f + (bulb % 2) * 0.5f,
        1.0f
    );

    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.46f +
        wave(t * 0.04 + bulb * 0.33f) * 0.45f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.0f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 115. Christmas Triad
// --------------------------------------------------

static void animation_115(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(7.8f / unit) * unit;
    float offset = unit * 0.25f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float palette[3];

    switch (bulb % 3) {
        case 0:
            palette[0] = 0;
            palette[1] = 42;
            palette[2] = 85;
            break;

        case 1:
            palette[0] = 170;
            palette[1] = 210;
            palette[2] = 155;
            break;

        default:
            palette[0] = 220;
            palette[1] = 245;
            palette[2] = 30;
            break;
    }

    float phase = mod_positive(t * 0.023 + bulb * 0.16f, 3.0f);
    int color = (int)floorf(phase);

    float brightness = 0.38f +
        wave(t * 0.035 + bulb * 0.5f) * 0.55f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, palette[color], 255, 0.0f);
        return;
    }

    set_led(i, palette[color], 255, brightness);
}

// --------------------------------------------------
// 116. Random Color Flicker
// --------------------------------------------------

static void animation_116(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(5.4f / unit) * unit;
    float offset = unit * 1.65f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 4) {
        case 0: hueA = 0;   hueB = 42;  break;
        case 1: hueA = 85;  hueB = 128; break;
        case 2: hueA = 170; hueB = 210; break;
        default: hueA = 220; hueB = 245; break;
    }

    double q = t * 0.11 + bulb * 0.29;
    uint64_t slot = (uint64_t)floor(q);

    uint32_t seed = hash32(
        (uint32_t)bulb * 1234567u ^
        (uint32_t)slot * 7654321u
    );

    float hue = hash01(seed) > 0.5f ? hueA : hueB;

    float flicker = hash01(seed + 1u);
    float brightness = 0.20f + flicker * 0.72f;

    brightness *= 0.88f +
        wave(t * 0.06 + bulb * 0.7f) * 0.12f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.006f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 117. Slow Color Alternation
// --------------------------------------------------

static void animation_117(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(6.6f / unit) * unit;
    float offset = unit * 0.6f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 4) {
        case 0: hueA = 0;   hueB = 85;  break;
        case 1: hueA = 42;  hueB = 170; break;
        case 2: hueA = 155; hueB = 210; break;
        default: hueA = 220; hueB = 30; break;
    }

    float phase = mod_positive(t * 0.014 + bulb * 0.2f, 1.0f);
    float hue = phase < 0.5f ? hueA : hueB;

    float distance = fminf(phase, fabsf(phase - 0.5f));
    float fade = 0.32f + fminf(distance * 5.0f, 1.0f) * 0.68f;

    float brightness = fade *
        (0.72f + wave(t * 0.025 + bulb * 0.31f) * 0.22f);

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.0f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 118. Three Color Stagger
// --------------------------------------------------

static void animation_118(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(5.9f / unit) * unit;
    float offset = unit * 1.3f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float palette[3];

    switch (bulb % 3) {
        case 0:
            palette[0] = 0;
            palette[1] = 85;
            palette[2] = 42;
            break;

        case 1:
            palette[0] = 170;
            palette[1] = 210;
            palette[2] = 155;
            break;

        default:
            palette[0] = 220;
            palette[1] = 245;
            palette[2] = 30;
            break;
    }

    int color = (int)floorf(
        mod_positive(t * 0.02 + bulb * 0.27f, 3.0f)
    );

    float brightness = 0.30f +
        powf(wave(t * 0.045 + bulb * 0.35f), 2.0f) * 0.65f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, palette[color], 255, 0.008f);
        return;
    }

    set_led(i, palette[color], 255, brightness);
}

// --------------------------------------------------
// 119. Color Family Pulse
// --------------------------------------------------

static void animation_119(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(7.4f / unit) * unit;
    float offset = unit * 0.45f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 3) {
        case 0: hueA = 0;   hueB = 42;  break;
        case 1: hueA = 85;  hueB = 155; break;
        default: hueA = 170; hueB = 210; break;
    }

    float phase = wave(t * 0.035 + bulb * 0.17f);
    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.15f +
        powf(phase, 1.8f) * 0.8f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.015f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 120. Independent Jewel Pulse
// --------------------------------------------------

static void animation_120(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(5.1f / unit) * unit;
    float offset = unit * 1.9f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 4) {
        case 0: hueA = 0;   hueB = 85;  break;
        case 1: hueA = 42;  hueB = 155; break;
        case 2: hueA = 170; hueB = 210; break;
        default: hueA = 220; hueB = 30; break;
    }

    float phase = mod_positive(t * 0.032 + bulb * 0.37f, 1.0f);
    float hue = phase < 0.5f ? hueA : hueB;

    float brightness = 0.08f +
        wave(t * 0.065 + bulb * 0.91f) * 0.82f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.004f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 121. Festive Three Tone
// --------------------------------------------------

static void animation_121(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(6.9f / unit) * unit;
    float offset = unit * 0.78f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 3) {
        case 0: hueA = 0;   hueB = 42;  break;
        case 1: hueA = 85;  hueB = 128; break;
        default: hueA = 170; hueB = 210; break;
    }

    float phase = mod_positive(
        t * 0.028 + bulb * 0.12f,
        1.0f
    );

    float hue = phase < 0.34f
        ? hueA
        : (phase < 0.67f ? hueB : (bulb % 2 ? hueA : hueB));

    float brightness = 0.44f +
        wave(t * 0.04 + bulb * 0.39f) * 0.46f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.0f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 122. Three Family Flicker
// --------------------------------------------------

static void animation_122(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(5.7f / unit) * unit;
    float offset = unit * 1.05f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float palette[3];

    switch (bulb % 4) {
        case 0:
            palette[0] = 0;
            palette[1] = 42;
            palette[2] = 85;
            break;

        case 1:
            palette[0] = 170;
            palette[1] = 210;
            palette[2] = 155;
            break;

        case 2:
            palette[0] = 220;
            palette[1] = 245;
            palette[2] = 30;
            break;

        default:
            palette[0] = 85;
            palette[1] = 128;
            palette[2] = 170;
            break;
    }

    double q = t * 0.09 + bulb * 0.23;
    uint64_t slot = (uint64_t)floor(q);

    uint32_t seed = hash32(
        (uint32_t)bulb * 73856093u ^
        (uint32_t)slot * 19349663u
    );

    int color = (int)(seed % 3u);

    float brightness = 0.18f +
        hash01(seed + 1u) * 0.65f;

    brightness *= 0.65f +
        wave(t * 0.04 + bulb) * 0.35f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, palette[color], 255, 0.006f);
        return;
    }

    set_led(i, palette[color], 255, brightness);
}

// --------------------------------------------------
// 123. Candy Jewel Pairs
// --------------------------------------------------

static void animation_123(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(7.6f / unit) * unit;
    float offset = unit * 1.75f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float hueA;
    float hueB;

    switch (bulb % 3) {
        case 0: hueA = 0;   hueB = 42;  break;
        case 1: hueA = 85;  hueB = 128; break;
        default: hueA = 170; hueB = 210; break;
    }

    double q = t * 0.055 + bulb * 0.18;
    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)bulb * 92821u ^
        (uint32_t)slot * 68917u
    );

    float hue = hash01(seed) > 0.5f ? hueA : hueB;

    float brightness = 0.36f +
        powf(sinf(PI * phase), 2.0f) * 0.57f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, hue, 255, 0.012f);
        return;
    }

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// 124. Grand Holiday Mix
// --------------------------------------------------

static void animation_124(size_t i, float pos, double t) {
    float unit = get_scale();
    float period = ceilf(6.3f / unit) * unit;
    float offset = unit * 1.4f;

    float local = mod_positive(pos + offset, period);
    int bulb = (int)floorf((pos + offset) / period);

    float palette[3];

    switch (bulb % 4) {
        case 0:
            palette[0] = 0;
            palette[1] = 42;
            palette[2] = 85;
            break;

        case 1:
            palette[0] = 170;
            palette[1] = 210;
            palette[2] = 155;
            break;

        case 2:
            palette[0] = 220;
            palette[1] = 245;
            palette[2] = 30;
            break;

        default:
            palette[0] = 85;
            palette[1] = 128;
            palette[2] = 170;
            break;
    }

    float phase = mod_positive(
        t * 0.031 + bulb * 0.22f,
        3.0f
    );

    int color = (int)floorf(phase);

    float pulse = wave(t * 0.047 + bulb * 0.61f);
    float brightness = 0.12f + pulse * 0.84f;

    if (fabsf(local - period * 0.5f) > unit * 0.49f + 0.001f) {
        set_led(i, palette[color], 255, 0.01f);
        return;
    }

    set_led(i, palette[color], 255, brightness);
}

// --------------------------------------------------
// 125-166. Fixed Two Color Pairs
// --------------------------------------------------

static const uint8_t animation_pair_colors[42][4] = {
    // Red-Green
    {0, 1, 1, 0},
    {0, 1, 2, 0},
    {0, 1, 3, 0},
    {0, 1, 1, 2},
    {0, 1, 1, 3},
    {0, 1, 2, 3},
    {0, 1, 3, 2},

    // Red-Blue
    {0, 2, 2, 0},
    {0, 2, 1, 0},
    {0, 2, 3, 0},
    {0, 2, 2, 1},
    {0, 2, 2, 3},
    {0, 2, 1, 3},
    {0, 2, 3, 1},

    // Red-Yellow
    {0, 3, 3, 0},
    {0, 3, 1, 0},
    {0, 3, 2, 0},
    {0, 3, 3, 1},
    {0, 3, 3, 2},
    {0, 3, 1, 2},
    {0, 3, 2, 1},

    // Green-Blue
    {1, 2, 2, 1},
    {1, 2, 0, 1},
    {1, 2, 3, 1},
    {1, 2, 2, 0},
    {1, 2, 2, 3},
    {1, 2, 0, 3},
    {1, 2, 3, 0},

    // Green-Yellow
    {1, 3, 3, 1},
    {1, 3, 0, 1},
    {1, 3, 2, 1},
    {1, 3, 3, 0},
    {1, 3, 3, 2},
    {1, 3, 0, 2},
    {1, 3, 2, 0},

    // Blue-Yellow
    {2, 3, 3, 2},
    {2, 3, 0, 2},
    {2, 3, 1, 2},
    {2, 3, 3, 0},
    {2, 3, 3, 1},
    {2, 3, 0, 1},
    {2, 3, 1, 0}
};

// --------------------------------------------------
// Color pair animation engine
// --------------------------------------------------

// --------------------------------------------------
// 125-166. Fixed Bulbs With Smooth Color Transition
// --------------------------------------------------

static void animation_color_pair(
    size_t i,
    double t,
    unsigned mode
) {
    static const float hues[4] = {
        0.0f,    // Red
        85.0f,   // Green
        170.0f,  // Blue
        42.0f    // Yellow
    };

    if (mode >= 42)
        return;

    // Actual physical LED position.
    size_t physical = process_led_index(i);

    // Scale affects spacing between physical bulbs.
    float unit = get_scale();

    // Default spacing at scale = 1000:
    // 5, 6, 7 or 8 LEDs.
    float desired_spacing = 5.0f + (float)(mode % 4u);

    float spacing_value;

    if (unit <= 1.0f) {
        // Scale 200-1000:
        // Increase distance between bulbs.
        spacing_value = desired_spacing / unit;
    } else {
        // Scale 1000-4000:
        // Gradually reduce distance until every LED is used.
        spacing_value = 1.0f +
            (desired_spacing - 1.0f) *
            (4.0f - unit) / 3.0f;
    }

    unsigned spacing = (unsigned)lroundf(spacing_value);

    if (spacing < 1)
        spacing = 1;

    // Different fixed starting position for each effect.
    unsigned offset = (
        mode * 3u + mode / 4u
    ) % spacing;

    // LEDs before the first bulb remain dark.
    if (physical < offset) {
        set_led(i, 0, 0, 0.0f);
        return;
    }

    size_t distance = physical - offset;

    // Only selected LEDs act as bulbs.
    if (distance % spacing != 0) {
        set_led(i, 0, 0, 0.0f);
        return;
    }

    // Physical bulb number.
    size_t bulb = distance / spacing;

    // Even and odd bulbs have separate color pairs.
    unsigned color_offset = (bulb & 1u) ? 2u : 0u;

    float hueA = hues[
        animation_pair_colors[mode][color_offset]
    ];

    float hueB = hues[
        animation_pair_colors[mode][color_offset + 1u]
    ];

    // Different animation speeds for different modes.
    float frequency = 0.012f +
        (float)(mode % 7u) * 0.002f;

    // All bulbs animate synchronously.
    float phase = mod_positive(
        t * frequency,
        1.0f
    );

    // Change color only when brightness is minimal.
    float hue = phase < 0.5f ? hueA : hueB;

    // Fade almost completely out before changing color.
    float fade = fabsf(sinf(PI2 * phase));
    fade = powf(fade, 1.6f);

    float brightness = 0.015f + fade * 0.985f;

    set_led(i, hue, 255, brightness);
}

// --------------------------------------------------
// Random Color Pair Selector
// --------------------------------------------------

static unsigned animation_color_pair_random_mode(uint64_t segment) {
    // All values are coprime with 42.
    // This creates a pseudo-random permutation without
    // repeating modes inside one group of 42 switches.
    static const uint8_t strides[] = {
        1, 5, 11, 13, 17, 19,
        23, 25, 29, 31, 37, 41
    };

    uint64_t block = segment / 42u;
    unsigned position = (unsigned)(segment % 42u);

    uint32_t seed = hash32(
        (uint32_t)block * 0x9E3779B9u +
        0xA511E9B3u
    );

    unsigned start = seed % 42u;

    unsigned stride = strides[
        hash32(seed ^ 0x85EBCA6Bu) % 12u
    ];

    return (start + position * stride) % 42u;
}

// --------------------------------------------------
// 167. Random Color Pairs
// --------------------------------------------------

static void animation_167(size_t i, double t) {
    // 500 time units between switches.
    // Every color-pair animation reaches minimum brightness
    // at these exact time boundaries.
    const double switch_interval = 500.0;

    uint64_t segment = (uint64_t)floor(
        t / switch_interval
    );

    unsigned selected_mode =
        animation_color_pair_random_mode(segment);

    animation_color_pair(
        i,
        t,
        selected_mode
    );
}

// --------------------------------------------------
// Shared helpers for the new effects
// --------------------------------------------------

static float animation_fx_clamp(float value) {
    if (value < 0.0f) return 0.0f;
    if (value > 1.0f) return 1.0f;
    return value;
}

// Deterministic temporal noise, independently varied along the strip.
static float animation_fx_noise(
    float pos,
    double t,
    float rate,
    float spatial_rate,
    uint32_t seed
) {
    double q = t * rate;
    double q_floor = floor(q);
    float phase = (float)(q - q_floor);
    phase = phase * phase * (3.0f - 2.0f * phase);

    uint32_t slot = (uint32_t)q_floor;
    uint32_t cell = (uint32_t)floorf(pos * spatial_rate);

    uint32_t key_a = seed ^ (cell * 0x9E3779B9u) ^ (slot * 0x85EBCA6Bu);
    uint32_t key_b = seed ^ (cell * 0x9E3779B9u) ^ ((slot + 1u) * 0x85EBCA6Bu);

    float a = hash01(hash32(key_a));
    float b = hash01(hash32(key_b));

    return a + (b - a) * phase;
}

// --------------------------------------------------
// 168-187. Fire effects
// --------------------------------------------------

static void animation_fire_effect(size_t i, float pos, double t, unsigned mode) {
    float n1 = animation_fx_noise(pos, t, 0.19f, 0.31f, 0xF1A30001u);
    float n2 = animation_fx_noise(pos, t, 0.43f, 0.77f, 0xF1A30002u);
    float n3 = animation_fx_noise(pos, t, 0.81f, 1.31f, 0xF1A30003u);
    float slow = wave(pos * 0.19f - t * 0.055);
    float fast = wave(pos * 0.47f - t * 0.13);

    float hue = 18.0f;
    float saturation = 255.0f;
    float brightness = 0.2f;

    switch (mode) {
        case 0: { // Fireplace: broad, irregular orange flame
            float heat = animation_fx_clamp(0.16f + n1 * 0.48f + n2 * 0.20f + slow * 0.16f);
            hue = 3.0f + heat * 34.0f;
            brightness = 0.08f + heat * 0.92f;
            break;
        }
        case 1: { // Torch: narrow tongues rising and collapsing
            float tongue = powf(animation_fx_clamp(wave(pos * 0.27f - t * 0.12 + n1 * 0.16f)), 4.0f);
            float heat = animation_fx_clamp(0.08f + n1 * 0.22f + tongue * 0.70f);
            hue = 2.0f + heat * 35.0f;
            brightness = 0.035f + heat * 0.965f;
            break;
        }
        case 2: { // Ember bed: mostly dark coals with occasional hot cores
            float ember = powf(n2, 5.0f);
            float heat = 0.035f + n1 * 0.20f + ember * 0.75f;
            hue = 1.0f + ember * 27.0f;
            brightness = heat;
            break;
        }
        case 3: { // Blue gas flame: cyan-blue base with flickering tips
            float core = animation_fx_clamp(0.25f + fast * 0.42f + n2 * 0.33f);
            hue = 145.0f + (1.0f - core) * 34.0f;
            saturation = 235.0f;
            brightness = 0.12f + core * 0.88f;
            break;
        }
        case 4: { // Bonfire: layered low and tall flame tongues
            float low = wave(pos * 0.13f - t * 0.045);
            float tall = powf(wave(pos * 0.31f - t * 0.10 + n2 * 0.22f), 3.0f);
            float heat = animation_fx_clamp(0.12f + n1 * 0.25f + low * 0.20f + tall * 0.43f);
            hue = 2.0f + heat * 38.0f;
            brightness = 0.06f + heat * 0.94f;
            break;
        }
        case 5: { // Gas burner: separate repeating blue flame cones
            float cone = powf(animation_fx_clamp(wave(pos * 0.42f - t * 0.075f)), 5.0f);
            float flicker = 0.55f + n1 * 0.45f;
            hue = 150.0f + cone * 25.0f;
            saturation = 245.0f;
            brightness = 0.08f + cone * flicker * 0.88f;
            break;
        }
        case 6: { // Crackling wood: dim logs with brief bright crackles
            float crackle = powf(n3, 8.0f);
            float heat = 0.08f + n1 * 0.20f + crackle * 0.72f;
            hue = 4.0f + crackle * 36.0f;
            brightness = heat;
            break;
        }
        case 7: { // Furnace: deep red core with slow orange heat surges
            float surge = wave(t * 0.022 + pos * 0.045f);
            float heat = animation_fx_clamp(0.22f + surge * 0.48f + n2 * 0.30f);
            hue = 0.0f + heat * 30.0f;
            brightness = 0.18f + heat * 0.82f;
            break;
        }
        case 8: { // Blowtorch: concentrated blue core and yellow-orange edge
            float core = powf(animation_fx_clamp(wave(pos * 0.22f - t * 0.085)), 2.0f);
            float mix = animation_fx_clamp(core * 0.72f + n1 * 0.28f);
            hue = 12.0f + mix * 145.0f;
            saturation = 245.0f;
            brightness = 0.15f + mix * 0.82f;
            break;
        }
        case 9: { // Molten metal: viscous orange bubbles
            float bubble = wave(pos * 0.16f + sinf((float)t * 0.025f) * 0.7f);
            float heat = animation_fx_clamp(0.18f + bubble * 0.48f + n2 * 0.34f);
            hue = 5.0f + heat * 31.0f;
            brightness = 0.12f + powf(heat, 1.5f) * 0.88f;
            break;
        }
        case 10: { // Wildfire: fast, turbulent flame fronts
            float tongues = powf(animation_fx_clamp(wave(pos * 0.38f - t * 0.11 + n1 * 0.35f)), 3.0f);
            float heat = animation_fx_clamp(0.06f + tongues * 0.62f + n3 * 0.32f);
            hue = 1.0f + heat * 39.0f;
            brightness = 0.035f + heat * 0.965f;
            break;
        }
        case 11: { // Charcoal: very dark red with isolated glowing cracks
            float crack = powf(n3, 9.0f);
            float bed = 0.025f + n1 * 0.075f;
            hue = 0.0f + crack * 23.0f;
            brightness = bed + crack * 0.84f;
            break;
        }
        case 12: { // Match flare: bright flare followed by a quick decay
            float phase = mod_positive(t * 0.055 + pos * 0.018f, 1.0f);
            float envelope = expf(-phase * 4.3f) * (0.45f + n2 * 0.55f);
            hue = 4.0f + envelope * 36.0f;
            brightness = 0.025f + envelope * 0.95f;
            break;
        }
        case 13: { // Chimney: rolling broad flame layers
            float roll = wave(pos * 0.095f - t * 0.065) * 0.55f + wave(pos * 0.21f - t * 0.11) * 0.45f;
            float heat = animation_fx_clamp(0.12f + roll * 0.55f + n1 * 0.33f);
            hue = 3.0f + heat * 34.0f;
            brightness = 0.09f + heat * 0.91f;
            break;
        }
        case 14: { // Campfire logs: stable ember line interrupted by sparks
            float spark = powf(n3, 7.0f);
            float heat = 0.11f + n1 * 0.12f + spark * 0.72f;
            hue = 1.0f + spark * 33.0f;
            brightness = heat;
            break;
        }
        case 15: { // Pilot light: compact, mostly blue flame with a warm tip
            float tip = animation_fx_clamp(wave(pos * 0.25f - t * 0.07f) * 0.6f + n2 * 0.4f);
            hue = 154.0f - tip * 28.0f;
            saturation = 240.0f;
            brightness = 0.25f + tip * 0.65f;
            break;
        }
        case 16: { // Copper flame: dense orange-copper flicker
            float heat = animation_fx_clamp(0.20f + n1 * 0.42f + fast * 0.18f + n2 * 0.20f);
            hue = 18.0f + heat * 17.0f;
            saturation = 220.0f;
            brightness = 0.16f + heat * 0.84f;
            break;
        }
        case 17: { // Firestorm: multi-scale chaotic heat
            float turbulence = n1 * 0.34f + n2 * 0.33f + n3 * 0.33f;
            float heat = animation_fx_clamp(0.08f + turbulence * 0.78f + slow * 0.14f);
            hue = 1.0f + heat * 38.0f;
            brightness = 0.04f + heat * 0.96f;
            break;
        }
        case 18: { // Flying sparks: dark field with short hot streaks
            float spark = powf(n3, 10.0f);
            float trail = powf(n2, 4.0f) * (0.15f + fast * 0.25f);
            float heat = animation_fx_clamp(0.015f + spark * 0.88f + trail);
            hue = 8.0f + spark * 34.0f;
            brightness = heat;
            break;
        }
        default: { // Golden flame: yellow heart and orange flickering edges
            float core = animation_fx_clamp(0.18f + n1 * 0.35f + wave(pos * 0.29f - t * 0.09) * 0.47f);
            hue = 24.0f + (1.0f - core) * 18.0f;
            saturation = 230.0f;
            brightness = 0.12f + core * 0.88f;
            break;
        }
    }

    set_led(i, hue, saturation, animation_fx_clamp(brightness));
}

static void animation_168(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 0u);
}

static void animation_169(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 1u);
}

static void animation_170(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 2u);
}

static void animation_171(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 3u);
}

static void animation_172(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 4u);
}

static void animation_173(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 5u);
}

static void animation_174(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 6u);
}

static void animation_175(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 7u);
}

static void animation_176(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 8u);
}

static void animation_177(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 9u);
}

static void animation_178(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 10u);
}

static void animation_179(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 11u);
}

static void animation_180(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 12u);
}

static void animation_181(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 13u);
}

static void animation_182(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 14u);
}

static void animation_183(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 15u);
}

static void animation_184(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 16u);
}

static void animation_185(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 17u);
}

static void animation_186(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 18u);
}

static void animation_187(size_t i, float pos, double t) {
    animation_fire_effect(i, pos, t, 19u);
}

// --------------------------------------------------
// 188-207. Water, rain and liquid effects
// --------------------------------------------------

static void animation_water_effect(size_t i, float pos, double t, unsigned mode) {
    float n1 = animation_fx_noise(pos, t, 0.13f, 0.23f, 0xA9E20001u);
    float n2 = animation_fx_noise(pos, t, 0.37f, 0.91f, 0xA9E20002u);
    float n3 = animation_fx_noise(pos, t, 0.72f, 1.67f, 0xA9E20003u);
    float a = wave(pos * 0.13f - t * 0.035);
    float b = wave(pos * 0.29f + t * 0.052);

    float hue = 155.0f;
    float saturation = 220.0f;
    float brightness = 0.2f;

    switch (mode) {
        case 0: { // Calm lake: slow broad ripples
            float ripple = a * 0.55f + b * 0.45f;
            hue = 155.0f + ripple * 12.0f;
            brightness = 0.10f + ripple * 0.42f + n1 * 0.12f;
            break;
        }
        case 1: { // Rainfall: narrow falling streaks
            float streak = powf(animation_fx_clamp(wave(pos * 1.8f - t * 0.72)), 12.0f);
            hue = 158.0f;
            saturation = 175.0f;
            brightness = 0.025f + streak * (0.35f + n2 * 0.55f);
            break;
        }
        case 2: { // Waterfall: continuous descending water curtain
            float curtain = 0.5f + 0.5f * wave(pos * 0.38f - t * 0.42f + n1 * 0.3f);
            float texture = 0.55f + n2 * 0.45f;
            hue = 155.0f + curtain * 12.0f;
            saturation = 155.0f;
            brightness = 0.12f + curtain * texture * 0.72f;
            break;
        }
        case 3: { // River current: flowing bands with small turbulence
            float current = wave(pos * 0.18f - t * 0.11f + n1 * 0.2f);
            hue = 145.0f + current * 22.0f;
            brightness = 0.08f + current * 0.48f + n2 * 0.16f;
            break;
        }
        case 4: { // Underwater caustics: intersecting light nets
            float caustic = fabsf(sinf(pos * 0.31f + (float)t * 0.09f) * sinf(pos * 0.47f - (float)t * 0.063f));
            caustic = powf(caustic, 2.2f);
            hue = 145.0f + caustic * 26.0f;
            saturation = 195.0f;
            brightness = 0.045f + caustic * 0.78f;
            break;
        }
        case 5: { // Rising bubbles: separated expanding-looking bubbles
            float bubble = powf(animation_fx_clamp(wave(pos * 0.53f - t * 0.16f)), 10.0f);
            hue = 150.0f + n1 * 18.0f;
            saturation = 165.0f;
            brightness = 0.035f + bubble * 0.70f + n2 * 0.08f;
            break;
        }
        case 6: { // Raindrops on glass: individual sliding drops
            float drop = powf(n3, 7.0f);
            float trail = powf(n2, 3.0f) * 0.18f;
            hue = 158.0f;
            saturation = 125.0f;
            brightness = 0.025f + drop * 0.76f + trail;
            break;
        }
        case 7: { // Moonlit water: dark blue surface with moving silver-blue glints
            float glint = powf(animation_fx_clamp(wave(pos * 0.21f - t * 0.045f + n1 * 0.15f)), 7.0f);
            hue = 170.0f + glint * 8.0f;
            saturation = 110.0f;
            brightness = 0.045f + glint * 0.72f + n2 * 0.08f;
            break;
        }
        case 8: { // Thunderstorm rain: heavy dark rain with bright splashes
            float rain = powf(animation_fx_clamp(wave(pos * 2.2f - t * 0.95f)), 9.0f);
            float splash = powf(n3, 6.0f);
            hue = 165.0f;
            saturation = 205.0f;
            brightness = 0.015f + rain * 0.40f + splash * 0.48f;
            break;
        }
        case 9: { // Fountain: periodic upward jets and falling spray
            float jet = powf(animation_fx_clamp(wave(pos * 0.30f + t * 0.10f)), 5.0f);
            float spray = n2 * 0.22f;
            hue = 150.0f + jet * 20.0f;
            saturation = 185.0f;
            brightness = 0.04f + jet * 0.67f + spray;
            break;
        }
        case 10: { // Deep pool: slow dark blue depth with bioluminescent points
            float glow = powf(n3, 6.0f);
            hue = 170.0f + n1 * 18.0f;
            saturation = 245.0f;
            brightness = 0.025f + n1 * 0.10f + glow * 0.72f;
            break;
        }
        case 11: { // River foam: bright crests over deep teal water
            float crest = powf(animation_fx_clamp(a * 0.65f + b * 0.35f), 5.0f);
            hue = 140.0f + (1.0f - crest) * 24.0f;
            saturation = 210.0f;
            brightness = 0.06f + crest * 0.82f;
            break;
        }
        case 12: { // Tide: very slow incoming and receding water
            float tide = wave(pos * 0.055f - t * 0.012f);
            float edge = powf(tide, 4.0f);
            hue = 150.0f + tide * 15.0f;
            saturation = 190.0f;
            brightness = 0.035f + tide * 0.25f + edge * 0.42f;
            break;
        }
        case 13: { // Sun rays underwater: long moving shafts
            float ray = powf(animation_fx_clamp(wave(pos * 0.075f + t * 0.025f + sinf((float)t * 0.012f) * 0.2f)), 8.0f);
            hue = 145.0f + ray * 22.0f;
            saturation = 145.0f;
            brightness = 0.035f + ray * 0.78f;
            break;
        }
        case 14: { // Cave drips: separated drops and small splash rings
            float drip = powf(n3, 8.0f);
            float ring = powf(animation_fx_clamp(wave(pos * 0.65f - t * 0.19f)), 6.0f);
            hue = 155.0f;
            saturation = 170.0f;
            brightness = 0.025f + drip * 0.58f + ring * 0.20f;
            break;
        }
        case 15: { // Whirlpool: rotating-looking spiral current
            float twist = wave(pos * 0.24f + sinf(pos * 0.07f - (float)t * 0.055f) * 1.5f - t * 0.045f);
            hue = 160.0f + twist * 20.0f;
            saturation = 235.0f;
            brightness = 0.04f + twist * 0.58f + n2 * 0.12f;
            break;
        }
        case 16: { // Sea spray: soft misty bursts
            float mist = animation_fx_clamp(n1 * 0.45f + n2 * 0.35f + n3 * 0.20f);
            hue = 155.0f + mist * 10.0f;
            saturation = 100.0f;
            brightness = 0.06f + powf(mist, 1.5f) * 0.48f;
            break;
        }
        case 17: { // Aquarium current: gentle layered blue-green streams
            float current = wave(pos * 0.12f - t * 0.025f) * 0.6f + wave(pos * 0.27f + t * 0.043f) * 0.4f;
            hue = 130.0f + current * 34.0f;
            saturation = 220.0f;
            brightness = 0.07f + current * 0.52f + n2 * 0.12f;
            break;
        }
        case 18: { // Ice melt: cold cyan drops sliding down
            float drip = powf(animation_fx_clamp(wave(pos * 0.82f - t * 0.22f)), 8.0f);
            hue = 145.0f + drip * 18.0f;
            saturation = 120.0f;
            brightness = 0.035f + drip * 0.72f;
            break;
        }
        default: { // Downpour: dense streaks and splash noise
            float streak = powf(animation_fx_clamp(wave(pos * 2.8f - t * 1.25f)), 5.0f);
            float splash = powf(n2, 5.0f);
            hue = 155.0f + splash * 12.0f;
            saturation = 190.0f;
            brightness = 0.025f + streak * 0.38f + splash * 0.44f;
            break;
        }
    }

    set_led(i, hue, saturation, animation_fx_clamp(brightness));
}

static void animation_188(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 0u);
}

static void animation_189(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 1u);
}

static void animation_190(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 2u);
}

static void animation_191(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 3u);
}

static void animation_192(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 4u);
}

static void animation_193(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 5u);
}

static void animation_194(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 6u);
}

static void animation_195(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 7u);
}

static void animation_196(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 8u);
}

static void animation_197(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 9u);
}

static void animation_198(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 10u);
}

static void animation_199(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 11u);
}

static void animation_200(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 12u);
}

static void animation_201(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 13u);
}

static void animation_202(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 14u);
}

static void animation_203(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 15u);
}

static void animation_204(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 16u);
}

static void animation_205(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 17u);
}

static void animation_206(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 18u);
}

static void animation_207(size_t i, float pos, double t) {
    animation_water_effect(i, pos, t, 19u);
}

// --------------------------------------------------
// 208-227. Animated gradient effects
// --------------------------------------------------

static void animation_gradient_effect(size_t i, float pos, double t, unsigned mode) {
    static const float palettes[20][4] = {
        {  0,   8,  22,  42}, // Ember
        {245, 255,  12,  32}, // Sunset
        {110, 135, 160, 185}, // Lagoon
        {190, 210, 230, 245}, // Violet
        { 65,  80,  96, 118}, // Forest
        {220, 235, 250,   8}, // Berry
        {125, 145, 165, 190}, // Tropical water
        { 28,  38,  52,  72}, // Citrus
        {230, 245,   2,  18}, // Candy
        {170, 190, 212, 232}, // Royal blue
        { 72,  88,  30,  42}, // Emerald gold
        {225, 245, 155, 175}, // Magenta cyan
        {250,   4,  18,  38}, // Dawn
        {145, 160, 180, 202}, // Arctic
        {  8,  18,  28,  40}, // Copper
        {205, 220, 238, 250}, // Orchid
        { 95, 120, 145, 170}, // Tropical
        {235, 248,   0,  14}, // Crimson rose
        {150, 168, 185, 202}, // Blue flame
        { 85, 115, 145, 175}  // Aurora
    };

    static const float density[20] = {
        0.052f, 0.041f, 0.033f, 0.047f, 0.029f,
        0.056f, 0.038f, 0.044f, 0.061f, 0.035f,
        0.049f, 0.043f, 0.032f, 0.058f, 0.037f,
        0.046f, 0.027f, 0.064f, 0.039f, 0.031f
    };

    static const float velocity[20] = {
        0.0060f, 0.0040f, 0.0030f, 0.0050f, 0.0025f,
        0.0070f, 0.0035f, 0.0045f, 0.0065f, 0.0032f,
        0.0055f, 0.0042f, 0.0022f, 0.0062f, 0.0038f,
        0.0048f, 0.0028f, 0.0075f, 0.0036f, 0.0026f
    };

    static const float saturation[20] = {
        255, 230, 220, 185, 245,
        220, 210, 250, 235, 245,
        235, 210, 225, 155, 235,
        195, 220, 255, 245, 175
    };

    if (mode >= 20)
        return;

    // Every gradient moves continuously, but its palette remains fixed.
    float x = pos * density[mode] + (float)(t * velocity[mode]);

    // Different spatial distortions make the gradients look distinct.
    switch (mode % 5u) {
        case 1:
            x += sinf(pos * 0.035f + (float)t * 0.025f) * 0.34f;
            break;
        case 2:
            x += sinf(pos * 0.018f - (float)t * 0.031f) * 0.62f;
            break;
        case 3:
            x -= sinf(pos * 0.027f + (float)t * 0.018f) * 0.43f;
            break;
        case 4:
            x += wave(pos * 0.021f - (float)t * 0.012f) * 0.75f;
            break;
        default:
            break;
    }

    float q = mod_positive(x, 4.0f);
    int index = (int)floorf(q);
    float fraction = q - (float)index;

    float hueA = palettes[mode][index];
    float hueB = palettes[mode][(index + 1) & 3];

    // Interpolate across the shortest hue arc.
    float delta = hueB - hueA;
    if (delta > 128.0f) delta -= 256.0f;
    if (delta < -128.0f) delta += 256.0f;

    float hue = hueA + delta * fraction;

    // Subtle animated luminance variation; hue gradient stays smooth.
    float shimmer = wave(pos * 0.045f + (float)t * (0.012f + mode * 0.00015f));
    float brightness = 0.72f + shimmer * 0.22f;
    float sat = saturation[mode];

    set_led(i, hue, sat, brightness);
}

static void animation_208(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 0u);
}

static void animation_209(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 1u);
}

static void animation_210(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 2u);
}

static void animation_211(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 3u);
}

static void animation_212(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 4u);
}

static void animation_213(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 5u);
}

static void animation_214(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 6u);
}

static void animation_215(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 7u);
}

static void animation_216(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 8u);
}

static void animation_217(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 9u);
}

static void animation_218(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 10u);
}

static void animation_219(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 11u);
}

static void animation_220(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 12u);
}

static void animation_221(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 13u);
}

static void animation_222(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 14u);
}

static void animation_223(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 15u);
}

static void animation_224(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 16u);
}

static void animation_225(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 17u);
}

static void animation_226(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 18u);
}

static void animation_227(size_t i, float pos, double t) {
    animation_gradient_effect(i, pos, t, 19u);
}

// --------------------------------------------------
// 228. Fireflies
// --------------------------------------------------

static void animation_228(size_t i, float pos, double t) {
    int cell = (int)floorf(pos / 3.2f);
    double q = t * 0.075 + cell * 0.173;
    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)cell * 73856093u ^
        (uint32_t)slot * 19349663u
    );

    float active = hash01(seed) > 0.73f;
    float pulse = powf(sinf(PI * phase), 2.4f);
    float hue = 65.0f + hash01(seed + 1u) * 28.0f;
    float brightness = 0.008f + active * pulse * 0.88f;

    set_led(i, hue, 235.0f, brightness);
}

// --------------------------------------------------
// 229. Falling Leaves
// --------------------------------------------------

static void animation_229(size_t i, float pos, double t) {
    int segment = (int)floorf(pos / 8.0f);
    float local = mod_positive(pos, 8.0f);

    uint32_t seed = hash32((uint32_t)segment * 92821u + 0x4C454146u);
    float drift = mod_positive(t * (0.10 + hash01(seed) * 0.055) + hash01(seed + 1u) * 8.0f, 8.0f);
    float distance = fabsf(local - drift);
    float leaf = expf(-distance * 1.15f);
    float flutter = 0.65f + wave(t * 0.13 + segment * 0.71f) * 0.35f;
    float hue = 13.0f + hash01(seed + 2u) * 24.0f;
    float brightness = 0.015f + leaf * flutter * 0.88f;

    set_led(i, hue, 245.0f, brightness);
}

// --------------------------------------------------
// 230. Forest Wind
// --------------------------------------------------

static void animation_230(size_t i, float pos, double t) {
    float broad = wave(pos * 0.075f - t * 0.027);
    float medium = wave(pos * 0.19f - t * 0.061 + broad * 0.42f);
    float noise = animation_fx_noise(pos, t, 0.11f, 0.24f, 0xF09E5701u);
    float canopy = animation_fx_clamp(0.12f + broad * 0.42f + medium * 0.28f + noise * 0.18f);

    float hue = 78.0f + canopy * 22.0f;
    float brightness = 0.07f + canopy * 0.78f;

    set_led(i, hue, 225.0f, brightness);
}

// --------------------------------------------------
// 231. Bioluminescence
// --------------------------------------------------

static void animation_231(size_t i, float pos, double t) {
    float n1 = animation_fx_noise(pos, t, 0.055f, 0.37f, 0xB1010001u);
    float n2 = animation_fx_noise(pos, t, 0.12f, 0.91f, 0xB1010002u);
    float organisms = powf(animation_fx_clamp(n1 * 0.72f + n2 * 0.28f), 5.0f);
    float pulse = 0.45f + wave(t * 0.035 + pos * 0.025f) * 0.55f;

    float hue = 132.0f + n2 * 31.0f;
    float brightness = 0.012f + organisms * pulse * 0.88f;

    set_led(i, hue, 230.0f, brightness);
}

// --------------------------------------------------
// 232. Starfield
// --------------------------------------------------

static void animation_232(size_t i, float pos, double t) {
    int star = (int)floorf(pos / 1.7f);
    double q = t * (0.035 + (star % 5) * 0.004) + star * 0.193;
    uint64_t slot = (uint64_t)floor(q);
    float phase = (float)(q - floor(q));

    uint32_t seed = hash32(
        (uint32_t)star * 1234567u ^
        (uint32_t)slot * 7654321u
    );

    float visible = hash01(seed) > 0.62f;
    float twinkle = powf(sinf(PI * phase), 5.0f);
    float hue = 150.0f + hash01(seed + 1u) * 83.0f;
    float brightness = 0.008f + visible * twinkle * 0.92f;

    set_led(i, hue, 75.0f, brightness);
}

// --------------------------------------------------
// 233. Nebula
// --------------------------------------------------

static void animation_233(size_t i, float pos, double t) {
    float n1 = animation_fx_noise(pos, t, 0.018f, 0.095f, 0x0BEB0001u);
    float n2 = animation_fx_noise(pos, t, 0.031f, 0.21f, 0x0BEB0002u);
    float cloud = animation_fx_clamp(n1 * 0.58f + n2 * 0.42f);
    float filament = powf(wave(pos * 0.12f - t * 0.018 + n2 * 0.6f), 3.0f);

    float hue = 190.0f + cloud * 57.0f;
    float brightness = 0.045f + cloud * 0.43f + filament * 0.36f;

    set_led(i, hue, 205.0f, brightness);
}

// --------------------------------------------------
// 234. Galaxy
// --------------------------------------------------

static void animation_234(size_t i, float pos, double t) {
    float arm1 = wave(pos * 0.115f + sinf((float)t * 0.018f + pos * 0.025f) * 1.6f - t * 0.025);
    float arm2 = wave(pos * 0.115f + 2.1f + sinf((float)t * 0.018f + pos * 0.025f) * 1.6f - t * 0.025);
    float core = expf(-fabsf(pos - (float)currentConfig.led_count * get_scale() * 0.5f) * 0.012f);
    float stars = powf(animation_fx_noise(pos, t, 0.09f, 0.9f, 0x6A1A0001u), 7.0f);
    float light = fmaxf(arm1, arm2) * 0.48f + core * 0.22f + stars * 0.30f;

    float hue = 185.0f + arm2 * 42.0f;
    float brightness = 0.035f + animation_fx_clamp(light) * 0.86f;

    set_led(i, hue, 205.0f, brightness);
}

// --------------------------------------------------
// 235. Solar Flare
// --------------------------------------------------

static void animation_235(size_t i, float pos, double t) {
    float base = wave(pos * 0.085f - t * 0.018);
    float flare = powf(animation_fx_clamp(wave(pos * 0.23f - t * 0.075 + base * 0.38f)), 7.0f);
    float noise = animation_fx_noise(pos, t, 0.31f, 0.48f, 0x501A0001u);
    float heat = animation_fx_clamp(0.12f + base * 0.25f + flare * 0.48f + noise * 0.15f);

    float hue = 4.0f + (1.0f - heat) * 39.0f;
    float brightness = 0.07f + heat * 0.92f;

    set_led(i, hue, 255.0f, brightness);
}

// --------------------------------------------------
// 236. Sunrise
// --------------------------------------------------

static void animation_236(size_t i, float pos, double t) {
    float cycle = mod_positive(t * 0.012, 1.0f);
    float horizon = cycle * (float)currentConfig.led_count * get_scale();
    float distance = pos - horizon;
    float sun = expf(-(distance * distance) * 0.0018f);
    float sky = wave(pos * 0.025f + 0.72f);

    float hue = 145.0f - sun * 105.0f + sky * 18.0f;
    float saturation = 205.0f - sun * 65.0f;
    float brightness = 0.10f + sky * 0.27f + sun * 0.62f;

    set_led(i, hue, saturation, brightness);
}

// --------------------------------------------------
// 237. Day and Night
// --------------------------------------------------

static void animation_237(size_t i, float pos, double t) {
    float day = wave(t * 0.008);
    float local = wave(pos * 0.018f + t * 0.008);
    float daylight = animation_fx_clamp(day * 0.72f + local * 0.28f);

    float hue = 165.0f - daylight * 125.0f;
    float saturation = 225.0f - daylight * 75.0f;
    float brightness = 0.055f + daylight * 0.72f;

    set_led(i, hue, saturation, brightness);
}

// --------------------------------------------------
// 238. Neon Sign
// --------------------------------------------------

static void animation_238(size_t i, float pos, double t) {
    int tube = (int)floorf(pos / 7.0f);
    float local = mod_positive(pos, 7.0f);
    uint32_t seed = hash32((uint32_t)tube * 92821u + 0x4E454F4Eu);
    double q = t * 0.07 + tube * 0.37;
    uint64_t slot = (uint64_t)floor(q);
    uint32_t flicker_seed = hash32(seed ^ (uint32_t)slot * 68917u);
    float glitch = hash01(flicker_seed);
    float hue = (tube & 1) ? 213.0f : 226.0f;
    float brightness = 0.84f;

    if (glitch > 0.965f)
        brightness = 0.08f;
    else if (glitch > 0.91f)
        brightness = 0.38f;

    float tube_shape = 0.55f + wave(local * 0.65f + t * 0.025) * 0.45f;
    set_led(i, hue, 245.0f, brightness * tube_shape);
}

// --------------------------------------------------
// 239. Fluorescent Lamp
// --------------------------------------------------

static void animation_239(size_t i, float pos, double t) {
    int lamp = (int)floorf(pos / 11.0f);
    double q = mod_positive(t * 0.055 + lamp * 0.17f, 8.0f);
    float startup = 0.0f;

    if (q < 0.9f) {
        startup = (q < 0.14f || (q > 0.32f && q < 0.43f) || (q > 0.61f && q < 0.68f)) ? 1.0f : 0.025f;
    } else {
        startup = 0.88f + wave(t * 0.035 + lamp * 0.3f) * 0.08f;
    }

    float local = mod_positive(pos, 11.0f);
    float tube = 0.78f + wave(local * 0.23f + t * 0.018) * 0.12f;

    set_led(i, 150.0f, 42.0f, startup * tube);
}

// --------------------------------------------------
// 240. Edison Filament
// --------------------------------------------------

static void animation_240(size_t i, float pos, double t) {
    int bulb = (int)floorf(pos / 6.0f);
    float noise = animation_fx_noise(pos, t, 0.22f, 0.31f, 0xED150001u + (uint32_t)bulb);
    float slow = wave(t * 0.025 + bulb * 0.57f);
    float flicker = animation_fx_clamp(0.72f + slow * 0.18f + (noise - 0.5f) * 0.24f);
    float hue = 22.0f + noise * 9.0f;

    set_led(i, hue, 175.0f, 0.38f + flicker * 0.57f);
}

// --------------------------------------------------
// 241. Welding Arc
// --------------------------------------------------

static void animation_241(size_t i, float pos, double t) {
    float noise = animation_fx_noise(pos, t, 0.95f, 0.82f, 0xA2C00001u);
    float spark = powf(noise, 9.0f);
    float arc = powf(wave(pos * 0.38f - t * 0.13 + noise * 0.4f), 12.0f);
    float brightness = 0.012f + spark * 0.58f + arc * 0.40f;
    float hue = 145.0f + (1.0f - spark) * 24.0f;

    set_led(i, hue, 95.0f, brightness);
}

// --------------------------------------------------
// 242. Warning Beacon
// --------------------------------------------------

static void animation_242(size_t i, float pos, double t) {
    float length = fmaxf((float)currentConfig.led_count * get_scale(), 1.0f);
    float center = mod_positive(t * 0.82, length);
    float distance = fabsf(pos - center);

    if (distance > length * 0.5f)
        distance = length - distance;

    float beam = expf(-distance * 0.75f);
    float pulse = 0.72f + wave(t * 0.10) * 0.28f;

    set_led(i, 8.0f, 255.0f, 0.025f + beam * pulse * 0.95f);
}

// --------------------------------------------------
// 243. Traffic Light
// --------------------------------------------------

static void animation_243(size_t i, float pos, double t) {
    int signal = (int)floorf(pos / 12.0f);
    float local = mod_positive(pos, 12.0f);
    int lamp = (int)floorf(local / 4.0f);
    int state = (int)floor(mod_positive(t * 0.055 + signal * 0.13f, 3.0f));

    static const float colors[3] = {0.0f, 42.0f, 85.0f};
    float brightness = (lamp == state) ? 1.0f : 0.018f;

    set_led(i, colors[lamp], 255.0f, brightness);
}

// --------------------------------------------------
// 244. Railway Signal
// --------------------------------------------------

static void animation_244(size_t i, float pos, double t) {
    int signal = (int)floorf(pos / 8.0f);
    float local = mod_positive(pos, 8.0f);
    int bulb = local < 4.0f ? 0 : 1;
    float phase = mod_positive(t * 0.035 + signal * 0.21f, 1.0f);
    int active = phase < 0.5f ? 0 : 1;
    float hue = bulb == 0 ? 0.0f : 85.0f;
    float brightness = bulb == active ? 0.92f : 0.025f;

    set_led(i, hue, 255.0f, brightness);
}

// --------------------------------------------------
// 245. Heartbeat
// --------------------------------------------------

static void animation_245(size_t i, float pos, double t) {
    double phase = mod_positive(t * 0.115, 1.0f);
    float beat1 = expf(-powf((float)(phase - 0.105) / 0.034f, 2.0f));
    float beat2 = expf(-powf((float)(phase - 0.255) / 0.052f, 2.0f));
    float pulse = fmaxf(beat1, beat2 * 0.72f);
    float spatial = 0.88f + wave(pos * 0.025f) * 0.12f;
    float brightness = 0.025f + pulse * spatial * 0.96f;

    set_led(i, 0.0f, 255.0f, brightness);
}

// --------------------------------------------------
// Collection selector helpers
// --------------------------------------------------

static unsigned animation_collection_gcd(unsigned a, unsigned b) {
    while (b != 0u) {
        unsigned remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}

static unsigned animation_collection_pick(
    uint64_t step,
    unsigned count,
    unsigned strategy,
    uint32_t seed
) {
    if (count <= 1u)
        return 0u;

    unsigned position = (unsigned)(step % count);

    switch (strategy) {
        case 0: // Straight sequence
            return position;

        case 1: { // Forward and backward ping-pong
            unsigned span = count * 2u - 2u;
            unsigned p = (unsigned)(step % span);
            return p < count ? p : span - p;
        }

        case 2: { // Pseudo-random permutation, no repeats within each block
            uint64_t block = step / count;
            uint32_t block_seed = hash32(
                seed ^ (uint32_t)block * 0x9E3779B9u
            );
            unsigned start = block_seed % count;
            unsigned stride = 1u + (hash32(block_seed ^ 0x85EBCA6Bu) % (count - 1u));

            while (animation_collection_gcd(stride, count) != 1u) {
                stride++;
                if (stride >= count)
                    stride = 1u;
            }

            return (start + position * stride) % count;
        }

        case 3: // Alternate from both ends toward the middle
            return (position & 1u)
                ? count - 1u - position / 2u
                : position / 2u;

        default: { // Randomized reverse-shuffle blocks
            uint64_t block = step / count;
            unsigned p = (unsigned)(step % count);
            uint32_t block_seed = hash32(
                seed ^ (uint32_t)block * 0xC2B2AE35u
            );
            unsigned start = block_seed % count;
            unsigned stride = 1u + (hash32(block_seed ^ 0x27D4EB2Fu) % (count - 1u));

            while (animation_collection_gcd(stride, count) != 1u) {
                stride++;
                if (stride >= count)
                    stride = 1u;
            }

            // Alternate the direction of each newly shuffled block.
            if (block & 1u)
                p = count - 1u - p;

            return (start + p * stride) % count;
        }
    }
}

// --------------------------------------------------
// Collection effect renderer
// --------------------------------------------------

static void animation_collection_render_effect(
    size_t i,
    float pos,
    double t,
    unsigned effect
) {
    // Existing fire, water and gradient families.
    if (effect >= 168u && effect <= 187u) {
        animation_fire_effect(i, pos, t, effect - 168u);
        return;
    }

    if (effect >= 188u && effect <= 207u) {
        animation_water_effect(i, pos, t, effect - 188u);
        return;
    }

    if (effect >= 208u && effect <= 227u) {
        animation_gradient_effect(i, pos, t, effect - 208u);
        return;
    }

    switch (effect) {
        // Selected classic effects for the Party Collection.
        case 0: animation_0(i, pos, t); break;
        case 1: animation_1(i, pos, t); break;
        case 6: animation_6(i, pos, t); break;
        case 13: animation_13(i, pos, t); break;
        case 14: animation_14(i, pos, t); break;
        case 16: animation_16(i, pos, t); break;
        case 18: animation_18(i, pos, t); break;
        case 24: animation_24(i, pos, t); break;

        // Christmas collection: selected traditional ornaments and bulbs.
        case 25: animation_25(i, pos, t); break;
        case 26: animation_26(i, pos, t); break;
        case 27: animation_27(i, pos, t); break;
        case 28: animation_28(i, pos, t); break;
        case 29: animation_29(i, pos, t); break;
        case 30: animation_30(i, pos, t); break;
        case 31: animation_31(i, pos, t); break;
        case 32: animation_32(i, pos, t); break;
        case 33: animation_33(i, pos, t); break;
        case 34: animation_34(i, pos, t); break;
        case 35: animation_35(i, pos, t); break;
        case 36: animation_36(i, pos, t); break;
        case 37: animation_37(i, pos, t); break;
        case 38: animation_38(i, pos, t); break;
        case 39: animation_39(i, pos, t); break;
        case 40: animation_40(i, pos, t); break;
        case 41: animation_41(i, pos, t); break;
        case 42: animation_42(i, pos, t); break;
        case 43: animation_43(i, pos, t); break;
        case 44: animation_44(i, pos, t); break;
        case 45: animation_45(i, pos, t); break;
        case 46: animation_46(i, pos, t); break;
        case 47: animation_47(i, pos, t); break;
        case 48: animation_48(i, pos, t); break;
        case 49: animation_49(i, pos, t); break;

        case 75: animation_75(i, pos, t); break;
        case 76: animation_76(i, pos, t); break;
        case 77: animation_77(i, pos, t); break;
        case 78: animation_78(i, pos, t); break;
        case 79: animation_79(i, pos, t); break;
        case 80: animation_80(i, pos, t); break;
        case 81: animation_81(i, pos, t); break;
        case 82: animation_82(i, pos, t); break;
        case 83: animation_83(i, pos, t); break;
        case 84: animation_84(i, pos, t); break;
        case 85: animation_85(i, pos, t); break;
        case 86: animation_86(i, pos, t); break;
        case 87: animation_87(i, pos, t); break;
        case 88: animation_88(i, pos, t); break;
        case 89: animation_89(i, pos, t); break;
        case 90: animation_90(i, pos, t); break;
        case 91: animation_91(i, pos, t); break;
        case 92: animation_92(i, pos, t); break;
        case 93: animation_93(i, pos, t); break;
        case 94: animation_94(i, pos, t); break;
        case 95: animation_95(i, pos, t); break;
        case 96: animation_96(i, pos, t); break;
        case 97: animation_97(i, pos, t); break;
        case 98: animation_98(i, pos, t); break;
        case 99: animation_99(i, pos, t); break;

        // A few classic signal effects.
        case 15: animation_15(i, pos, t); break;
        case 22: animation_22(i, pos, t); break;

        // New individual effects.
        case 228: animation_228(i, pos, t); break;
        case 229: animation_229(i, pos, t); break;
        case 230: animation_230(i, pos, t); break;
        case 231: animation_231(i, pos, t); break;
        case 232: animation_232(i, pos, t); break;
        case 233: animation_233(i, pos, t); break;
        case 234: animation_234(i, pos, t); break;
        case 235: animation_235(i, pos, t); break;
        case 236: animation_236(i, pos, t); break;
        case 237: animation_237(i, pos, t); break;
        case 238: animation_238(i, pos, t); break;
        case 239: animation_239(i, pos, t); break;
        case 240: animation_240(i, pos, t); break;
        case 241: animation_241(i, pos, t); break;
        case 242: animation_242(i, pos, t); break;
        case 243: animation_243(i, pos, t); break;
        case 244: animation_244(i, pos, t); break;
        case 245: animation_245(i, pos, t); break;

        default:
            set_led(i, 0.0f, 0.0f, 0.0f);
            break;
    }
}

// --------------------------------------------------
// Collection timing: deterministic 20-60 second scenes
// Uses the existing animation clock t from get_time().
// No esp_timer, no extra state, no animation_process changes.
// --------------------------------------------------

static uint64_t animation_collection_timing_step(
    double t,
    unsigned collection,
    uint32_t seed
) {
    // animation_tick() normally advances once per rendered frame.
    // At 25 frames/sec and animation_speed == 500,
    // t advances by 25 units per real second.
    // A different frame rate can be accommodated by changing this value.
    const double t_units_per_second = 25.0;
    const double pair_duration = 80.0 * t_units_per_second;

    if (collection >= 10u || !(t >= 0.0))
        return 0u;

    // Every pair contains two durations whose sum is exactly 80 seconds.
    // Each individual duration is therefore between 20 and 60 seconds.
    // The schedule is deterministic and depends only on t + collection seed.
    uint64_t block = (uint64_t)floor(t / pair_duration);
    double within_block = fmod(t, pair_duration);

    uint32_t block_seed = hash32(
        seed ^ (uint32_t)block * 0x9E3779B9u
    );

    for (unsigned pair = 0; pair < 5u; ++pair) {
        uint32_t pair_seed = hash32(
            block_seed ^ pair * 0x85EBCA6Bu
        );

        unsigned first_seconds = 20u + (pair_seed % 41u);
        unsigned second_seconds = 80u - first_seconds;

        double first_duration =
            (double)first_seconds * t_units_per_second;
        double second_duration =
            (double)second_seconds * t_units_per_second;

        if (within_block < first_duration)
            return block * 10ULL + pair * 2u;

        within_block -= first_duration;

        if (within_block < second_duration)
            return block * 10ULL + pair * 2u + 1u;

        within_block -= second_duration;
    }

    return block * 10ULL + 9ULL;
}

// --------------------------------------------------
// Thematic collection engine
// --------------------------------------------------

static void animation_collection_render(
    size_t i,
    float pos,
    double t,
    unsigned collection
) {
    static const uint8_t nature[] = {
        228, 229, 230, 231, 236, 237
    };

    static const uint8_t space[] = {
        232, 233, 234, 235, 227, 225, 221, 226
    };

    static const uint8_t weather[] = {
        236, 237, 188, 189, 190, 196, 198, 202, 207
    };

    static const uint8_t technology[] = {
        238, 239, 240, 241, 235
    };

    static const uint8_t signals[] = {
        242, 243, 244, 15, 16, 22
    };

    static const uint8_t fire[] = {
        168, 169, 170, 171, 172, 173, 174, 175, 176, 177,
        178, 179, 180, 181, 182, 183, 184, 185, 186, 187
    };

    static const uint8_t water[] = {
        188, 189, 190, 191, 192, 193, 194, 195, 196, 197,
        198, 199, 200, 201, 202, 203, 204, 205, 206, 207
    };

    static const uint8_t gradients[] = {
        208, 209, 210, 211, 212, 213, 214, 215, 216, 217,
        218, 219, 220, 221, 222, 223, 224, 225, 226, 227
    };

    static const uint8_t christmas[] = {
        25, 26, 27, 28, 29, 30, 31, 32, 33, 34,
        35, 36, 37, 38, 39, 40, 41, 42, 43, 44,
        45, 46, 47, 48, 49,
        75, 76, 77, 78, 79, 80, 81, 82, 83, 84,
        85, 86, 87, 88, 89, 90, 91, 92, 93, 94,
        95, 96, 97, 98, 99
    };

    static const uint8_t party[] = {
        0, 1, 6, 13, 14, 16, 18, 24,
        232, 235, 238, 241, 242, 243, 244
    };

    const uint8_t *effects = NULL;
    unsigned count = 0u;
    unsigned strategy = 0u;
    uint32_t seed = 0u;

    switch (collection) {
        case 0: // Nature: gentle forward/backward showcase
            effects = nature;
            count = sizeof(nature) / sizeof(nature[0]);
            strategy = 1u;
            seed = 0x4E415455u;
            break;

        case 1: // Space: shuffled sequences
            effects = space;
            count = sizeof(space) / sizeof(space[0]);
            strategy = 2u;
            seed = 0x53504143u;
            break;

        case 2: // Weather: continuous chronological cycle
            effects = weather;
            count = sizeof(weather) / sizeof(weather[0]);
            strategy = 0u;
            seed = 0x57454154u;
            break;

        case 3: // Technology: alternate from both ends
            effects = technology;
            count = sizeof(technology) / sizeof(technology[0]);
            strategy = 3u;
            seed = 0x54454348u;
            break;

        case 4: // Signals: deterministic pseudo-random sequence
            effects = signals;
            count = sizeof(signals) / sizeof(signals[0]);
            strategy = 4u;
            seed = 0x5349474Eu;
            break;

        case 5: // Fire: randomized permutation of all fire scenes
            effects = fire;
            count = sizeof(fire) / sizeof(fire[0]);
            strategy = 2u;
            seed = 0x46495245u;
            break;

        case 6: // Water: slow ping-pong through liquid scenes
            effects = water;
            count = sizeof(water) / sizeof(water[0]);
            strategy = 1u;
            seed = 0x57415452u;
            break;

        case 7: // Gradients: alternate from both ends
            effects = gradients;
            count = sizeof(gradients) / sizeof(gradients[0]);
            strategy = 3u;
            seed = 0x47524144u;
            break;

        case 8: // Christmas: shuffled festive scenes
            effects = christmas;
            count = sizeof(christmas) / sizeof(christmas[0]);
            strategy = 2u;
            seed = 0x584D4153u;
            break;

        default: // Party: faster pseudo-random showcase
            effects = party;
            count = sizeof(party) / sizeof(party[0]);
            strategy = 4u;
            seed = 0x50415254u;
            break;
    }

    uint64_t step = animation_collection_timing_step(
        t,
        collection,
        seed
    );
    unsigned selected = animation_collection_pick(step, count, strategy, seed);
    animation_collection_render_effect(i, pos, t, effects[selected]);
}

// --------------------------------------------------
// 246-255. Thematic collections
// --------------------------------------------------

static void animation_246(size_t i, float pos, double t) {
    animation_collection_render(i, pos, t, 0u);
}

static void animation_247(size_t i, float pos, double t) {
    animation_collection_render(i, pos, t, 1u);
}

static void animation_248(size_t i, float pos, double t) {
    animation_collection_render(i, pos, t, 2u);
}

static void animation_249(size_t i, float pos, double t) {
    animation_collection_render(i, pos, t, 3u);
}

static void animation_250(size_t i, float pos, double t) {
    animation_collection_render(i, pos, t, 4u);
}

static void animation_251(size_t i, float pos, double t) {
    animation_collection_render(i, pos, t, 5u);
}

static void animation_252(size_t i, float pos, double t) {
    animation_collection_render(i, pos, t, 6u);
}

static void animation_253(size_t i, float pos, double t) {
    animation_collection_render(i, pos, t, 7u);
}

static void animation_254(size_t i, float pos, double t) {
    animation_collection_render(i, pos, t, 8u);
}

static void animation_255(size_t i, float pos, double t) {
    animation_collection_render(i, pos, t, 9u);
}

// --------------------------------------------------
// Animation dispatcher
// --------------------------------------------------

static __attribute__((noinline)) void animation_led(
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
        
        case 25: animation_25(index, pos, t); break;
        case 26: animation_26(index, pos, t); break;
        case 27: animation_27(index, pos, t); break;
        case 28: animation_28(index, pos, t); break;
        case 29: animation_29(index, pos, t); break;
        case 30: animation_30(index, pos, t); break;
        case 31: animation_31(index, pos, t); break;
        case 32: animation_32(index, pos, t); break;
        case 33: animation_33(index, pos, t); break;
        case 34: animation_34(index, pos, t); break;
        case 35: animation_35(index, pos, t); break;
        case 36: animation_36(index, pos, t); break;
        case 37: animation_37(index, pos, t); break;
        case 38: animation_38(index, pos, t); break;
        case 39: animation_39(index, pos, t); break;
        case 40: animation_40(index, pos, t); break;
        case 41: animation_41(index, pos, t); break;
        case 42: animation_42(index, pos, t); break;
        case 43: animation_43(index, pos, t); break;
        case 44: animation_44(index, pos, t); break;
        case 45: animation_45(index, pos, t); break;
        case 46: animation_46(index, pos, t); break;
        case 47: animation_47(index, pos, t); break;
        case 48: animation_48(index, pos, t); break;
        case 49: animation_49(index, pos, t); break;

        case 50: animation_50(index, pos, t); break;
        case 51: animation_51(index, pos, t); break;
        case 52: animation_52(index, pos, t); break;
        case 53: animation_53(index, pos, t); break;
        case 54: animation_54(index, pos, t); break;
        case 55: animation_55(index, pos, t); break;
        case 56: animation_56(index, pos, t); break;
        case 57: animation_57(index, pos, t); break;
        case 58: animation_58(index, pos, t); break;
        case 59: animation_59(index, pos, t); break;
        case 60: animation_60(index, pos, t); break;
        case 61: animation_61(index, pos, t); break;
        case 62: animation_62(index, pos, t); break;
        case 63: animation_63(index, pos, t); break;
        case 64: animation_64(index, pos, t); break;
        case 65: animation_65(index, pos, t); break;
        case 66: animation_66(index, pos, t); break;
        case 67: animation_67(index, pos, t); break;
        case 68: animation_68(index, pos, t); break;
        case 69: animation_69(index, pos, t); break;
        case 70: animation_70(index, pos, t); break;
        case 71: animation_71(index, pos, t); break;
        case 72: animation_72(index, pos, t); break;
        case 73: animation_73(index, pos, t); break;
        case 74: animation_74(index, pos, t); break;

        case 75: animation_75(index, pos, t); break;
        case 76: animation_76(index, pos, t); break;
        case 77: animation_77(index, pos, t); break;
        case 78: animation_78(index, pos, t); break;
        case 79: animation_79(index, pos, t); break;
        case 80: animation_80(index, pos, t); break;
        case 81: animation_81(index, pos, t); break;
        case 82: animation_82(index, pos, t); break;
        case 83: animation_83(index, pos, t); break;
        case 84: animation_84(index, pos, t); break;
        case 85: animation_85(index, pos, t); break;
        case 86: animation_86(index, pos, t); break;
        case 87: animation_87(index, pos, t); break;
        case 88: animation_88(index, pos, t); break;
        case 89: animation_89(index, pos, t); break;
        case 90: animation_90(index, pos, t); break;
        case 91: animation_91(index, pos, t); break;
        case 92: animation_92(index, pos, t); break;
        case 93: animation_93(index, pos, t); break;
        case 94: animation_94(index, pos, t); break;
        case 95: animation_95(index, pos, t); break;
        case 96: animation_96(index, pos, t); break;
        case 97: animation_97(index, pos, t); break;
        case 98: animation_98(index, pos, t); break;
        case 99: animation_99(index, pos, t); break;

        case 100: animation_100(index, pos, t); break;
        case 101: animation_101(index, pos, t); break;
        case 102: animation_102(index, pos, t); break;
        case 103: animation_103(index, pos, t); break;
        case 104: animation_104(index, pos, t); break;
        case 105: animation_105(index, pos, t); break;
        case 106: animation_106(index, pos, t); break;
        case 107: animation_107(index, pos, t); break;
        case 108: animation_108(index, pos, t); break;
        case 109: animation_109(index, pos, t); break;
        case 110: animation_110(index, pos, t); break;
        case 111: animation_111(index, pos, t); break;
        case 112: animation_112(index, pos, t); break;
        case 113: animation_113(index, pos, t); break;
        case 114: animation_114(index, pos, t); break;
        case 115: animation_115(index, pos, t); break;
        case 116: animation_116(index, pos, t); break;
        case 117: animation_117(index, pos, t); break;
        case 118: animation_118(index, pos, t); break;
        case 119: animation_119(index, pos, t); break;
        case 120: animation_120(index, pos, t); break;
        case 121: animation_121(index, pos, t); break;
        case 122: animation_122(index, pos, t); break;
        case 123: animation_123(index, pos, t); break;
        case 124: animation_124(index, pos, t); break;

        case 125: animation_color_pair(index, t, 0); break;
        case 126: animation_color_pair(index, t, 1); break;
        case 127: animation_color_pair(index, t, 2); break;
        case 128: animation_color_pair(index, t, 3); break;
        case 129: animation_color_pair(index, t, 4); break;
        case 130: animation_color_pair(index, t, 5); break;
        case 131: animation_color_pair(index, t, 6); break;

        case 132: animation_color_pair(index, t, 7); break;
        case 133: animation_color_pair(index, t, 8); break;
        case 134: animation_color_pair(index, t, 9); break;
        case 135: animation_color_pair(index, t, 10); break;
        case 136: animation_color_pair(index, t, 11); break;
        case 137: animation_color_pair(index, t, 12); break;
        case 138: animation_color_pair(index, t, 13); break;

        case 139: animation_color_pair(index, t, 14); break;
        case 140: animation_color_pair(index, t, 15); break;
        case 141: animation_color_pair(index, t, 16); break;
        case 142: animation_color_pair(index, t, 17); break;
        case 143: animation_color_pair(index, t, 18); break;
        case 144: animation_color_pair(index, t, 19); break;
        case 145: animation_color_pair(index, t, 20); break;

        case 146: animation_color_pair(index, t, 21); break;
        case 147: animation_color_pair(index, t, 22); break;
        case 148: animation_color_pair(index, t, 23); break;
        case 149: animation_color_pair(index, t, 24); break;
        case 150: animation_color_pair(index, t, 25); break;
        case 151: animation_color_pair(index, t, 26); break;
        case 152: animation_color_pair(index, t, 27); break;

        case 153: animation_color_pair(index, t, 28); break;
        case 154: animation_color_pair(index, t, 29); break;
        case 155: animation_color_pair(index, t, 30); break;
        case 156: animation_color_pair(index, t, 31); break;
        case 157: animation_color_pair(index, t, 32); break;
        case 158: animation_color_pair(index, t, 33); break;
        case 159: animation_color_pair(index, t, 34); break;

        case 160: animation_color_pair(index, t, 35); break;
        case 161: animation_color_pair(index, t, 36); break;
        case 162: animation_color_pair(index, t, 37); break;
        case 163: animation_color_pair(index, t, 38); break;
        case 164: animation_color_pair(index, t, 39); break;
        case 165: animation_color_pair(index, t, 40); break;
        case 166: animation_color_pair(index, t, 41); break;

        case 167: animation_167(index, t); break;

        case 168: animation_168(index, pos, t); break;
        case 169: animation_169(index, pos, t); break;
        case 170: animation_170(index, pos, t); break;
        case 171: animation_171(index, pos, t); break;
        case 172: animation_172(index, pos, t); break;
        case 173: animation_173(index, pos, t); break;
        case 174: animation_174(index, pos, t); break;
        case 175: animation_175(index, pos, t); break;
        case 176: animation_176(index, pos, t); break;
        case 177: animation_177(index, pos, t); break;
        case 178: animation_178(index, pos, t); break;
        case 179: animation_179(index, pos, t); break;
        case 180: animation_180(index, pos, t); break;
        case 181: animation_181(index, pos, t); break;
        case 182: animation_182(index, pos, t); break;
        case 183: animation_183(index, pos, t); break;
        case 184: animation_184(index, pos, t); break;
        case 185: animation_185(index, pos, t); break;
        case 186: animation_186(index, pos, t); break;
        case 187: animation_187(index, pos, t); break;
        case 188: animation_188(index, pos, t); break;
        case 189: animation_189(index, pos, t); break;
        case 190: animation_190(index, pos, t); break;
        case 191: animation_191(index, pos, t); break;
        case 192: animation_192(index, pos, t); break;
        case 193: animation_193(index, pos, t); break;
        case 194: animation_194(index, pos, t); break;
        case 195: animation_195(index, pos, t); break;
        case 196: animation_196(index, pos, t); break;
        case 197: animation_197(index, pos, t); break;
        case 198: animation_198(index, pos, t); break;
        case 199: animation_199(index, pos, t); break;
        case 200: animation_200(index, pos, t); break;
        case 201: animation_201(index, pos, t); break;
        case 202: animation_202(index, pos, t); break;
        case 203: animation_203(index, pos, t); break;
        case 204: animation_204(index, pos, t); break;
        case 205: animation_205(index, pos, t); break;
        case 206: animation_206(index, pos, t); break;
        case 207: animation_207(index, pos, t); break;
        case 208: animation_208(index, pos, t); break;
        case 209: animation_209(index, pos, t); break;
        case 210: animation_210(index, pos, t); break;
        case 211: animation_211(index, pos, t); break;
        case 212: animation_212(index, pos, t); break;
        case 213: animation_213(index, pos, t); break;
        case 214: animation_214(index, pos, t); break;
        case 215: animation_215(index, pos, t); break;
        case 216: animation_216(index, pos, t); break;
        case 217: animation_217(index, pos, t); break;
        case 218: animation_218(index, pos, t); break;
        case 219: animation_219(index, pos, t); break;
        case 220: animation_220(index, pos, t); break;
        case 221: animation_221(index, pos, t); break;
        case 222: animation_222(index, pos, t); break;
        case 223: animation_223(index, pos, t); break;
        case 224: animation_224(index, pos, t); break;
        case 225: animation_225(index, pos, t); break;
        case 226: animation_226(index, pos, t); break;
        case 227: animation_227(index, pos, t); break;

        case 228: animation_228(index, pos, t); break;
        case 229: animation_229(index, pos, t); break;
        case 230: animation_230(index, pos, t); break;
        case 231: animation_231(index, pos, t); break;
        case 232: animation_232(index, pos, t); break;
        case 233: animation_233(index, pos, t); break;
        case 234: animation_234(index, pos, t); break;
        case 235: animation_235(index, pos, t); break;
        case 236: animation_236(index, pos, t); break;
        case 237: animation_237(index, pos, t); break;
        case 238: animation_238(index, pos, t); break;
        case 239: animation_239(index, pos, t); break;
        case 240: animation_240(index, pos, t); break;
        case 241: animation_241(index, pos, t); break;
        case 242: animation_242(index, pos, t); break;
        case 243: animation_243(index, pos, t); break;
        case 244: animation_244(index, pos, t); break;
        case 245: animation_245(index, pos, t); break;

        case 246: animation_246(index, pos, t); break;
        case 247: animation_247(index, pos, t); break;
        case 248: animation_248(index, pos, t); break;
        case 249: animation_249(index, pos, t); break;
        case 250: animation_250(index, pos, t); break;
        case 251: animation_251(index, pos, t); break;
        case 252: animation_252(index, pos, t); break;
        case 253: animation_253(index, pos, t); break;
        case 254: animation_254(index, pos, t); break;
        case 255: animation_255(index, pos, t); break;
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
