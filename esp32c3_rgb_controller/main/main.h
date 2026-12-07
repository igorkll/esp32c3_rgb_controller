#pragma once

#include "config.h"

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <limits.h>
#include <ctype.h>

#include <driver/spi_master.h>
#include <driver/gpio.h>
#include <esp_log.h>
#include <esp_err.h>
#include <esp_timer.h>
#include <nvs_flash.h>
#include <esp_system.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/timers.h>

#include <TSGL.h>
#include <TSGL_sound.h>
#include <TSGL_funcs.h>

typedef enum {
    Engine_state_off,
    Engine_state_on
} Engine_state;

typedef struct {
    uint8_t led_count;
    uint8_t led_light;
    bool led_state;
    Engine_state engine_state;
    uint8_t engine_reset_counter;

    uint8_t primary_color[3];
    uint8_t other_colors[MAX_LED_COUNT * 3];
    bool other_colors_overwrite[MAX_LED_COUNT];

    uint8_t animation_mode[MAX_LED_COUNT];
    bool animation_enabled[MAX_LED_COUNT];

    bool separate_colors_enabled;

    char wifi_ssid[WIFI_MAX_SSID_LEN];
    char wifi_passwd[WIFI_MAX_PASSWD_LEN];

    bool global_animation_enabled;

    uint16_t animation_speed;
    uint8_t animation_light;
    uint16_t animation_scale;
    bool animation_reverse;

    bool music_enabled;
    uint8_t music_index;
    uint8_t music_volume;

    uint32_t checksum;
} config_t;

extern config_t currentConfig;