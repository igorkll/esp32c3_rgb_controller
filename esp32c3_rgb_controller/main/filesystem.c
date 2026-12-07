#include <stdio.h>
#include <esp_err.h>
#include <esp_vfs.h>
#include <esp_spiffs.h>
#include "filesystem.h"

static bool fs_inited = false;
static bool fs_first_result = false;

bool filesystem_init() {
    if (fs_inited) return fs_first_result;

    esp_vfs_spiffs_conf_t fs_config = {
        .base_path = "/storage",
        .partition_label = "storage",
        .max_files = 2,
        .format_if_mount_failed = false
    };

    esp_vfs_spiffs_conf_t fs_config2 = {
        .base_path = "/data",
        .partition_label = "configfs",
        .max_files = 2,
        .format_if_mount_failed = true
    };

    bool ok1 = esp_vfs_spiffs_register(&fs_config) == ESP_OK;
    bool ok2 = esp_vfs_spiffs_register(&fs_config2) == ESP_OK;

    fs_inited = true;
    fs_first_result = ok1 && ok2;
    return fs_first_result;
}

void* filesystem_readFileToHeap(const char* path) {
    size_t size;
    return filesystem_readFileToHeapAndGetSize(path, &size);
}

void* filesystem_readFileToHeapAndGetSize(const char* path, size_t* size) {
    FILE* file = fopen(path, "rb");
    if (file == NULL) {
        return NULL;
    }

    fseek(file, 0, SEEK_END);
    *size = ftell(file);
    fseek(file, 0, SEEK_SET);

    char* buffer = (char*)malloc(*size + 1);
    if (buffer == NULL) {
        fclose(file);
        return NULL;
    }

    size_t read_size = fread(buffer, 1, *size, file);
    if (read_size != *size) {
        free(buffer);
        fclose(file);
        return NULL;
    }

    buffer[*size] = '\0';
    fclose(file);
    return buffer;
}

bool filesystem_writeFile(const char* path, void* data, size_t size) {
    FILE* file = fopen(path, "wb");
    if (file == NULL) return false;
    fwrite(data, size, 1, file);
    fclose(file);
    return true;
}

bool filesystem_exists(const char* path) {
    FILE* file = fopen(path, "rb");
    if (file == NULL) return false;
    fclose(file);
    return true;
}