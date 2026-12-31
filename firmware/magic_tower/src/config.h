// 魔塔50层掌机 —— 硬件引脚与显示参数（与 hardware/硬件连接表.md 和 PCB 完全一致）
#pragma once

// ===== ST7789 2.4" 240x320 SPI 彩屏（8P 排母）=====
#define PIN_LCD_MOSI 11  // 屏幕 SDA(MOSI)
#define PIN_LCD_SCLK 12  // 屏幕 SCL
#define PIN_LCD_CS   10  // 屏幕 CS
#define PIN_LCD_DC   9   // 屏幕 DC
#define PIN_LCD_RST  14  // 屏幕 RES
#define PIN_LCD_BLK  13  // 屏幕 BLK 背光（PWM）

// ===== 按键（全部为 对地 低电平有效，板载 10k 上拉 + 100nF 消抖）=====
#define PIN_BTN_UP    4
#define PIN_BTN_DOWN  5
#define PIN_BTN_LEFT  6
#define PIN_BTN_RIGHT 7
#define PIN_BTN_A     1
#define PIN_BTN_B     2
#define PIN_BTN_MENU  21

// ===== 显示参数 =====
#define LCD_WIDTH 240
#define LCD_HEIGHT 320
#define LCD_SPI_HZ (40 * 1000 * 1000)

// MADCTL: bit3=1 为 BGR 色彩顺序；bit7=MY、bit6=MX。
// V2.0 母座（90x92mm）中屏幕旋转 180° 倒装插入，故使用 0xC0（MY|MX，RGB 顺序）使画面正向显示且红蓝不互换。
// 若红蓝互换请改为 0xC8（加 BGR）；若想恢复正装（V1.x 长板）用 0x00；上下颠倒/镜像可调 MX(0x40)、MY(0x80)。
#define LCD_MADCTL_INIT 0xC0

// 多数 2.4 寸 ST7789 模块需要开启反显才能得到正常颜色；若颜色整体反相（像底片）请改为 0
#define LCD_INVERTED 0

// 背光 PWM
#define LCD_BL_FREQ 5000
#define LCD_BL_DEFAULT_DUTY 200 // 0..255

// 存档文件（LittleFS）
#define SAVE_FILE "/mt50_save.bin"
#define SAVE_TMP  "/mt50_save.tmp"
#define SAVE_BAK  "/mt50_save.bak"
