// 自动生成：firmware/tools/gen_sprites.py —— 请勿手改
#pragma once
#include <stdint.h>

namespace mt {

struct SpriteInfo {
    uint32_t pixOffset;   // 索引到 kSpritePixels (RGB565)
    uint32_t maskOffset;  // 索引到 kSpriteMask (1bpp, 行优先, 高位在左)
    uint8_t w, h;
};

enum SpriteKey {
    SK_FLOOR = 0, SK_WALL0, SK_WALL1, SK_WALL2, SK_WALL3,
    SK_FIRE0, SK_FIRE1, SK_STAR0, SK_STAR1,
    SK_STAIR_UP, SK_STAIR_DOWN,
    SK_PB_L, SK_PB_M0, SK_PB_M1, SK_PB_R,
    SK_FIXED_COUNT
};

extern const SpriteInfo kSpriteInfo[];
extern const uint16_t kSpriteCount;
extern const uint16_t kSpritePixels[];
extern const uint8_t kSpriteMask[];
extern const int16_t kFixedSprites[SK_FIXED_COUNT];
extern const int16_t kPlayerSprites[4][3]; // [up,right,down,left][frame0..2]
extern const int16_t kMonsterSprite0[134];
extern const int16_t kMonsterSprite1[134];
extern const int16_t kPropSprite[33];
extern const int16_t kNpcSprite0[40];
extern const int16_t kNpcSprite1[40];
extern const int16_t kDoorSprite0[1007];

} // namespace mt
