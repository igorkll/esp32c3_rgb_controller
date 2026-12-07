#include "main.h"
#include "ledstrip.h"
#include "engine.h"
#include "wifi.h"
#include "filesystem.h"
#include "animations.h"

static const char* TAG = "esp32c3_rgb_controller";

config_t currentConfig;
static nvs_handle_t nvs;

static const char* config_path = "/data/config";

static config_t defaultConfig = {
    .led_count = DEFAULT_LED_COUNT,
    .led_light = DEFAULT_LIGHT_LEVEL,
    .led_state = true,
    .engine_state = Engine_state_off,
    .engine_reset_counter = 0,

    .animation_speed = 500,
    .animation_light = 255,
    .animation_scale = 1000,

    .primary_color = {0, 0, 0},

    .music_enabled = true,
    .music_index = 0,
    .music_volume = 127,

    .global_animation_enabled = DEFAULT_GLOBAL_ANIMATION_ENABLED
};

static SemaphoreHandle_t update_ledstrip_mutex = NULL;
static SemaphoreHandle_t update_engine_mutex = NULL;

static tsgl_sound current_music;
static bool current_music_loaded = false;

static void wait(float milliseconds) {
    uint32_t ticks = milliseconds / portTICK_PERIOD_MS;
    if (ticks < 1) ticks = 1;
    vTaskDelay(ticks);
}

static void boot_button_init() {
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << BOOT_BUTTON_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
}

static bool boot_button_is_pressed() {
    return gpio_get_level(BOOT_BUTTON_GPIO) == 0;
}

static void service_buttons_check() {
    if (boot_button_is_pressed()) {
        ESP_LOGE(TAG, "reset settings...");
        filesystem_init();
        remove(config_path);

        ESP_LOGE(TAG, "try show reset process");
        if (update_ledstrip_mutex) {
            xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
            ledstrip_setLight(16);
            for (size_t i = 0; i < 3; i++) {
                ledstrip_clear(255, 0, 0);
                ledstrip_flush();
                wait(500);

                ledstrip_clear(255, 255, 0);
                ledstrip_flush();
                wait(500);
            }

            ledstrip_clear(0, 0, 0);
            ledstrip_flush();
            xSemaphoreGive(update_ledstrip_mutex);
        }

        ESP_LOGE(TAG, "reboot");
        esp_restart();
        while (true) wait(1000);
    }
}

static void nvs_init() {
    esp_err_t ret = nvs_flash_init();
    if (ret != ESP_OK) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_open("nvs", NVS_READWRITE, &nvs));
}

static int atoi_with_limit(const char* str, int max_length) {
    long result = 0;
    int sign = 1;
    int i = 0;

    if (str[i] == '-' || str[i] == '+') {
        sign = (str[i] == '-') ? -1 : 1;
        i++;
    }

    for (int length = 0; length < max_length && str[i] >= '0' && str[i] <= '9'; i++, length++) {
        result = result * 10 + (str[i] - '0');

        if (result * sign > INT_MAX) {
            return INT_MAX;
        }
        if (result * sign < INT_MIN) {
            return INT_MIN;
        }
    }

    return (int)(result * sign);
}

static void set_wifi_ssid(const char* ssid) {
    strncpy(currentConfig.wifi_ssid, ssid, WIFI_MAX_SSID_LEN - 1);
    currentConfig.wifi_ssid[WIFI_MAX_SSID_LEN - 1] = '\0';
}

static void set_wifi_passwd(const char* passwd) {
    strncpy(currentConfig.wifi_passwd, passwd, WIFI_MAX_PASSWD_LEN - 1);
    currentConfig.wifi_passwd[WIFI_MAX_PASSWD_LEN - 1] = '\0';
}

static uint32_t calc_checksum(config_t* conf) {
    uint8_t* ptr = (uint8_t*)conf;
    uint32_t checksum = 0;
    for (size_t i = 0; i < (sizeof(config_t) - sizeof(uint32_t)); i++) {
        checksum += (ptr[i] * (i + 1));
    }
    return checksum;
}

static void load_def_config() {
    memset(&currentConfig, 0, sizeof(config_t));

    for (size_t i = 0; i < DEFAULT_LED_COUNT; i++) {
        defaultConfig.animation_enabled[i] = DEFAULT_ANIMATION_ENABLED;
        defaultConfig.animation_mode[i] = DEFAULT_ANIMATION_MODE;
    }

    memcpy(&currentConfig, &defaultConfig, sizeof(config_t));
    set_wifi_ssid(WIFI_NAME);
    set_wifi_passwd(WIFI_PASSWORD);
    ESP_LOGI(TAG, "loaded default config!");
}

