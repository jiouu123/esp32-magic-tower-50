// 主机端 UI 仿真用 LittleFS 桩
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>
#include <map>

class FileStub {
public:
    std::string path;
    bool writable = false;
    size_t pos = 0;
    bool valid = false;
    operator bool() const { return valid; }
    size_t size();
    size_t read(uint8_t* buf, size_t len);
    size_t write(const uint8_t* buf, size_t len);
    void close();
};

typedef FileStub File;

struct LittleFSClass {
    std::map<std::string, std::vector<uint8_t>> files;
    bool begin(bool format = false) { (void)format; return true; }
    bool exists(const char* p);
    FileStub open(const char* p, const char* mode);
    bool remove(const char* p);
    bool rename(const char* from, const char* to);
};
extern LittleFSClass LittleFS;
