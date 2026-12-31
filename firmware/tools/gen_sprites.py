#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
精灵图生成器：把 155 张经典 32x32 PNG（4 张 96x96 大型怪物）缩放为 20x20 / 60x60 的
RGB565 + 1bpp 掩码图集，并导出名称->id 查找表到 gen_sprites.cpp / gen_sprites.h。
"""
import json
import os
import sys
from PIL import Image

ROOT = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(ROOT, 'source_data')
ASSETS = os.path.join(ROOT, 'assets', 'classic')
OUT_DIR = os.path.join(ROOT, '..', 'magic_tower', 'src')


def load(name):
    with open(os.path.join(SRC, name), encoding='utf-8') as f:
        return json.load(f)


def rgb888_to_565(r, g, b):
    c = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
    # 字节交换：让 uint16_t 以小端序存放在内存中时，SPI 按字节发送得到 ST7789 需要的大端 RGB565
    return ((c & 0xFF) << 8) | (c >> 8)


def process_image(path, tile=20, big=60):
    im = Image.open(path).convert('RGBA')
    target = big if im.size[0] > 32 else tile
    # 预乘 alpha 后缩放，避免透明边缘泛白
    bg = Image.new('RGBA', im.size, (0, 0, 0, 255))
    # 将透明像素设为黑色、alpha 保留，再缩放
    px = im.load()
    w, h = im.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            px[x, y] = (r, g, b, a)
    out = im.resize((target, target), Image.LANCZOS)
    pixels = out.load()
    mask = bytearray()
    colors = []
    row_bytes = (target + 7) // 8
    for y in range(target):
        mrow = [0] * row_bytes
        for x in range(target):
            r, g, b, a = pixels[x, y]
            if a >= 96:
                mrow[x >> 3] |= (0x80 >> (x & 7))
                # 还原为直通颜色（缩放时 premultiplied 会产生暗边，提高到合理亮度）
                if a < 255:
                    r = min(255, int(r * 255 / a))
                    g = min(255, int(g * 255 / a))
                    b = min(255, int(b * 255 / a))
                colors.append(rgb888_to_565(r, g, b))
            else:
                colors.append(0)
        mask.extend(mrow)
    return target, colors, bytes(mask)


def main():
    monster = load('monster.json')
    prop = load('prop.json')
    npc = load('npc.json')
    door = load('door.json')

    names = sorted(f[:-4] for f in os.listdir(ASSETS) if f.lower().endswith('.png'))
    name_to_id = {'': 0}
    sprites = []  # (name, target, colors, mask)
    # id 0: 1x1 透明占位
    name_to_id['__none__'] = 0
    sprites.append(('__none__', 1, [0], b'\x00'))

    for name in names:
        path = os.path.join(ASSETS, name + '.png')
        target, colors, mask = process_image(path)
        name_to_id[name] = len(sprites)
        sprites.append((name, target, colors, mask))

    def sid(name):
        if name in name_to_id:
            return name_to_id[name]
        print('WARN missing sprite:', name)
        return 0

    # lookup tables
    mon0 = [0] * 134
    mon1 = [0] * 134
    for k, info in monster.items():
        mid = int(k)
        sp = str(info.get('spriteId', mid))
        if mid == 133 and sp == '133':
            sp = '132'
        mon0[mid] = sid(sp + '_0')
        mon1[mid] = sid(sp + '_1') if (sp + '_1') in name_to_id else mon0[mid]
    prop_tbl = [0] * 33
    for k, info in prop.items():
        pid = int(k)
        if 0 <= pid <= 32:
            prop_tbl[pid] = sid(str(info.get('spriteId', 'prop%d' % pid)))
    npc0 = [0] * 40
    npc1 = [0] * 40
    for k, info in npc.items():
        nid = int(k)
        sp = str(info.get('spriteId', 'npc1'))
        npc0[nid] = sid(sp + '_0')
        npc1[nid] = sid(sp + '_1') if (sp + '_1') in name_to_id else npc0[nid]
    door0 = [0] * 1007
    for k, info in door.items():
        did = int(k)
        sp = str(info.get('spriteId', 'door%d' % did))
        door0[did] = sid(sp + '_0')

    fixed_names = ['floor', 'door1006_0', 'door1006_1', 'door1006_2', 'door1006_3',
                   'fire_0', 'fire_1', 'star_0', 'star_1', 'stair_up', 'stair_down',
                   'pb_l', 'pb_m_0', 'pb_m_1', 'pb_r']
    fixed = [sid(n) for n in fixed_names]
    player = []
    for d in ['up', 'right', 'down', 'left']:
        player.append([sid('player_%s_%d' % (d, f)) for f in range(3)])

    # ---------------- 输出 C++ ----------------
    info_lines = []
    pix_lines = []
    mask_lines = []
    pix_off = 0
    mask_off = 0
    for name, target, colors, mask in sprites:
        row_bytes = (target + 7) // 8
        info_lines.append('    {%du, %du, %d, %d}, // %s' % (pix_off, mask_off, target, target, name))
        pix_off += len(colors)
        mask_off += len(mask)

    def emit_u16(vals):
        lines = []
        for i in range(0, len(vals), 16):
            lines.append('    ' + ','.join(str(v) for v in vals[i:i + 16]) + ',')
        return lines

    def emit_u8(vals):
        lines = []
        for i in range(0, len(vals), 24):
            lines.append('    ' + ','.join(str(v) for v in vals[i:i + 24]) + ',')
        return lines

    for name, target, colors, mask in sprites:
        pix_lines.extend(emit_u16(colors))
        mask_lines.extend(emit_u8(list(mask)))

    cpp = []
    w = cpp.append
    w('// 自动生成：firmware/tools/gen_sprites.py —— 请勿手改')
    w('#include "gen_sprites.h"')
    w('')
    w('namespace mt {')
    w('')
    w('const SpriteInfo kSpriteInfo[] = {')
    w('\n'.join(info_lines))
    w('};')
    w('const uint16_t kSpriteCount = %d;' % len(sprites))
    w('')
    w('const uint16_t kSpritePixels[] = {')
    w('\n'.join(pix_lines))
    w('};')
    w('')
    w('const uint8_t kSpriteMask[] = {')
    w('\n'.join(mask_lines))
    w('};')
    w('')

    def emit_i16_array(decl, vals, per=16):
        w(decl + ' = {')
        for i in range(0, len(vals), per):
            w('    ' + ','.join(str(v) for v in vals[i:i + per]) + ',')
        w('};')

    emit_i16_array('const int16_t kFixedSprites[SK_FIXED_COUNT]', fixed)
    w('const int16_t kPlayerSprites[4][3] = {')
    for row in player:
        w('    {' + ','.join(str(v) for v in row) + '},')
    w('};')
    emit_i16_array('const int16_t kMonsterSprite0[134]', mon0, 20)
    emit_i16_array('const int16_t kMonsterSprite1[134]', mon1, 20)
    emit_i16_array('const int16_t kPropSprite[33]', prop_tbl, 20)
    emit_i16_array('const int16_t kNpcSprite0[40]', npc0, 20)
    emit_i16_array('const int16_t kNpcSprite1[40]', npc1, 20)
    emit_i16_array('const int16_t kDoorSprite0[1007]', door0, 24)
    w('')
    w('} // namespace mt')
    w('')

    os.makedirs(OUT_DIR, exist_ok=True)
    with open(os.path.join(OUT_DIR, 'gen_sprites.cpp'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(cpp))

    hdr = '''// 自动生成：firmware/tools/gen_sprites.py —— 请勿手改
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
'''
    with open(os.path.join(OUT_DIR, 'gen_sprites.h'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(hdr)

    print('sprites:', len(sprites), 'pixels:', pix_off, 'mask bytes:', mask_off)
    print('missing check: fixed zeros:', [fixed_names[i] for i, v in enumerate(fixed) if v == 0])


if __name__ == '__main__':
    main()
