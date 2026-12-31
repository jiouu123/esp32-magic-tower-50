#include "st7789.h"
#include "config.h"
#include <Arduino.h>
#include <string.h>
#include "driver/spi_master.h"
#include "driver/gpio.h"

static spi_device_handle_t g_spi = nullptr;
static const size_t CHUNK_BYTES = 2040; // 1020 像素，4 字节对齐且小于 DMA 单次上限

void St7789::cs(int level) { gpio_set_level((gpio_num_t)PIN_LCD_CS, level); }
void St7789::dc(int level) { gpio_set_level((gpio_num_t)PIN_LCD_DC, level); }

bool St7789::begin(uint16_t* framebuffer) {
    fb_ = framebuffer;
    // 控制引脚
    gpio_config_t io = {};
    io.intr_type = GPIO_INTR_DISABLE;
    io.mode = GPIO_MODE_OUTPUT;
    io.pin_bit_mask = (1ULL << PIN_LCD_CS) | (1ULL << PIN_LCD_DC) | (1ULL << PIN_LCD_RST);
    io.pull_up_en = GPIO_PULLUP_DISABLE;
    io.pull_down_en = GPIO_PULLDOWN_DISABLE;
    gpio_config(&io);
    cs(1); dc(1);
    // 复位
    gpio_set_level((gpio_num_t)PIN_LCD_RST, 0);
    delay(20);
    gpio_set_level((gpio_num_t)PIN_LCD_RST, 1);
    delay(120);

    // SPI2 (FSPI) 总线
    spi_bus_config_t bus = {};
    bus.mosi_io_num = PIN_LCD_MOSI;
    bus.miso_io_num = -1;
    bus.sclk_io_num = PIN_LCD_SCLK;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = 4092;
    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;

    spi_device_interface_config_t dev = {};
    dev.clock_speed_hz = LCD_SPI_HZ;
    dev.mode = 0;
    dev.spics_io_num = -1; // CS 手动控制，保证整帧期间保持片选
    dev.queue_size = 2;
    if (spi_bus_add_device(SPI2_HOST, &dev, &g_spi) != ESP_OK) return false;
    spi_ = g_spi;

    // 背光 PWM
    ledcAttach((uint8_t)PIN_LCD_BLK, LCD_BL_FREQ, 8);
    ledcWrite((uint8_t)PIN_LCD_BLK, 0);

    initPanel();
    setBacklight(LCD_BL_DEFAULT_DUTY);
    ready_ = true;
    return true;
}

void St7789::data(const uint8_t* buf, size_t len) {
    if (!g_spi || len == 0) return;
    size_t off = 0;
    while (off < len) {
        size_t n = len - off;
        if (n > CHUNK_BYTES) n = CHUNK_BYTES;
        spi_transaction_t t = {};
        t.length = n * 8;
        t.tx_buffer = buf + off;
        spi_device_polling_transmit(g_spi, &t);
        off += n;
    }
}

void St7789::command(uint8_t cmd) {
    dc(0);
    cs(0);
    spi_transaction_t t = {};
    t.length = 8;
    t.tx_buffer = &cmd;
    spi_device_polling_transmit(g_spi, &t);
    cs(1);
    dc(1);
}

void St7789::sendCmdData(uint8_t cmd, const uint8_t* params, size_t len) {
    cs(0);
    dc(0);
    spi_transaction_t t = {};
    t.length = 8;
    t.tx_buffer = &cmd;
    spi_device_polling_transmit(g_spi, &t);
    if (len > 0) {
        dc(1);
        data(params, len);
    }
    cs(1);
    dc(1);
}

void St7789::initPanel() {
    // 软件复位
    {
        uint8_t c = 0x01;
        command(c);
    }
    delay(150);
    // 退出睡眠
    {
        uint8_t c = 0x11;
        command(c);
    }
    delay(120);
    // 内存访问方向 / 颜色顺序
    {
        uint8_t p = LCD_MADCTL_INIT;
        sendCmdData(0x36, &p, 1);
    }
    // 16bit RGB565
    {
        uint8_t p = 0x55;
        sendCmdData(0x3A, &p, 1);
    }
    // 电源/门极/伽马（ST7789V 通用初始化序列）
    const uint8_t b2[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
    sendCmdData(0xB2, b2, sizeof(b2));
    {
        uint8_t p = 0x35;
        sendCmdData(0xB7, &p, 1);
    }
    {
        uint8_t p = 0x19;
        sendCmdData(0xBB, &p, 1);
    }
    {
        uint8_t p = 0x2C;
        sendCmdData(0xC0, &p, 1);
    }
    {
        uint8_t p = 0x01;
        sendCmdData(0xC2, &p, 1);
    }
    {
        uint8_t p = 0x12;
        sendCmdData(0xC3, &p, 1);
    }
    {
        uint8_t p = 0x20;
        sendCmdData(0xC4, &p, 1);
    }
    {
        uint8_t p = 0x0F;
        sendCmdData(0xC6, &p, 1);
    }
    const uint8_t d0[] = {0xA4, 0xA1};
    sendCmdData(0xD0, d0, sizeof(d0));
    const uint8_t e0[] = {0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B, 0x3F, 0x54, 0x4C, 0x18, 0x0D, 0x0B, 0x1F, 0x23};
    sendCmdData(0xE0, e0, sizeof(e0));
    const uint8_t e1[] = {0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C, 0x3F, 0x44, 0x51, 0x2F, 0x1F, 0x1F, 0x20, 0x23};
    sendCmdData(0xE1, e1, sizeof(e1));
    // 反显 / 正常显示模式
    {
        uint8_t c = LCD_INVERTED ? 0x21 : 0x20;
        command(c);
    }
    {
        uint8_t c = 0x13; // Normal Display Mode On
        command(c);
    }
    {
        uint8_t c = 0x29; // Display On
        command(c);
    }
    delay(20);
}

void St7789::setBacklight(uint8_t duty) {
    ledcWrite((uint8_t)PIN_LCD_BLK, duty);
}

void St7789::flush() {
    if (!ready_ || !fb_) return;
    // 全屏窗口 0,0 - 239,319
    const uint8_t col[4] = {0x00, 0x00, (uint8_t)((LCD_WIDTH - 1) >> 8), (uint8_t)((LCD_WIDTH - 1) & 0xFF)};
    const uint8_t row[4] = {0x00, 0x00, (uint8_t)((LCD_HEIGHT - 1) >> 8), (uint8_t)((LCD_HEIGHT - 1) & 0xFF)};
    sendCmdData(0x2A, col, 4);
    sendCmdData(0x2B, row, 4);
    // 写显存：整帧期间保持 CS 低
    cs(0);
    dc(0);
    uint8_t c = 0x2C;
    spi_transaction_t t = {};
    t.length = 8;
    t.tx_buffer = &c;
    spi_device_polling_transmit(g_spi, &t);
    dc(1);
    data((const uint8_t*)fb_, (size_t)LCD_WIDTH * LCD_HEIGHT * 2);
    cs(1);
}
