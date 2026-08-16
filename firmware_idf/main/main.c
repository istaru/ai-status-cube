#include "esp_log.h"
#include "esp_system.h"

static const char *TAG = "aicube-idf";

void app_main(void) {
    ESP_LOGI(TAG, "YOY aicube ESP-IDF 迁移骨架已启动 (阶段 0)");
    ESP_LOGI(TAG, "ESP-IDF 版本: %s", esp_get_idf_version());
}
