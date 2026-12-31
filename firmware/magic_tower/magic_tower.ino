// 魔塔50层 · ESP32-S3-N16R8 + 2.4" ST7789 240x320 掌机固件
// 开发板: ESP32-S3-N16R8 (Flash 16MB, OPI PSRAM 8MB)
// 编译选项: FlashSize=16M, PSRAM=opi, PartitionScheme=huge_app
// 引脚定义与硬件连接表 / PCB 一致，见 src/config.h

#include "src/app.h"

static App* g_app = nullptr;

void setup() {
    g_app = new App();
    if (!g_app->begin()) {
        Serial.begin(115200);
        Serial.println("FATAL: init failed (check display/framebuffer)");
    }
}

void loop() {
    if (g_app) g_app->loop();
}
