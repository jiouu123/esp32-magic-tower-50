#include "input.h"
#include "config.h"
#include <Arduino.h>

static const uint8_t kPins[BTN_COUNT] = {
    PIN_BTN_UP, PIN_BTN_DOWN, PIN_BTN_LEFT, PIN_BTN_RIGHT, PIN_BTN_A, PIN_BTN_B, PIN_BTN_MENU};

void Input::begin() {
    for (int i = 0; i < BTN_COUNT; ++i) {
        // 板上有 10k 外部上拉，内部上拉再并联一次增强抗干扰
        pinMode(kPins[i], INPUT_PULLUP);
        raw_[i] = false;
        stable_[i] = false;
        changeMs_[i] = 0;
        nextRepeatMs_[i] = 0;
    }
}

uint8_t Input::poll(unsigned long nowMs) {
    uint8_t events = 0;
    for (int i = 0; i < BTN_COUNT; ++i) {
        bool down = (digitalRead(kPins[i]) == LOW);
        if (down != raw_[i]) {
            raw_[i] = down;
            changeMs_[i] = nowMs;
        }
        if (raw_[i] != stable_[i] && (nowMs - changeMs_[i]) >= 15) {
            stable_[i] = raw_[i];
            if (stable_[i]) {
                events |= (uint8_t)(1u << i);
                nextRepeatMs_[i] = nowMs + 400; // 长按 400ms 后开始连发
            }
        }
        // 仅方向键支持长按连发
        if (i <= BTN_RIGHT && stable_[i]) {
            if (nextRepeatMs_[i] != 0 && nowMs >= nextRepeatMs_[i]) {
                events |= (uint8_t)(1u << i);
                nextRepeatMs_[i] = nowMs + 110;
            }
        }
    }
    return events;
}
