// ST7789 240x320 SPI 显示驱动（ESP32-S3，SPI2 + DMA 整帧刷新）
#pragma once
#include <stdint.h>
#include <stddef.h>

class St7789 {
public:
    bool begin(uint16_t* framebuffer);
    // 将整帧 RGB565(已按大端字节序存放的 uint16) 刷到屏幕
    void flush();
    void setBacklight(uint8_t duty);
    uint16_t* framebuffer() const { return fb_; }

private:
    void* spi_ = nullptr;
    uint16_t* fb_ = nullptr;
    bool ready_ = false;

    void cs(int level);
    void dc(int level);
    void command(uint8_t cmd);
    void data(const uint8_t* buf, size_t len);
    void sendCmdData(uint8_t cmd, const uint8_t* params, size_t len);
    void initPanel();
};
