#pragma once
#include "main.h"

uint32_t color_pack(uint8_t red, uint8_t green, uint8_t blue);
uint32_t color_hsv(uint8_t hue, uint8_t saturation, uint8_t value);
uint8_t color_getRed(uint32_t color);
uint8_t color_getGreen(uint32_t color);
uint8_t color_getBlue(uint32_t color);
void color_getHSV(uint32_t color, uint8_t *h, uint8_t *s, uint8_t *v);
uint8_t color_getHue(uint32_t color);
uint8_t color_getSaturation(uint32_t color);
uint8_t color_getValue(uint32_t color);
uint32_t color_combine(float v, uint32_t color1, uint32_t color2);
