#include "color.h"

uint32_t color_pack(uint8_t red, uint8_t green, uint8_t blue) {
    return (red << 16) | (green << 8) | blue;
}

uint32_t color_hsv(uint8_t hue, uint8_t saturation, uint8_t value) {
    uint8_t region = hue / 43;
    uint8_t remainder = (hue - (region * 43)) * 6;
    uint8_t p = (value * (255 - saturation)) >> 8;
    uint8_t q = (value * (255 - ((saturation * remainder) >> 8))) >> 8;
    uint8_t t = (value * (255 - ((saturation * (255 - remainder)) >> 8))) >> 8;

    switch (region) {
        case 0:
            return color_pack(value, t, p);
            
        case 1:
            return color_pack(q, value, p);

        case 2:
            return color_pack(p, value, t);

        case 3:
            return color_pack(p, q, value);

        case 4:
            return color_pack(t, p, value);

        default:
            return color_pack(value, p, q);
    }
}

uint8_t color_getRed(uint32_t color) {
    return (color >> 16) & 0xFF;
}

uint8_t color_getGreen(uint32_t color) {
    return (color >> 8) & 0xFF;
}

uint8_t color_getBlue(uint32_t color) {
    return color & 0xFF;
}

void color_getHSV(uint32_t color, uint8_t *h, uint8_t *s, uint8_t *v) {
    uint8_t r = color_getRed(color);
    uint8_t g = color_getGreen(color);
    uint8_t b = color_getBlue(color);

    uint8_t max = r;
    uint8_t min = r;

    if (g > max) max = g;
    if (b > max) max = b;

    if (g < min) min = g;
    if (b < min) min = b;

    uint8_t delta = max - min;

    *v = max;

    if (max == 0) {
        *s = 0;
        *h = 0;
        return;
    }

    *s = (delta * 255) / max;

    if (delta == 0) {
        *h = 0;
        return;
    }

    int hue;

    if (max == r) {
        hue = 0 + (60 * (g - b)) / delta;
    } else if (max == g) {
        hue = 120 + (60 * (b - r)) / delta;
    } else {
        hue = 240 + (60 * (r - g)) / delta;
    }

    if (hue < 0)
        hue += 360;

    *h = (hue * 255) / 360;
}

uint8_t color_getHue(uint32_t color) {
    uint8_t ret;
    uint8_t stub;
    color_getHSV(color, &ret, &stub, &stub);
    return ret;
}

uint8_t color_getSaturation(uint32_t color) {
    uint8_t ret;
    uint8_t stub;
    color_getHSV(color, &stub, &ret, &stub);
    return ret;
}

uint8_t color_getValue(uint32_t color) {
    uint8_t ret;
    uint8_t stub;
    color_getHSV(color, &stub, &stub, &ret);
    return ret;
}

uint32_t color_combine(float v, uint32_t color1, uint32_t color2) {
    float r1 = color_getRed(color1);
    float g1 = color_getGreen(color1);
    float b1 = color_getBlue(color1);

    float r2 = color_getRed(color2);
    float g2 = color_getGreen(color2);
    float b2 = color_getBlue(color2);

    return color_pack(
        r1 + v * (r2 - r1),
        g1 + v * (g2 - g1),
        b1 + v * (b2 - b1)
    );
}
