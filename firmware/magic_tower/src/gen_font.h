// 自动生成：firmware/tools/gen_font.py —— 请勿手改
#pragma once
#include <stdint.h>

namespace mt {

struct GlyphInfo {
    uint16_t cp;     // Unicode 码点
    uint16_t offset; // 在 kGlyphRows 中的行偏移（每字 16 行）
    uint8_t width;   // 8(ASCII) 或 16(中文/全角)
    uint8_t reserved;
};

extern const GlyphInfo kGlyphs[];
extern const uint16_t kGlyphCount;
extern const uint16_t kGlyphRows[];

} // namespace mt
