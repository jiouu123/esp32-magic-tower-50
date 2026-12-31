#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
中文字库生成器：用 Windows 宋体(SimSun) 16px 生成 16x16 / 8x16 无抗锯齿点阵字库。
字符集 = 游戏数据中的所有非 ASCII 字符 + 固件源码中的所有非 ASCII 字符 + ASCII 0x20..0x7E。
输出 firmware/magic_tower/src/gen_font.h / gen_font.cpp
"""
import glob
import json
import os
import sys
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.abspath(__file__))
SRC_DATA = os.path.join(ROOT, 'source_data')
SRC_CODE = os.path.join(ROOT, '..', 'magic_tower')
OUT_DIR = os.path.join(SRC_CODE, 'src')

FONT_CANDIDATES = [
    r'C:\Windows\Fonts\simsun.ttc',
    r'C:\Windows\Fonts\simsun.ttf',
    r'C:\Windows\Fonts\msyh.ttc',
    r'C:\Windows\Fonts\simhei.ttf',
]

EXTRA_TEXT = '''
魔塔层第 生命 攻击 防御 金币 黄 蓝 红 钥匙 道具 怪物手册 存档 读档 显示伤害 开 关 返回
继续游戏 新游戏 开始游戏 读取存档 无存档 存档完成 读档完成 存档失败 读档失败 存档损坏 尚无存档
通关成功 重新开始 击败 损失 获得 缺少 金币不足 道具数量不足 攻击力不足 无法破防 熔岩挡住了去路
暗门出现了 发现了暗墙通道 白墙机关发生了变化 机关尚未解除 这扇门由机关控制 尚未获得该道具
中心对称位置有障碍 已在上楼器可到达的最高层 无法飞出魔塔范围 目标楼层对应位置有障碍 请站在楼梯旁使用
暂无其他可传送楼层 当前 可前往任意已到达且设有楼梯的楼层 尚未获得飞行魔杖 已经在第 层不能作为飞行目标
尚未到达该楼层 目标楼层没有可用楼梯 战斗与目标格场伤共需 生命 当前生命不足 踏入此格会被巫师杀死
能力祭坛 需要 离开 接受 拒绝 本层已无怪物 按 继续 上一页 下一页 已到达最高层 恭喜通关 统计 步数 用时 秒 分 击败怪物
使用 查看 信息 页 道具列表 空 请选择 已保存进度 读取进度 正在载入 新增游戏 继续冒险 翻页 确认 取消 菜单 版本 经典 层
按键移动 确认 菜单 提示 操作 使用道具 装备 已装备 剩余 开启 关闭 切换 是否覆盖 确定 退出 返回游戏 游戏说明
目标 到达顶层 打败魔王 不要放弃 勇者 魔塔50层 经典50层魔塔 欢迎 经典50层复刻版 开始冒险 读取进度 按键 选择 确定 返回
挑战 魔塔50层 经典复刻 生命值 攻击力 防御力 金币数 勇者状态 未拥有 已拥有 不可使用 使用成功 无效果 道具说明
能力提升 购买成功 金币不足 生命+ 攻击+ 防御+ 价格 等级 经验 钥匙数 黄钥匙 蓝钥匙 红钥匙 上一层 下一层
游戏存档 读取成功 保存成功 按任意键继续 继续 关闭菜单 打开菜单 回到游戏 重新载入 开始 退出游戏 返回标题
复活 死亡 你已阵亡 重整旗鼓 再次挑战 魔塔 五十层 第五十层 楼 阶梯 暗墙 机关 白墙 熔岩 星空 商人 老人 小偷 公主
勇者 魔王 大法师 战斗 胜利 失败 完成 进度 经典模式 掌机版 固件 配置 按键 演示
'''

ASCII_RANGE = range(0x20, 0x7F)


def collect_chars():
    chars = set(chr(c) for c in ASCII_RANGE)
    for ch in EXTRA_TEXT:
        if ord(ch) > 0x7F:
            chars.add(ch)
    # 游戏数据 JSON 内的所有文本
    for name in ['monster.json', 'prop.json', 'npc.json', 'event.json', 'door.json', 'rules.json']:
        p = os.path.join(SRC_DATA, name)
        if not os.path.exists(p):
            continue
        with open(p, encoding='utf-8') as f:
            data = f.read()
        for ch in data:
            if ord(ch) > 0x7F:
                chars.add(ch)
    # 源码中的非 ASCII 字符
    for pattern in ('**/*.cpp', '**/*.h', '**/*.c', '**/*.ino'):
        for p in glob.glob(os.path.join(SRC_CODE, pattern), recursive=True):
            base = os.path.basename(p)
            if base.startswith('gen_'):
                continue
            try:
                txt = open(p, encoding='utf-8').read()
            except Exception:
                continue
            for ch in txt:
                if ord(ch) > 0x7F:
                    chars.add(ch)
    return sorted(chars)


def pick_font():
    for p in FONT_CANDIDATES:
        if os.path.exists(p):
            return p
    raise SystemExit('No Chinese font found')


def render_glyph(font, ch):
    """返回 16 个 uint16 行位图，宽度 16(CJK/全角) 或 8(ASCII)"""
    wide = ord(ch) > 0x7F
    width = 16 if wide else 8
    rows = [0] * 16
    if ch == ' ':
        return width, rows
    try:
        mask, off = font.getmask2(ch, mode='1')
    except Exception:
        return width, rows
    mw, mh = mask.size
    data = list(mask)
    ox, oy = off
    for y in range(mh):
        ty = y + oy
        if ty < 0 or ty >= 16:
            continue
        row = rows[ty]
        base = y * mw
        for x in range(mw):
            tx = x + ox
            if tx < 0 or tx >= width:
                continue
            if data[base + x]:
                row |= (1 << (15 - tx))
        rows[ty] = row
    return width, rows


def main():
    fp = pick_font()
    font = ImageFont.truetype(fp, 16)
    chars = collect_chars()
    print('font:', fp, 'glyph count:', len(chars))
    entries = []
    rows_all = []
    missing = []
    for ch in chars:
        cp = ord(ch)
        width, rows = render_glyph(font, ch)
        if ch != ' ' and not any(rows):
            missing.append(ch)
        entries.append((cp, len(rows_all), width))
        rows_all.extend(rows)
    print('missing glyphs:', ''.join(missing) if missing else '(none)')

    cpp = []
    w = cpp.append
    w('// 自动生成：firmware/tools/gen_font.py（字形来源 SimSun 16px 点阵）—— 请勿手改')
    w('#include "gen_font.h"')
    w('')
    w('namespace mt {')
    w('')
    w('const GlyphInfo kGlyphs[] = {')
    for cp, off, width in entries:
        w('    {%d, %d, %d},' % (cp, off, width))
    w('};')
    w('const uint16_t kGlyphCount = %d;' % len(entries))
    w('')
    w('const uint16_t kGlyphRows[] = {')
    for i in range(0, len(rows_all), 16):
        w('    ' + ','.join('0x%04X' % v for v in rows_all[i:i + 16]) + ',')
    w('};')
    w('')
    w('} // namespace mt')
    w('')

    with open(os.path.join(OUT_DIR, 'gen_font.cpp'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(cpp))

    hdr = '''// 自动生成：firmware/tools/gen_font.py —— 请勿手改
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
'''
    with open(os.path.join(OUT_DIR, 'gen_font.h'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(hdr)
    print('rows:', len(rows_all), 'gen_font.cpp bytes:', os.path.getsize(os.path.join(OUT_DIR, 'gen_font.cpp')))


if __name__ == '__main__':
    main()
