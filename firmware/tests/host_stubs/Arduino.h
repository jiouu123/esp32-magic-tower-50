// 主机端 UI 仿真用 Arduino 桩
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdarg.h>

#define LOW 0
#define HIGH 1
#define INPUT_PULLUP 2

inline void pinMode(uint8_t, uint8_t) {}
inline int digitalRead(uint8_t) { return HIGH; }
inline void delay(unsigned long) {}
unsigned long millis();

struct SerialStub {
    void begin(unsigned long) {}
    void println(const char* s = nullptr) { if (s) printf("%s\n", s); }
    void printf(const char* fmt, ...) {
        va_list ap;
        va_start(ap, fmt);
        vprintf(fmt, ap);
        va_end(ap);
    }
};
extern SerialStub Serial;

struct EspStub {
    uint32_t getFreeHeap() { return 200000; }
    uint32_t getFreePsram() { return 8000000; }
};
extern EspStub ESP;