static void load_config() {
    ESP_LOGI(TAG, "loading config...");
    FILE* file = fopen(config_path, "rb");
    if (file) {
        size_t readed_bytes = fread(&currentConfig, 1, sizeof(config_t), file);
        fclose(file);

        if (readed_bytes != sizeof(config_t) || calc_checksum(&currentConfig) != currentConfig.checksum) {
            ESP_LOGI(TAG, "checksum invalid!");
            load_def_config();
        } else {
            ESP_LOGI(TAG, "config loaded!");
        }
    } else {
        load_def_config();
    }
}

static void save_config() {
    if (current_music_loaded) tsgl_sound_stop(&current_music);
    ESP_LOGI(TAG, "saving config...");
    FILE* file = fopen(config_path, "wb");
    if (file) {
        currentConfig.checksum = calc_checksum(&currentConfig);
        fwrite(&currentConfig, 1, sizeof(config_t), file);
        fclose(file);
        ESP_LOGI(TAG, "config saved!");
    } else {
        ESP_LOGE(TAG, "failed to save config");
    }
    if (current_music_loaded) tsgl_sound_play(&current_music);
}

static void deadlock() {
    while (true) {
        service_buttons_check();
        wait(100);
    }
}

static time_t time_ms() {
    return esp_timer_get_time() / 1000;
}

// ---------------------------------- engine control

static time_t engine_enabled_time = 0;
static bool engine_enabled_time_en = false;

static void engine_before_first_run_check() {
    if (currentConfig.engine_reset_counter >= AUTO_ENGINE_OFF_CRASH_COUNT) {
        ESP_LOGI(TAG, "update engine: engine disabled by counter: %i", currentConfig.engine_reset_counter);
        currentConfig.engine_state = Engine_state_off;
        currentConfig.engine_reset_counter = 0;
        engine_enabled_time = 0;
        engine_enabled_time_en = false;
        save_config();
    }
}

static void update_engine_state() {
    ESP_LOGI(TAG, "update engine state");

    switch (currentConfig.engine_state) {
        case Engine_state_off:
            ESP_LOGI(TAG, "update engine: off");
            if (currentConfig.engine_reset_counter > 0) {
                engine_enabled_time = 0;
                engine_enabled_time_en = false;
                currentConfig.engine_reset_counter = 0;
                save_config();
                ESP_LOGI(TAG, "update engine: engine_reset_counter reseted (engine disabled by user)");
            }
            engine_setState(false);
            break;

        case Engine_state_on:
            ESP_LOGI(TAG, "update engine: on");
            if (!engine_getState()) {
                currentConfig.engine_reset_counter++;
                engine_enabled_time = time_ms();
                engine_enabled_time_en = true;
                save_config();
                ESP_LOGI(TAG, "update engine: engine_reset_counter incremented: %i", currentConfig.engine_reset_counter);
            }
            engine_setState(true);
            break;
    }
}

static void callback_set_engine(void* user_ctx, char* content, size_t len) {
    currentConfig.engine_state = content[0];
    save_config();
    update_engine_state();
}


static void* callback_get_engine(void* user_ctx, char* content, size_t len, size_t* retsize) {
    *retsize = 1;
    uint8_t* ret = malloc(1);
    ret[0] = currentConfig.engine_state;
    return ret;
}

// ---------------------------------- led strip

static int16_t old_led_count = -1;

static void update_ledstrip_state() {
    if (currentConfig.led_count != old_led_count) {
        ledstrip_setLedsCount(currentConfig.led_count);
        if (old_led_count < 0) ledstrip_init();
        old_led_count = currentConfig.led_count;
    }

    if (currentConfig.led_state) {
        ledstrip_setLight(currentConfig.led_light);
        ledstrip_clear(currentConfig.primary_color[0], currentConfig.primary_color[1], currentConfig.primary_color[2]);

        if (currentConfig.separate_colors_enabled) {
            for (size_t i = 0; i < currentConfig.led_count; i++) {
                if (currentConfig.other_colors_overwrite[i]) {
                    size_t ii = i * 3;
                    ledstrip_setRGB(i, currentConfig.other_colors[ii], currentConfig.other_colors[ii + 1], currentConfig.other_colors[ii + 2]);
                }
            }
        }

        if (currentConfig.global_animation_enabled) {
            animation_process();
        }
    } else {
        ledstrip_setLight(0);
        ledstrip_clear(0, 0, 0);
    }

    ledstrip_flush();
}

