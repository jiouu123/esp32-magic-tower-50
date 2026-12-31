// 按键扫描（7 个独立按键：上/下/左/右/A/B/MENU，低电平有效，15ms 消抖，方向键长按连发）
#pragma once
#include <stdint.h>

enum BtnId : uint8_t {
    BTN_UP = 0,
    BTN_DOWN,
    BTN_LEFT,
    BTN_RIGHT,
    BTN_A,
    BTN_B,
    BTN_MENU,
    BTN_COUNT
};

class Input {
public:
    void begin();
    // 返回本次扫描触发（按下边沿或方向键连发）的按键位图 (1<<BtnId)
    uint8_t poll(unsigned long nowMs);

private:
    bool raw_[BTN_COUNT] = {};
    bool stable_[BTN_COUNT] = {};
    unsigned long changeMs_[BTN_COUNT] = {};
    unsigned long nextRepeatMs_[BTN_COUNT] = {};
};