static void callback_set_enabled(void* user_ctx, char* content, size_t len) {
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.led_state = content[0];
    ESP_LOGI(TAG, "set enabled: %i", currentConfig.led_state);
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static void* callback_get_enabled(void* user_ctx, char* content, size_t len, size_t* retsize) {
    ESP_LOGI(TAG, "get enabled: %i", currentConfig.led_state);
    *retsize = 1;
    uint8_t* ret = malloc(1);
    ret[0] = currentConfig.led_state;
    return ret;
}

static void callback_set_light(void* user_ctx, char* content, size_t len) {
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.led_light = content[0];
    ESP_LOGI(TAG, "set light: %i", currentConfig.led_light);
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static void callback_set_light_and_save(void* user_ctx, char* content, size_t len) {
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.led_light = content[0];
    ESP_LOGI(TAG, "set light: %i", currentConfig.led_light);
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static void* callback_get_light(void* user_ctx, char* content, size_t len, size_t* retsize) {
    ESP_LOGI(TAG, "get light: %i", currentConfig.led_light);
    *retsize = 1;
    uint8_t* ret = malloc(1);
    ret[0] = currentConfig.led_light;
    return ret;
}

static void set_primary_color(void* user_ctx, char* content, size_t len) {
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    for (size_t i = 0; i < 3; i++) {
        currentConfig.primary_color[i] = content[i];
    }
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static void* callback_get_primary_color(void* user_ctx, char* content, size_t len, size_t* retsize) {
    *retsize = 3;
    uint8_t* ret = malloc(3);
    for (size_t i = 0; i < 3; i++) {
        ret[i] = currentConfig.primary_color[i];
    }
    return ret;
}

// ---------------------------------- separate colors

static void reset_separate_colors_from(size_t fromIdx) {
    for (size_t i = fromIdx; i < MAX_LED_COUNT; i++) {
        currentConfig.other_colors_overwrite[i] = false;
        
        size_t ii = i * 3;
        currentConfig.other_colors[ii] = 0;
        currentConfig.other_colors[ii+1] = 0;
        currentConfig.other_colors[ii+2] = 0;
    }
}

static void reset_animation_mode_from(size_t fromIdx) {
    for (size_t i = fromIdx; i < MAX_LED_COUNT; i++) {
        currentConfig.animation_enabled[i] = DEFAULT_ANIMATION_ENABLED;
        currentConfig.animation_mode[i] = DEFAULT_ANIMATION_MODE;
    }
}

static void callback_set_led_count_and_save(void* user_ctx, char* content, size_t len) {
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    ledstrip_clear(0, 0, 0);
    ledstrip_flush();

    currentConfig.led_count = content[0];
    ESP_LOGI(TAG, "set led count: %i, %i", currentConfig.led_count, MAX_LED_COUNT);
    
    if (currentConfig.led_count > MAX_LED_COUNT) currentConfig.led_count = MAX_LED_COUNT;
    reset_separate_colors_from(currentConfig.led_count);
    reset_animation_mode_from(currentConfig.led_count);
    
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static void* callback_get_led_count(void* user_ctx, char* content, size_t len, size_t* retsize) {
    ESP_LOGI(TAG, "get led count: %i, %i", currentConfig.led_count, MAX_LED_COUNT);
    *retsize = 2;
    uint8_t* ret = malloc(2);
    ret[0] = currentConfig.led_count;
    ret[1] = MAX_LED_COUNT;
    return ret;
}

static void callback_set_separate_enabled(void* user_ctx, char* content, size_t len) {
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.separate_colors_enabled = content[0];
    ESP_LOGI(TAG, "set separate enabled: %i", currentConfig.separate_colors_enabled);
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static void* callback_get_separate_enabled(void* user_ctx, char* content, size_t len, size_t* retsize) {
    ESP_LOGI(TAG, "get separate enabled: %i", currentConfig.separate_colors_enabled);
    *retsize = 1;
    uint8_t* ret = malloc(1);
    ret[0] = currentConfig.separate_colors_enabled;
    return ret;
}

static void animation_callback(TimerHandle_t timer) {
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    animation_tick();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static TimerHandle_t animationTimer;

static void update_animation_state() {
    if (!animationTimer) {
        animationTimer = xTimerCreate(
            NULL,
            pdMS_TO_TICKS(ANIMATION_TIMER_PERIOD),
            pdTRUE,
            NULL,
            animation_callback
        );
    }

    BaseType_t r;
    if (currentConfig.global_animation_enabled) {
        r = xTimerStart(animationTimer, FREERTOS_BLOCKTIME);
        if (r != pdPASS) ESP_LOGE(TAG, "xTimerStart failed: %i", (int)r);
    } else {
        r = xTimerStop(animationTimer, FREERTOS_BLOCKTIME);
        if (r != pdPASS) ESP_LOGE(TAG, "xTimerStop failed: %i", (int)r);
    }
}

static void callback_set_animation_enabled(void* user_ctx, char* content, size_t len) {
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.global_animation_enabled = content[0];
    ESP_LOGI(TAG, "set animation enabled: %i", currentConfig.global_animation_enabled);
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
    update_animation_state();
}

static void* callback_get_animation_enabled(void* user_ctx, char* content, size_t len, size_t* retsize) {
    ESP_LOGI(TAG, "get animation enabled: %i", currentConfig.global_animation_enabled);
    *retsize = 1;
    uint8_t* ret = malloc(1);
    ret[0] = currentConfig.global_animation_enabled;
    return ret;
}

static void callback_reset_separate_all(void* user_ctx, char* content, size_t len) {
    ESP_LOGI(TAG, "reset separate all");
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.separate_colors_enabled = false;
    reset_separate_colors_from(0);
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static void callback_set_separate_color(void* user_ctx, char* content, size_t len) {
    size_t idx = content[0];
    bool en = content[1];
    uint8_t colR = content[2];
    uint8_t colG = content[3];
    uint8_t colB = content[4];
    ESP_LOGI(TAG, "set separate color (%i, %i): %i %i %i", idx, en, colR, colG, colB);

    size_t idx3 = idx * 3;

    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.other_colors_overwrite[idx] = en;
    currentConfig.other_colors[idx3 + 0] = colR;
    currentConfig.other_colors[idx3 + 1] = colG;
    currentConfig.other_colors[idx3 + 2] = colB;

    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static void* callback_get_separate_all(void* user_ctx, char* content, size_t len, size_t* retsize) {
    ESP_LOGI(TAG, "get separate all");
    size_t allocSize = 1 + currentConfig.led_count + (currentConfig.led_count * 3);
    char* ret = malloc(allocSize);
    ret[0] = currentConfig.led_count;
    
    for (size_t i = 0; i < currentConfig.led_count; i++) {
        ret[1 + i] = currentConfig.other_colors_overwrite[i];
    }

    for (size_t i = 0; i < currentConfig.led_count; i++) {
        size_t i2 = 1 + currentConfig.led_count + (i * 3);
        for (size_t i3 = 0; i3 < 3; i3++) {
            ret[i2 + i3] = currentConfig.other_colors[(i * 3) + i3];
        }
    }

    *retsize = allocSize;
    return ret;
}

// ---------------------------------- sound control

static tsgl_sound_output* sound_output = NULL;

static void sound_init() {
    tsgl_sound_enableGlobalTimer(SOUND_GLOBAL_TIMER_FREQ, MAX_SOUNDS_COUNT);
    sound_output = tsgl_sound_newLedcOutput(PIN_SPEAKER);
}

static void sound_disable() {
    tsgl_sound_force_enable_output = false;
    if (current_music_loaded) {
        tsgl_sound_free(&current_music);
        current_music_loaded = false;
    }
}

static float music_list_volume_mul[] = {2, 1, 3, 6};

static void sound_updateParameters() {
    tsgl_sound_setVolume(&current_music, VOLUME * music_list_volume_mul[currentConfig.music_index] * ((currentConfig.music_volume / 255.0) * 2.0));
}

static void sound_enable() {
    sound_disable();
    tsgl_sound_force_enable_output = true;

    char path[MAX_PATH_LEN];
    tsgl_funcs_slnprintf(path, MAX_PATH_LEN, "/storage/music/%i.pcm", currentConfig.music_index);

    tsgl_sound_load_pcmEx(&current_music, SOUND_BUFFER_SIZE, 0, path, MUSIC_SAMPLERATE, 1, 1, PCM_FORMAT, USE_SOUND_DOUBLE_BUFFER);
    tsgl_sound_setLoop(&current_music, true);
    tsgl_sound_setOutputs(&current_music, &sound_output, 1, false);
    sound_updateParameters();
    tsgl_sound_play(&current_music);

    current_music_loaded = true;
}

static int _music_index = -1;

static void sound_update() {
    if (currentConfig.music_enabled) {
        if (currentConfig.music_index != _music_index) {
            sound_enable();
            _music_index = currentConfig.music_index;
        } else {
            sound_updateParameters();
        }
    } else {
        sound_disable();
        _music_index = -1;
    }
}

static void callback_set_music_enable(void* user_ctx, char* content, size_t len) {
    bool enable = content[0];
    ESP_LOGI(TAG, "set music enable: %i", (int)enable);
    currentConfig.music_enabled = enable;
    save_config();
    sound_update();
}

static void callback_set_music_index(void* user_ctx, char* content, size_t len) {
    uint8_t index = content[0];
    ESP_LOGI(TAG, "set music index: %i", (int)index);
    currentConfig.music_index = index;
    save_config();
    sound_update();
}

static void* callback_get_music_enable(void* user_ctx, char* content, size_t len, size_t* retsize) {
    bool enable = currentConfig.music_enabled;
    ESP_LOGI(TAG, "get music enable: %i", (int)enable);
    
    uint8_t* ret = malloc(1);
    ret[0] = enable;
    *retsize = 1;
    return ret;
}

static void* callback_get_music_index(void* user_ctx, char* content, size_t len, size_t* retsize) {
    uint8_t index = currentConfig.music_index;
    ESP_LOGI(TAG, "get music index: %i", (int)index);
    
    uint8_t* ret = malloc(1);
    ret[0] = index;
    *retsize = 1;
    return ret;
}

static void callback_set_music_volume(void* user_ctx, char* content, size_t len) {
    uint8_t volume = content[0];
    ESP_LOGI(TAG, "set music volume: %i", (int)volume);
    currentConfig.music_volume = volume;
    sound_update();
}

static void callback_set_music_volume_and_save(void* user_ctx, char* content, size_t len) {
    uint8_t volume = content[0];
    ESP_LOGI(TAG, "set music volume and save: %i", (int)volume);
    currentConfig.music_volume = volume;
    save_config();
    sound_update();
}

static void* callback_get_music_volume(void* user_ctx, char* content, size_t len, size_t* retsize) {
    uint8_t volume = currentConfig.music_volume;
    ESP_LOGI(TAG, "get music volume: %i", (int)volume);
    
    uint8_t* ret = malloc(1);
    ret[0] = volume;
    *retsize = 1;
    return ret;
}

// ---------------------------------- animation control

static void callback_reset_animation_all(void* user_ctx, char* content, size_t len) {
    ESP_LOGI(TAG, "reset animation all");
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.global_animation_enabled = DEFAULT_GLOBAL_ANIMATION_ENABLED;
    reset_animation_mode_from(0);
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static void callback_set_animation_mode(void* user_ctx, char* content, size_t len) {
    size_t idx = content[0];
    bool en = content[1];
    uint8_t mode = content[2];
    ESP_LOGI(TAG, "set animation mode (%i, %i): %i", idx, en, mode);

    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.animation_enabled[idx] = en;
    currentConfig.animation_mode[idx] = mode;

    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
}

static void* callback_get_animation_all(void* user_ctx, char* content, size_t len, size_t* retsize) {
    ESP_LOGI(TAG, "get animation all");
    size_t allocSize = 1 + currentConfig.led_count + currentConfig.led_count;
    char* ret = malloc(allocSize);
    ret[0] = currentConfig.led_count;
    
    for (size_t i = 0; i < currentConfig.led_count; i++) {
        ret[1 + i] = currentConfig.animation_enabled[i];
    }

    for (size_t i = 0; i < currentConfig.led_count; i++) {
        ret[1 + currentConfig.led_count + i] = currentConfig.animation_mode[i];
    }

    *retsize = allocSize;
    return ret;
}

static void callback_set_animation_all_en(void* user_ctx, char* content, size_t len) {
    bool enable = content[0];
    ESP_LOGI(TAG, "set animation all en: %i", enable);

    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    for (size_t i = 0; i < currentConfig.led_count; i++) {
        currentConfig.animation_enabled[i] = enable;
    }

    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
    update_animation_state();
}

static void callback_set_animation_all_mode(void* user_ctx, char* content, size_t len) {
    uint8_t mode = content[0];
    ESP_LOGI(TAG, "set animation all mode: %i", mode);

    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    for (size_t i = 0; i < currentConfig.led_count; i++) {
        currentConfig.animation_mode[i] = mode;
    }

    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
    update_animation_state();
}



static void callback_set_animation_speed(void* user_ctx, char* content, size_t len) {
    int speed = atoi_with_limit(content, len);
    ESP_LOGI(TAG, "set animation speed: %i", speed);
    
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.animation_speed = speed;
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
    update_animation_state();
}

static void callback_set_animation_speed_and_save(void* user_ctx, char* content, size_t len) {
    int speed = atoi_with_limit(content, len);
    ESP_LOGI(TAG, "set animation speed and save: %i", speed);
    
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.animation_speed = speed;
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
    update_animation_state();
}

static void* callback_get_animation_speed(void* user_ctx, char* content, size_t len, size_t* retsize) {
    int speed = currentConfig.animation_speed;
    ESP_LOGI(TAG, "get animation speed: %i", speed);

    char* ret = malloc(17);
    itoa(speed, ret, 10);
    *retsize = strlen(ret);
    return ret;
}




static void callback_set_animation_scale(void* user_ctx, char* content, size_t len) {
    int scale = atoi_with_limit(content, len);
    ESP_LOGI(TAG, "set animation scale: %i", scale);
    
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.animation_scale = scale;
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
    update_animation_state();
}

static void callback_set_animation_scale_and_save(void* user_ctx, char* content, size_t len) {
    int scale = atoi_with_limit(content, len);
    ESP_LOGI(TAG, "set animation scale and save: %i", scale);
    
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.animation_scale = scale;
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
    update_animation_state();
}

static void* callback_get_animation_scale(void* user_ctx, char* content, size_t len, size_t* retsize) {
    int scale = currentConfig.animation_scale;
    ESP_LOGI(TAG, "get animation scale: %i", scale);

    char* ret = malloc(17);
    itoa(scale, ret, 10);
    *retsize = strlen(ret);
    return ret;
}



static void callback_set_animation_light(void* user_ctx, char* content, size_t len) {
    uint8_t light = content[0];
    ESP_LOGI(TAG, "set animation light: %i", (int)light);
    
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.animation_light = light;
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
    update_animation_state();
}

static void callback_set_animation_light_and_save(void* user_ctx, char* content, size_t len) {
    uint8_t light = content[0];
    ESP_LOGI(TAG, "set animation light and save: %i", (int)light);
    
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.animation_light = light;
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
    update_animation_state();
}

static void* callback_get_animation_light(void* user_ctx, char* content, size_t len, size_t* retsize) {
    uint8_t light = currentConfig.animation_light;
    ESP_LOGI(TAG, "get animation light: %i", (int)light);

    char* ret = malloc(1);
    ret[0] = light;
    *retsize = 1;
    return ret;
}











static void callback_set_animation_reverse(void* user_ctx, char* content, size_t len) {
    bool reverse = content[0];
    ESP_LOGI(TAG, "set animation reverse: %i", (int)reverse);
    
    xSemaphoreTake(update_ledstrip_mutex, portMAX_DELAY);
    currentConfig.animation_reverse = reverse;
    save_config();
    update_ledstrip_state();
    xSemaphoreGive(update_ledstrip_mutex);
    update_animation_state();
}

static void* callback_get_animation_reverse(void* user_ctx, char* content, size_t len, size_t* retsize) {
    bool reverse = currentConfig.animation_reverse;
    ESP_LOGI(TAG, "get animation reverse: %i", (int)reverse);

    char* ret = malloc(1);
    ret[0] = reverse;
    *retsize = 1;
    return ret;
}


// ---------------------------------- wifi control

static bool apply_wifi_changes = false;
static time_t apply_wifi_changes_time = 0;
static char* change_ssid = NULL;
static char* change_passwd = NULL;
static const char* ret_str = NULL;

static void callback_change_ssid(void* user_ctx, char* content, size_t len) {
    if (change_ssid) {
        ret_str = "Error 8";
    } else if (len >= WIFI_MAX_SSID_LEN) {
        ret_str = "the network name cannot be more than 31 bytes";
    } else if (len == 0) {
        ret_str = "the network name cannot be empty";
    } else {
        change_ssid = malloc(len + 1);
        memcpy(change_ssid, content, len);
        change_ssid[len] = '\0';
    }

    ESP_LOGI(TAG, "change ssid: %i, %s", len, change_ssid ? change_ssid : "(null)");
}

static void callback_change_password(void* user_ctx, char* content, size_t len) {
    if (change_passwd) {
        ret_str = "Error 8";
    } else if (len >= WIFI_MAX_PASSWD_LEN) {
        ret_str = "the network password cannot be more than 63 bytes";
    } else if (len < 8 && len > 0) {
        ret_str = "the password must be either empty or at least 8 characters long";
    } else {
        change_passwd = malloc(len + 1);
        if (len > 0) memcpy(change_passwd, content, len);
        change_passwd[len] = '\0';
    }

    ESP_LOGI(TAG, "change password: %i, %s", len, change_passwd ? change_passwd : "(null)");
}

static void* callback_apply_wifi_changes(void* user_ctx, char* content, size_t len, size_t* retsize) {
    if (!ret_str) {
        apply_wifi_changes = true;
        apply_wifi_changes_time = time_ms();
        ret_str = "OK";
    } else {
        if (change_ssid) {
            free(change_ssid);
            change_ssid = NULL;
        }

        if (change_passwd) {
            free(change_passwd);
            change_passwd = NULL;
        }
        
        apply_wifi_changes = false;
    }

    ESP_LOGI(TAG, "apply wifi changes: %i, %s, %s, %s", (int)apply_wifi_changes, ret_str ? ret_str : "(null)", change_ssid ? change_ssid : "(null)", change_passwd ? change_passwd : "(null)");

    size_t _retsize = strlen(ret_str);
    void* ret = malloc(_retsize);
    memcpy(ret, ret_str, _retsize);
    *retsize = _retsize;
    ret_str = NULL;
    return ret;
}

static void* callback_get_ssid(void* user_ctx, char* content, size_t len, size_t* retsize) {
    ESP_LOGI(TAG, "get ssid: %s", currentConfig.wifi_ssid);
    size_t _retsize = strlen(currentConfig.wifi_ssid);
    void* ret = malloc(_retsize);
    memcpy(ret, currentConfig.wifi_ssid, _retsize);
    *retsize = _retsize;
    return ret;
}

// ---------------------------------- main

void app_main() {
    boot_button_init();
    service_buttons_check();

    update_ledstrip_mutex = xSemaphoreCreateMutex();
    if (update_ledstrip_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create update_ledstrip_mutex");
        deadlock();
    }

    update_engine_mutex = xSemaphoreCreateMutex();
    if (update_engine_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create update_engine_mutex");
        deadlock();
    }

    if (!filesystem_init()) {
        ESP_LOGE(TAG, "failed to init filesystem");
        deadlock();
    }

    sound_init();
    
    nvs_init();
    load_config();

    update_ledstrip_state();
    update_animation_state();

    engine_init();
    engine_before_first_run_check();
    update_engine_state();

    wifi_init();
    
    wifi_attachCallback_post("/set_enabled", callback_set_enabled, NULL);
    wifi_attachCallback_get_binary("/get_enabled", callback_get_enabled, NULL);

    wifi_attachCallback_post("/set_light", callback_set_light, NULL);
    wifi_attachCallback_post("/set_light_and_save", callback_set_light_and_save, NULL);
    wifi_attachCallback_get_binary("/get_light", callback_get_light, NULL);

    wifi_attachCallback_post("/set_primary_color", set_primary_color, NULL);
    wifi_attachCallback_get_binary("/get_primary_color", callback_get_primary_color, NULL);

    wifi_attachCallback_post("/set_engine", callback_set_engine, NULL);
    wifi_attachCallback_get_binary("/get_engine", callback_get_engine, NULL);

    wifi_attachCallback_post("/set_led_count_and_save", callback_set_led_count_and_save, NULL);
    wifi_attachCallback_get_binary("/get_led_count", callback_get_led_count, NULL);

    wifi_attachCallback_post("/set_separate_enabled", callback_set_separate_enabled, NULL);
    wifi_attachCallback_get_binary("/get_separate_enabled", callback_get_separate_enabled, NULL);

    wifi_attachCallback_post("/set_animation_enabled", callback_set_animation_enabled, NULL);
    wifi_attachCallback_get_binary("/get_animation_enabled", callback_get_animation_enabled, NULL);
    
    wifi_attachCallback_post("/set_separate_color", callback_set_separate_color, NULL);
    wifi_attachCallback_post("/reset_separate_all", callback_reset_separate_all, NULL);
    wifi_attachCallback_get_binary("/get_separate_all", callback_get_separate_all, NULL);

    wifi_attachCallback_post("/set_animation_mode", callback_set_animation_mode, NULL);
    wifi_attachCallback_post("/reset_animation_all", callback_reset_animation_all, NULL);
    wifi_attachCallback_get_binary("/get_animation_all", callback_get_animation_all, NULL);

    wifi_attachCallback_post("/change_ssid", callback_change_ssid, NULL);
    wifi_attachCallback_post("/change_password", callback_change_password, NULL);
    wifi_attachCallback_get("/apply_wifi_changes", callback_apply_wifi_changes, NULL);
    wifi_attachCallback_get("/get_ssid", callback_get_ssid, NULL);

    wifi_attachCallback_post("/set_animation_all_en", callback_set_animation_all_en, NULL);
    wifi_attachCallback_post("/set_animation_all_mode", callback_set_animation_all_mode, NULL);

    wifi_attachCallback_post("/set_animation_speed", callback_set_animation_speed, NULL);
    wifi_attachCallback_post("/set_animation_speed_and_save", callback_set_animation_speed_and_save, NULL);
    wifi_attachCallback_get("/get_animation_speed", callback_get_animation_speed, NULL);

    wifi_attachCallback_post("/set_animation_scale", callback_set_animation_scale, NULL);
    wifi_attachCallback_post("/set_animation_scale_and_save", callback_set_animation_scale_and_save, NULL);
    wifi_attachCallback_get("/get_animation_scale", callback_get_animation_scale, NULL);

    wifi_attachCallback_post("/set_animation_light", callback_set_animation_light, NULL);
    wifi_attachCallback_post("/set_animation_light_and_save", callback_set_animation_light_and_save, NULL);
    wifi_attachCallback_get_binary("/get_animation_light", callback_get_animation_light, NULL);

    wifi_attachCallback_post("/set_animation_reverse", callback_set_animation_reverse, NULL);
    wifi_attachCallback_get_binary("/get_animation_reverse", callback_get_animation_reverse, NULL);

    wifi_attachCallback_post("/set_music_enable", callback_set_music_enable, NULL);
    wifi_attachCallback_post("/set_music_index", callback_set_music_index, NULL);
    wifi_attachCallback_get_binary("/get_music_enable", callback_get_music_enable, NULL);
    wifi_attachCallback_get_binary("/get_music_index", callback_get_music_index, NULL);

    wifi_attachCallback_post("/set_music_volume", callback_set_music_volume, NULL);
    wifi_attachCallback_post("/set_music_volume_and_save", callback_set_music_volume_and_save, NULL);
    wifi_attachCallback_get_binary("/get_music_volume", callback_get_music_volume, NULL);

    sound_update();

    while (true) {
        service_buttons_check();

        if (apply_wifi_changes && time_ms() - apply_wifi_changes_time >= APPLY_WIFI_SETTINGS_DELAY) {
            apply_wifi_changes = false;

            ESP_LOGI(TAG, "apply_wifi_changes: %s, %s", change_ssid ? change_ssid : "(null)", change_passwd ? change_passwd : "(null)");

            if (change_ssid) {
                set_wifi_ssid(change_ssid);
                free(change_ssid);
                change_ssid = NULL;
            }

            if (change_passwd) {
                set_wifi_passwd(change_passwd);
                free(change_passwd);
                change_passwd = NULL;
            }

            ESP_LOGI(TAG, "new settings: %s, %s", currentConfig.wifi_ssid, currentConfig.wifi_passwd);

            save_config();
            wifi_reloadSettings();
        }

        if (currentConfig.engine_reset_counter > 0 && engine_enabled_time_en && time_ms() - engine_enabled_time >= AUTO_ENGINE_OFF_RESET_TIME_MS) {
            ESP_LOGI(TAG, "update engine: engine_reset_counter reseted (timeout): %i", currentConfig.engine_reset_counter);
            currentConfig.engine_reset_counter = 0;
            engine_enabled_time = 0;
            engine_enabled_time_en = false;
            save_config();
        }

        wait(100);
    }
}

