#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
魔塔50层 数据导出器
把经典 50 层数据（floors/monster/prop/npc/event/rules JSON）预处理并导出为 C++ 常量表。

预处理逻辑与参考实现 GameCore._prepare_floor_state 完全一致：
  - NPC / 事件实体属性注入
  - 隐藏层(暗格)处理
  - 暗墙通道
  - 门的 passive/appear/hide 状态、机关门与门组
  - 大型怪物(3x3)锚点重定位
  - 楼梯层差/落点
输出: firmware/magic_tower/src/gen_data.cpp
"""
import json
import os
import sys

ROOT = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(ROOT, 'source_data')
OUT = os.path.join(ROOT, '..', 'magic_tower', 'src', 'gen_data.cpp')

W = 11
H = 11
N = W * H
LAYERS = ['building', 'wall', 'lava', 'door', 'stair', 'prop', 'monster', 'npc', 'event']
L_BUILDING, L_WALL, L_LAVA, L_DOOR, L_STAIR, L_PROP, L_MONSTER, L_NPC, L_EVENT = range(9)
LAYER_BY_NAME = {name: i for i, name in enumerate(LAYERS)}

# Cell flags (与 game_data.h 保持一致)
F_HIDDEN = 0x0001
F_SECRET = 0x0002
F_CAN_BREAK = 0x0004
F_APPEAR_PUZZLE = 0x0008
F_WALL_DOOR = 0x0010
F_APPEAR_DOOR = 0x0020
F_HIDE_DOOR = 0x0040
F_PASSIVE_DOOR = 0x0080
F_FIRST_ATTACK = 0x0100
F_MONSTER_MOVE = 0x0200
F_BIG = 0x0400
F_TRADE_USED = 0x0800
F_EVENT_CLEARED = 0x1000

RESERVED_DOOR_PROPS = ["passive", "appear", "hide", "appearEvent", "disappearEvent", "monsterCondition", "wallShow"]
BIG_OFFSETS = [-1, 1, -12, -11, -10, -23, -22, -21]


def load(name):
    with open(os.path.join(SRC, name), encoding='utf-8') as f:
        return json.load(f)


def is_int_text(s):
    s = str(s).strip()
    if not s:
        return False
    if s[0] in '+-':
        s = s[1:]
    return s.isdigit()


def csv_ints(value):
    out = []
    if value is None:
        return out
    for part in str(value).split(','):
        t = part.strip()
        if is_int_text(t):
            out.append(int(t))
    return out


def dialog_lines(value):
    lines = []
    if isinstance(value, list):
        for item in value:
            if isinstance(item, list):
                for nested in item:
                    lines.append(str(nested))
            else:
                lines.append(str(item))
    else:
        lines.append(str(value))
    return lines


class StringPool:
    def __init__(self):
        self.idx = {}
        self.items = []

    def add(self, s):
        if s is None:
            s = ''
        if s not in self.idx:
            self.idx[s] = len(self.items)
            self.items.append(s)
        return self.idx[s]

    def cxx(self, s):
        # 转义为 C++ 字符串字面量 (UTF-8 原样)
        r = s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n')
        return '"' + r + '"'


class PagePool:
    def __init__(self, strings):
        self.strings = strings
        self.pages = []   # (first_line, count)
        self.lines = []   # string ids

    def add_page(self, lines):
        if not lines:
            lines = ['……']
        first = len(self.lines)
        for ln in lines:
            self.lines.append(self.strings.add(ln))
        self.pages.append((first, len(lines)))
        return len(self.pages) - 1

    def add_talk_entries(self, value):
        """talk 列表的每个条目是一页。返回 (offset, count)"""
        if value is None:
            return (0, 0)
        if not isinstance(value, list):
            value = [value]
        first_page = len(self.pages)
        for entry in value:
            self.add_page(dialog_lines(entry))
        return (first_page, len(self.pages) - first_page)


# ---------------------------------------------------------------------------
# 楼层预处理（忠实移植 GameCore._prepare_floor_state）
# ---------------------------------------------------------------------------
def make_door_group(level, door_indexes, monster_indexes, rules):
    group = {'doors': list(door_indexes), 'monsters': list(monster_indexes), 'rewards': []}
    floor_rules = rules.get('door_group_completion_rewards', {}).get(str(level), [])
    if isinstance(floor_rules, list):
        for rule in floor_rules:
            if not isinstance(rule, dict):
                continue
            if list(rule.get('doors', [])) == list(door_indexes) and list(rule.get('monsters', [])) == list(monster_indexes):
                rewards = rule.get('rewards', [])
                if isinstance(rewards, list) and rewards:
                    group['rewards'] = list(rewards)
                break
    return group


def prepare_floor(f, monsters, props, npcs, events, rules):
    level = f['level']
    layers = {}
    for ln in LAYERS:
        src_layer = f['layers'].get(ln)
        if src_layer is None:
            layers[ln] = {'cells': [None] * N, 'props': {}}
            continue
        cells = []
        for c in src_layer['cells']:
            if c is None:
                cells.append(None)
            else:
                d = dict(c)
                d['hidden'] = False
                cells.append(d)
        layers[ln] = {'cells': cells, 'props': dict(src_layer.get('properties', {}))}

    # --- property entities: npc / event ---
    for layer_name, db in (('npc', npcs), ('event', events)):
        layer = layers[layer_name]
        for key, val in layer['props'].items():
            if not is_int_text(key):
                continue
            index = int(key)
            entity_id = int(val)
            if not (0 <= index < N):
                continue
            if layer['cells'][index] is None:
                layer['cells'][index] = {'index': index, 'hidden': False}
            cell = layer['cells'][index]
            cell['id'] = entity_id
            if layer_name == 'npc':
                info = db.get(str(entity_id), {})
                cell['sprite'] = str(info.get('spriteId', 'npc1')) + '_0'
                cell['talk_step'] = 0
                cell['move_step'] = 0
                cell['trade_consumed'] = False
                cell['event_cleared'] = False

    # --- hidden layers ---
    for ln in ('prop', 'stair', 'npc', 'monster'):
        layer = layers[ln]
        hv = layer['props'].get('hide')
        if hv is None:
            continue
        for idx in csv_ints(str(hv)):
            if 0 <= idx < N and layer['cells'][idx] is not None:
                layer['cells'][idx]['hidden'] = True

    # --- secret passages ---
    configured = rules.get('passable_secret_walls', {}).get('floors', {}).get(str(level), [])
    if isinstance(configured, list):
        for idx in configured:
            idx = int(idx)
            if not (0 <= idx < N):
                continue
            wc = layers['wall']['cells'][idx]
            if wc is not None:
                wc['secret'] = True
                continue
            dc = layers['door']['cells'][idx]
            if dc is not None and int(dc.get('id', 0)) == 1006:
                dc['secret'] = True

    # --- doors ---
    dlayer = layers['door']
    dprops = dlayer['props']
    for c in dlayer['cells']:
        if c is not None:
            c['door_state'] = 'normal'
    for key in ('passive', 'appear', 'hide'):
        if key not in dprops:
            continue
        for idx in csv_ints(str(dprops[key])):
            if not (0 <= idx < N):
                continue
            c = dlayer['cells'][idx]
            if c is None:
                c = layers['wall']['cells'][idx]
            if c is not None:
                c['door_state'] = key
                if str(c.get('sprite', '')).startswith('door1006'):
                    c['wall_door'] = True
                if key in ('appear', 'hide'):
                    c['hidden'] = True

    door_events = {}
    if 'appearEvent' in dprops:
        idxs = []
        for i in range(N):
            c = dlayer['cells'][i]
            if c is not None:
                c['door_state'] = 'appear'
                c['hidden'] = True
                idxs.append(i)
        if not idxs:
            for i in range(N):
                wc = layers['wall']['cells'][i]
                if wc is not None and str(wc.get('sprite', '')).startswith('door1006'):
                    wc['appear_puzzle'] = True
                    idxs.append(i)
        if idxs:
            door_events['appear'] = {'remaining': idxs, 'event_id': int(dprops['appearEvent'])}
    if 'disappearEvent' in dprops:
        parts = str(dprops['disappearEvent']).split(':')
        if len(parts) >= 3:
            door_events['disappear'] = {
                'cancel': csv_ints(parts[0]),
                'event_id': int(parts[1]),
                'remaining': csv_ints(parts[2]),
            }
    if 'monsterCondition' in dprops:
        parts = str(dprops['monsterCondition']).split(':')
        if len(parts) >= 2:
            door_events['monster_condition'] = {'door': int(parts[0]), 'monster': int(parts[1])}
    if 'wallShow' in dprops:
        door_events['wall_show'] = int(dprops['wallShow'])

    door_groups = []
    for key, val in dprops.items():
        if str(key) in RESERVED_DOOR_PROPS:
            continue
        door_groups.append(make_door_group(level, csv_ints(str(key)), csv_ints(str(val)), rules))

    # --- monsters ---
    mlayer = layers['monster']
    mprops = mlayer['props']
    for c in mlayer['cells']:
        if c is not None:
            c['first_attack'] = False
            c['monster_move'] = False
    for idx in csv_ints(str(mprops.get('firstAttack', ''))):
        if 0 <= idx < N and mlayer['cells'][idx] is not None:
            mlayer['cells'][idx]['first_attack'] = True
    for idx in csv_ints(str(mprops.get('monsterMove', ''))):
        if 0 <= idx < N and mlayer['cells'][idx] is not None:
            mlayer['cells'][idx]['monster_move'] = True

    monster_events = []
    if 'monsterEvent' in mprops:
        parts = str(mprops['monsterEvent']).split(':')
        if len(parts) >= 2:
            monster_events.append({
                'type': 1, 'event_id': int(parts[0]),
                'remaining': csv_ints(parts[1]),
                'must_exist': [], 'cancelled': False,
            })
    if 'disappearMonsterEvent' in mprops:
        parts = str(mprops['disappearMonsterEvent']).split(':')
        if len(parts) >= 3:
            monster_events.append({
                'type': 2, 'event_id': int(parts[0]),
                'remaining': csv_ints(parts[1]),
                'must_exist': csv_ints(parts[2]), 'cancelled': False,
            })

    # big monsters: relocate to owner cell (source + 1)
    moves = []
    for i in range(N):
        c = mlayer['cells'][i]
        if c is None:
            continue
        info = monsters.get(str(int(c.get('id', 0))), {})
        if isinstance(info.get('big'), list):
            moves.append((i, i + 1, info['big']))
    for src, owner, offs in moves:
        c = mlayer['cells'][src]
        mlayer['cells'][src] = None
        c['index'] = owner
        c['draw_index'] = src
        c['occupied'] = [owner] + [owner + int(o) for o in offs]
        mlayer['cells'][owner] = c

    # --- stairs ---
    slayer = layers['stair']
    locations = str(slayer['props'].get('location', '')).split(',')
    for c in slayer['cells']:
        if c is None:
            continue
        is_up = '_up' in str(c.get('sprite', ''))
        stair_type = 0 if is_up else 1
        c['is_up'] = is_up
        c['level_diff'] = 1 if is_up else -1
        c['stand_index'] = 0
        if stair_type < len(locations) and str(locations[stair_type]).strip() != '0':
            c['stand_index'] = int(locations[stair_type])
        if stair_type + 2 < len(locations):
            c['level_diff'] = int(locations[stair_type + 2])

    return {
        'level': level, 'layers': layers,
        'door_groups': door_groups, 'monster_events': monster_events, 'door_events': door_events,
    }


# ---------------------------------------------------------------------------
# 导出主流程
# ---------------------------------------------------------------------------
def main():
    monsters = load('monster.json')
    props = load('prop.json')
    npcs = load('npc.json')
    events = load('event.json')
    rules = load('rules.json')
    doors = load('door.json')
    floors_raw = load('floors.json')['floors']
    floor_by_level = {int(f['level']): f for f in floors_raw}

    strings = StringPool()
    pages = PagePool(strings)

    prepared = {}
    for lvl in range(51):
        prepared[lvl] = prepare_floor(floor_by_level[lvl], monsters, props, npcs, events, rules)

    # ---- 打包稀疏单元格 ----
    floor_inits = []
    all_cells = []
    all_door_groups = []
    all_monster_events = []
    floor_door_events = []

    def pack_cell(layer_id, c):
        cid = int(c.get('id', 0)) if c.get('id') is not None else 0
        flags = 0
        x1 = x2 = x3 = 0
        if c.get('hidden'):
            flags |= F_HIDDEN
        if c.get('secret'):
            flags |= F_SECRET
        if c.get('can_break'):
            flags |= F_CAN_BREAK
        if c.get('appear_puzzle'):
            flags |= F_APPEAR_PUZZLE
        if c.get('wall_door'):
            flags |= F_WALL_DOOR
        ds = c.get('door_state', 'normal')
        if ds == 'appear':
            flags |= F_APPEAR_DOOR
        elif ds == 'hide':
            flags |= F_HIDE_DOOR
        elif ds == 'passive':
            flags |= F_PASSIVE_DOOR
        if c.get('first_attack'):
            flags |= F_FIRST_ATTACK
        if c.get('monster_move'):
            flags |= F_MONSTER_MOVE
        if c.get('occupied'):
            flags |= F_BIG

        if layer_id == L_BUILDING:
            cid = 1
        elif layer_id == L_WALL:
            cid = 1
            x3 = 0  # door1006_1..3 是墙门打开动画帧，不作为静态墙体变体
        elif layer_id == L_LAVA:
            cid = 1
            x3 = 1 if str(c.get('sprite', '')).startswith('star') else 0
        elif layer_id == L_DOOR:
            cid = cid
        elif layer_id == L_STAIR:
            cid = 1 if c.get('is_up') else 2
            x1 = int(c.get('level_diff', 1))
            x2 = int(c.get('stand_index', 0))
        elif layer_id == L_PROP:
            cid = cid
        elif layer_id == L_MONSTER:
            cid = cid
            x1 = x2 = x3 = 0
        elif layer_id == L_NPC:
            cid = cid
            x1 = 0
            x2 = 0
        elif layer_id == L_EVENT:
            cid = cid
        return (cid, flags, x1, x2, x3)

    for lvl in range(51):
        st = prepared[lvl]
        fi = {
            'masks': [[0, 0, 0, 0] for _ in range(9)],
            'cellOffset': len(all_cells), 'cellCount': 0,
            'doorGroupCount': 0, 'doorGroupOffset': len(all_door_groups),
            'monsterEventCount': 0, 'monsterEventOffset': len(all_monster_events),
        }
        for li, ln in enumerate(LAYERS):
            cells = st['layers'][ln]['cells']
            for i in range(N):
                c = cells[i]
                if c is None:
                    continue
                fi['masks'][li][i >> 5] |= (1 << (i & 31))
                all_cells.append(pack_cell(li, c))
                fi['cellCount'] += 1
        # door groups
        for g in st['door_groups']:
            dg = {'doors': [0, 0, 0, 0], 'monsters': [0, 0, 0, 0], 'rewards': []}
            for d in g['doors']:
                if 0 <= int(d) < N:
                    dg['doors'][int(d) >> 5] |= (1 << (int(d) & 31))
            for m in g['monsters']:
                if 0 <= int(m) < N:
                    dg['monsters'][int(m) >> 5] |= (1 << (int(m) & 31))
            for r in g['rewards']:
                layer_name = str(r.get('layer', ''))
                if layer_name in LAYER_BY_NAME:
                    dg['rewards'].append((LAYER_BY_NAME[layer_name], int(r.get('index', 0)), int(r.get('id', 0))))
            all_door_groups.append(dg)
            fi['doorGroupCount'] += 1
        # monster events
        for me in st['monster_events']:
            rem = [0, 0, 0, 0]
            must = [0, 0, 0, 0]
            for i in me['remaining']:
                if 0 <= int(i) < N:
                    rem[int(i) >> 5] |= (1 << (int(i) & 31))
            for i in me['must_exist']:
                if 0 <= int(i) < N:
                    must[int(i) >> 5] |= (1 << (int(i) & 31))
            all_monster_events.append({'type': me['type'], 'eventId': me['event_id'], 'remaining': rem, 'mustExist': must})
            fi['monsterEventCount'] += 1
        # door events
        de = {'hasAppear': 0, 'appearEvent': 0, 'appearRemaining': [0, 0, 0, 0],
              'hasDisappear': 0, 'disappearEvent': 0, 'disappearRemaining': [0, 0, 0, 0], 'disappearCancel': [0, 0, 0, 0],
              'hasMonsterCondition': 0, 'condDoor': 0, 'condMonster': 0, 'wallShow': -1}
        dev = st['door_events']
        if 'appear' in dev:
            de['hasAppear'] = 1
            de['appearEvent'] = dev['appear']['event_id']
            for i in dev['appear']['remaining']:
                if 0 <= int(i) < N:
                    de['appearRemaining'][int(i) >> 5] |= (1 << (int(i) & 31))
        if 'disappear' in dev:
            de['hasDisappear'] = 1
            de['disappearEvent'] = dev['disappear']['event_id']
            for i in dev['disappear']['remaining']:
                if 0 <= int(i) < N:
                    de['disappearRemaining'][int(i) >> 5] |= (1 << (int(i) & 31))
            for i in dev['disappear']['cancel']:
                if 0 <= int(i) < N:
                    de['disappearCancel'][int(i) >> 5] |= (1 << (int(i) & 31))
        if 'monster_condition' in dev:
            de['hasMonsterCondition'] = 1
            de['condDoor'] = dev['monster_condition']['door']
            de['condMonster'] = dev['monster_condition']['monster']
        if 'wall_show' in dev:
            de['wallShow'] = dev['wall_show']
        floor_door_events.append(de)
        floor_inits.append(fi)

    # ---- 规则表 ----
    aftermaths = []
    sam = rules.get('scripted_monster_aftermath', {})
    for floor_key, entries in sam.items():
        for idx_key, eff in entries.items():
            ad = {'floor': int(floor_key), 'index': int(idx_key),
                  'removeDoor': [0, 0, 0, 0], 'removeWall': [0, 0, 0, 0],
                  'addProp': [], 'addWall': []}
            for t in eff.get('remove', {}).get('door', []):
                ad['removeDoor'][int(t) >> 5] |= (1 << (int(t) & 31))
            for t in eff.get('remove', {}).get('wall', []):
                ad['removeWall'][int(t) >> 5] |= (1 << (int(t) & 31))
            for pair in eff.get('add', {}).get('prop', []):
                ad['addProp'].append((int(pair[0]), int(pair[1])))
            for pair in eff.get('add', {}).get('wall', []):
                ad['addWall'].append(int(pair[0]))
            aftermaths.append(ad)

    wall_reveals = []
    for floor_key, entries in rules.get('conditional_wall_reveals', {}).items():
        for idx_key, r in entries.items():
            wall_reveals.append((int(floor_key), int(idx_key), int(r['approach_index']), int(r['requires_visited_floor'])))

    reveal_rules = []
    for floor_key, entries in rules.get('passable_secret_walls', {}).get('reveal_after_open', {}).items():
        for idx_key, r in entries.items():
            reveal_rules.append((int(floor_key), int(idx_key), LAYER_BY_NAME[r['layer']], int(r['id'])))

    # ---- 怪物表 ----
    monster_entries = {}
    for mid in range(134):
        info = monsters.get(str(mid))
        if info is None:
            continue
        magic_kind = 0
        magic_val = 0
        ma = info.get('magicAttack')
        if ma is not None:
            if isinstance(ma, (int, float)) and ma < 1:
                magic_kind = 2
                magic_val = int(round(float(ma) * 100))
            else:
                magic_kind = 1
                magic_val = int(ma)
        extra = info.get('extraDamage')
        monster_entries[mid] = {
            'name': strings.add(info.get('name', '')),
            'hp': int(info.get('hp', 0)), 'atk': int(info.get('attack', 0)),
            'def': int(info.get('defence', 0)), 'gold': int(info.get('gold', 0)),
            'eventId': int(info['eventId']) if info.get('eventId') is not None else -1,
            'magicValue': magic_val, 'magicKind': magic_kind,
            'extraItem': int(extra) if extra is not None else 0,
            'bigKind': 1 if isinstance(info.get('big'), list) else 0,
            'boss': 1 if info.get('boss') else 0,
            'firstAttack': 1 if info.get('firstAttack') else 0,
        }

    # ---- 道具表 ----
    prop_entries = {}
    for pid in range(1, 33):
        info = props.get(str(pid), {})
        prop_entries[pid] = {
            'name': strings.add(info.get('name', '')),
            'desc': strings.add(info.get('desc', '')),
            'value': int(info.get('value', 0)),
            'type': int(info.get('type', 0)),
            'initNum': int(info.get('initNum', 1)),
            'consumption': 1 if info.get('consumption') else 0,
        }

    # ---- NPC 表 ----
    npc_entries = {}
    for nid in range(1, 40):
        info = npcs.get(str(nid), {})
        talk_off, talk_cnt = pages.add_talk_entries(info.get('talk'))
        et_off, et_cnt = pages.add_talk_entries([info.get('eventTalk')]) if info.get('eventTalk') is not None else (0, 0)
        value = info.get('value') if isinstance(info.get('value'), dict) else {}
        props_flat = value.get('prop') if isinstance(value.get('prop'), list) else []
        prop_pairs = []
        for i in range(0, len(props_flat) - 1, 2):
            prop_pairs.append((int(props_flat[i]), int(props_flat[i + 1])))
        atk_val, atk_pct = 0, 0
        if value.get('attack') is not None:
            a = float(value['attack'])
            if a >= 1.0:
                atk_val, atk_pct = int(a), 0
            else:
                atk_val, atk_pct = int(round(a * 10000)), 1
        def_val, def_pct = 0, 0
        if value.get('defence') is not None:
            a = float(value['defence'])
            if a >= 1.0:
                def_val, def_pct = int(a), 0
            else:
                def_val, def_pct = int(round(a * 10000)), 1
        moves = info.get('move') if isinstance(info.get('move'), list) else []
        walls = info.get('wall') if isinstance(info.get('wall'), list) else []
        npc_entries[nid] = {
            'name': strings.add(info.get('desc', '')),
            'talkPageOffset': talk_off, 'talkPageCount': talk_cnt,
            'eventTalkPageOffset': et_off, 'eventTalkPageCount': et_cnt,
            'eventId': int(info['event']) if info.get('event') is not None else -1,
            'gold': int(value.get('gold', 0) or 0),
            'propGold': int(value.get('propGold', 0) or 0),
            'hp': int(value.get('hp', 0) or 0),
            'atkVal': atk_val, 'defVal': def_val,
            'atkPercent': atk_pct, 'defPercent': def_pct,
            'props': prop_pairs,
            'moves': [int(x) for x in moves[:2]], 'walls': [int(x) for x in walls[:2]],
            'type': int(info.get('type', 0)),
            'unlimit': 1 if info.get('unlimit') else 0,
        }

    # ---- 事件展平 ----
    event_defs = {}
    all_steps = []
    appear_defs = []
    remove_defs = []
    move_defs = []
    special_removes = []
    monster_door_defs = []

    def mask_list(vals):
        w = [0, 0, 0, 0]
        for i in vals:
            if 0 <= int(i) < N:
                w[int(i) >> 5] |= (1 << (int(i) & 31))
        return w

    for eid in sorted(int(k) for k in events.keys()):
        ev = events[str(eid)]
        step_offset = len(all_steps)
        steps_out = []
        counters = {'chat': 0, 'appear': 0, 'disappear': 0, 'move': 0}
        compat_spawn = ev.get('compatibility_spawn_event_ids') or {}
        compat_move = ev.get('compatibility_move_entity_ids') or {}

        for step in ev.get('step', []):
            if step is None:
                steps_out.append((0, 0, 0, 0))  # EV_WAIT_MONSTER
                continue
            step = str(step)
            if step == 'chat':
                vals = ev.get('chat') or []
                ci = counters['chat']; counters['chat'] += 1
                if ci < len(vals):
                    page = pages.add_page(dialog_lines(vals[ci]))
                    steps_out.append((1, page, 0, 0))  # EV_CHAT
                else:
                    steps_out.append((12, 0, 0, 0))    # EV_NOP
            elif step == 'appear':
                vals = ev.get('appear') or []
                ai = counters['appear']; counters['appear'] += 1
                if ai < len(vals):
                    off = len(appear_defs)
                    for lname, pairs in (vals[ai].get('layer') or {}).items():
                        if lname not in LAYER_BY_NAME:
                            continue
                        lid = LAYER_BY_NAME[lname]
                        for pair in pairs:
                            idx = int(pair[0]); ent = int(pair[1])
                            ov = -1
                            if lname == 'monster':
                                ov_raw = compat_spawn.get(str(idx))
                                if ov_raw is not None:
                                    ov = int(ov_raw)
                            appear_defs.append((lid, idx, ent, ov))
                    cnt = len(appear_defs) - off
                    steps_out.append((2, off, cnt, 0))  # EV_APPEAR
                else:
                    steps_out.append((12, 0, 0, 0))
            elif step == 'disappear':
                vals = ev.get('disappear') or []
                di = counters['disappear']; counters['disappear'] += 1
                if di < len(vals):
                    off = len(remove_defs)
                    for lname, idxs in (vals[di] or {}).items():
                        if lname not in LAYER_BY_NAME:
                            continue
                        lid = LAYER_BY_NAME[lname]
                        for idx in idxs:
                            remove_defs.append((lid, int(idx)))
                    cnt = len(remove_defs) - off
                    steps_out.append((3, off, cnt, 0))  # EV_DISAPPEAR
                else:
                    steps_out.append((12, 0, 0, 0))
            elif step == 'move':
                vals = ev.get('move') or []
                mi = counters['move']; counters['move'] += 1
                if mi < len(vals):
                    off = len(move_defs)
                    for lname, movelist in (vals[mi].get('path') or {}).items():
                        if lname not in LAYER_BY_NAME:
                            continue
                        lid = LAYER_BY_NAME[lname]
                        cmap = compat_move.get(lname) or {}
                        for mv in movelist:
                            if len(mv) < 3:
                                continue
                            src = int(mv[1]); dst = int(mv[2])
                            compat_id = int(cmap.get(str(dst), 0)) if isinstance(cmap, dict) else 0
                            move_defs.append((lid, src, dst, compat_id))
                    cnt = len(move_defs) - off
                    steps_out.append((4, off, cnt, 0))  # EV_MOVE
                else:
                    steps_out.append((12, 0, 0, 0))
            elif step == 'specialMove':
                sm = ev.get('specialMove') or {}
                src_list = (sm.get('move') or {}).get('from') or []
                off = len(special_removes)
                for s in src_list:
                    special_removes.append(int(s))
                steps_out.append((5, off, len(src_list), 0))  # EV_SPECIAL_MOVE
            elif step == 'do':
                if ev.get('do') is not None:
                    steps_out.append((6, int(ev['do']), 0, 0))  # EV_DO
                else:
                    steps_out.append((12, 0, 0, 0))
            elif step == 'show':
                if ev.get('show') is not None:
                    steps_out.append((7, int(ev['show']), 0, 0))  # EV_SHOW
                else:
                    steps_out.append((12, 0, 0, 0))
            elif step == 'weak':
                wi = ev.get('weak') or []
                if len(wi) >= 2:
                    pct = int(round(float(wi[1]) * 100))
                    steps_out.append((8, int(wi[0]), pct, 0))  # EV_WEAK
                else:
                    steps_out.append((12, 0, 0, 0))
            elif step == 'jump':
                j = ev.get('jump') or []
                if len(j) >= 3:
                    steps_out.append((9, int(j[0]), int(j[2]) * W + int(j[1]), 0))  # EV_JUMP
                else:
                    steps_out.append((12, 0, 0, 0))
            elif step == 'sceneAppear':
                sc = ev.get('sceneAppear') or []
                if len(sc) >= 2:
                    steps_out.append((10, int(sc[0]), int(sc[1]), 0))  # EV_SCENE_APPEAR
                else:
                    steps_out.append((12, 0, 0, 0))
            elif step == 'clearNpcEvent':
                if ev.get('clearNpcEvent') is not None:
                    steps_out.append((11, int(ev['clearNpcEvent']), 0, 0))  # EV_CLEAR_NPC_EVENT
                else:
                    steps_out.append((12, 0, 0, 0))
            else:
                # sceneDisappear / beAttack / sound / stopSound
                steps_out.append((12, 0, 0, 0))

        md_offset = len(monster_door_defs)
        md_count = 0
        md = ev.get('monsterDoor')
        if isinstance(md, dict):
            for mkey, dlist in md.items():
                doors = [int(x) for x in dlist][:8]
                monster_door_defs.append({
                    'monsters': mask_list(csv_ints(mkey)),
                    'doorCount': len(doors),
                    'doors': doors,
                })
                md_count += 1

        fs_floor, fs_mask = -1, [0, 0, 0, 0, 0]
        rule_fs = rules.get('event_first_strike', {}).get(str(eid))
        if isinstance(rule_fs, dict):
            fs_floor = int(rule_fs.get('floor', -1))
            for mid in rule_fs.get('monster_ids', []):
                mid = int(mid)
                if 0 <= mid < 160:
                    fs_mask[mid >> 5] |= (1 << (mid & 31))

        event_defs[eid] = {
            'saveFloor': int(ev['save']) if ev.get('save') is not None else -1,
            'firstStrikeFloor': fs_floor,
            'firstStrikeMask': fs_mask,
            'stepOffset': step_offset,
            'stepCount': len(steps_out),
            'monsterDoorCount': md_count,
            'monsterDoorOffset': md_offset,
        }
        all_steps.extend(steps_out)

    # ---------------- 生成 C++ ----------------
    out = []
    w = out.append

    w('// 自动生成：firmware/tools/export_data.py  —— 请勿手改')
    w('#include "game_data.h"')
    w('')
    w('namespace mt {')
    w('')

    # strings
    w('const char* const kStrings[] = {')
    for s in strings.items:
        w('    ' + strings.cxx(s) + ',')
    w('};')
    w('const uint16_t kStringCount = %d;' % len(strings.items))
    w('')

    w('const TextPageRef kTextPages[] = {')
    for first, cnt in pages.pages:
        w('    {%d, %d, 0},' % (first, cnt))
    w('};')
    w('const uint16_t kTextLines[] = {')
    line_buf = []
    for i in range(0, len(pages.lines), 20):
        line_buf.append('    ' + ', '.join(str(x) for x in pages.lines[i:i + 20]) + ',')
    w('\n'.join(line_buf))
    w('};')
    w('')

    # floor init
    w('const FloorInit kFloorInit[FLOOR_COUNT] = {')
    for fi in floor_inits:
        w('    { // floor')
        w('        {')
        for m in fi['masks']:
            w('            {{%du, %du, %du, %du}},' % tuple(m))
        w('        },')
        w('        %du, %d, %d, %d, %d, %d' % (fi['cellOffset'], fi['cellCount'], fi['doorGroupCount'], fi['doorGroupOffset'], fi['monsterEventCount'], fi['monsterEventOffset']))
        w('    },')
    w('};')
    w('')

    w('const CellDef kFloorCells[] = {')
    for i in range(0, len(all_cells), 4):
        chunk = all_cells[i:i + 4]
        w('    ' + ' '.join('{%d,%d,%d,%d,%d},' % c for c in chunk))
    w('};')
    w('')

    w('const DoorGroup kDoorGroups[] = {')
    for dg in all_door_groups:
        w('    {')
        w('        {{%du,%du,%du,%du}}, {{%du,%du,%du,%du}}, %d, 0, {' % (tuple(dg['doors']) + tuple(dg['monsters']) + (len(dg['rewards']),)))
        rewards = dg['rewards'] + [(0, 0, 0)] * (4 - len(dg['rewards']))
        w('            ' + ', '.join('{%d,%d,%d,0}' % r for r in rewards))
        w('        }')
        w('    },')
    w('};')
    w('')

    w('const MonsterEvent kMonsterEvents[] = {')
    for me in all_monster_events:
        w('    {%d, 0, %d, {%s}, {%s}},' % (me['type'], me['eventId'],
          ', '.join('%du' % x for x in me['remaining']), ', '.join('%du' % x for x in me['mustExist'])))
    w('};')
    w('')

    w('const DoorEvents kDoorEvents[FLOOR_COUNT] = {')
    for de in floor_door_events:
        w('    {%d, %d, {%s}, %d, %d, {%s}, {%s}, %d, %d, %d, %d},' % (
            de['hasAppear'], de['appearEvent'], ', '.join('%du' % x for x in de['appearRemaining']),
            de['hasDisappear'], de['disappearEvent'],
            ', '.join('%du' % x for x in de['disappearRemaining']),
            ', '.join('%du' % x for x in de['disappearCancel']),
            de['hasMonsterCondition'], de['condDoor'], de['condMonster'], de['wallShow']))
    w('};')
    w('')

    w('const AftermathDef kAftermaths[] = {')
    for ad in aftermaths:
        addprop = ad['addProp'] + [(0, 0)] * (4 - len(ad['addProp']))
        addwall = ad['addWall'] + [0] * (8 - len(ad['addWall']))
        w('    {%d, %d, {{%s}}, {{%s}}, %d, {%s}, {%s}, %d, {%s}},' % (
            ad['floor'], ad['index'],
            ', '.join('%du' % x for x in ad['removeDoor']),
            ', '.join('%du' % x for x in ad['removeWall']),
            len(ad['addProp']),
            ', '.join('%d' % p[0] for p in addprop),
            ', '.join('%d' % p[1] for p in addprop),
            len(ad['addWall']),
            ', '.join('%d' % x for x in addwall)))
    if not aftermaths:
        w('    {0, 0, {{0,0,0,0}}, {{0,0,0,0}}, 0, {0,0,0,0}, {0,0,0,0}, 0, {0,0,0,0,0,0,0,0}},')
    w('};')
    w('const uint8_t kAftermathCount = %d;' % len(aftermaths))
    w('')

    w('const WallRevealRule kWallRevealRules[] = {')
    for r in wall_reveals:
        w('    {%d, %d, %d, %d},' % r)
    if not wall_reveals:
        w('    {0, 0, 0, 0},')
    w('};')
    w('const uint8_t kWallRevealCount = %d;' % len(wall_reveals))
    w('')
    w('const RevealRule kRevealRules[] = {')
    for r in reveal_rules:
        w('    {%d, %d, %d, %d},' % r)
    if not reveal_rules:
        w('    {0, 0, 0, 0},')
    w('};')
    w('const uint8_t kRevealCount = %d;' % len(reveal_rules))
    w('')

    # monsters
    w('const MonsterDef kMonsters[134] = {')
    for mid in range(134):
        e = monster_entries.get(mid)
        if e is None:
            w('    {"", 0, 0, 0, 0, -1, 0, 0, 0, 0, 0, 0, 0},')
        else:
            w('    {kStrings[%d], %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, 0},' % (
                e['name'], e['hp'], e['atk'], e['def'], e['gold'], e['eventId'],
                e['magicValue'], e['magicKind'], e['extraItem'], e['bigKind'], e['boss'], e['firstAttack']))
    w('};')
    w('')

    # props
    w('const PropDef kProps[MAX_ITEM_ID + 1] = {')
    w('    {"", "", 0, 0, 0, 0, 0},')
    for pid in range(1, 33):
        e = prop_entries[pid]
        w('    {kStrings[%d], kStrings[%d], %d, %d, %d, %d, 0},' % (
            e['name'], e['desc'], e['value'], e['type'], e['initNum'], e['consumption']))
    w('};')
    w('')

    # npcs
    w('const NpcDef kNpcs[40] = {')
    w('    {"", 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, 0, 0, 0, 0, 0, {0,0,0,0}, {0,0,0,0}, 0, {0,0}, 0, {0,0}, 0, 0, {0,0}},')
    for nid in range(1, 40):
        e = npc_entries[nid]
        props_pad = e['props'] + [(0, 0)] * (4 - len(e['props']))
        moves_pad = e['moves'] + [0] * (2 - len(e['moves']))
        walls_pad = e['walls'] + [0] * (2 - len(e['walls']))
        w('    {kStrings[%d], %d, %d, 0, %d, %d, 0, %d, %d, %d, %d, %d, %d, %d, %d, %d, {%s}, {%s}, %d, {%s}, %d, {%s}, %d, %d, {0,0}},' % (
            e['name'], e['talkPageOffset'], e['talkPageCount'], e['eventTalkPageOffset'], e['eventTalkPageCount'],
            e['eventId'], e['gold'], e['propGold'], e['hp'], e['atkVal'], e['defVal'], e['atkPercent'], e['defPercent'],
            len(e['props']), ', '.join('%d' % p[0] for p in props_pad), ', '.join('%d' % p[1] for p in props_pad),
            len(e['moves']), ', '.join('%d' % x for x in moves_pad),
            len(e['walls']), ', '.join('%d' % x for x in walls_pad),
            e['type'], e['unlimit']))
    w('};')
    w('')

    # events
    w('const EventDef kEvents[28] = {')
    w('    {-1, -1, {0,0,0,0,0}, 0, 0, 0, 0, 0},')
    for eid in range(1, 28):
        e = event_defs.get(eid)
        if e is None:
            w('    {-1, -1, {0,0,0,0,0}, 0, 0, 0, 0, 0},')
            continue
        w('    {%d, %d, {%s}, %d, %d, %d, %d, 0},' % (
            e['saveFloor'], e['firstStrikeFloor'],
            ', '.join('%du' % x for x in e['firstStrikeMask']),
            e['stepOffset'], e['stepCount'], e['monsterDoorCount'], e['monsterDoorOffset']))
    w('};')
    w('')

    w('const EventStep kEventSteps[] = {')
    for op, a, b, c in all_steps:
        w('    {%d, %d, %d, %d},' % (op, a, b, c))
    w('};')
    w('')
    w('const AppearDef kAppearDefs[] = {')
    for lid, idx, ent, ov in appear_defs:
        w('    {%d, %d, %d, %d},' % (lid, idx, ent, ov))
    if not appear_defs:
        w('    {0, 0, 0, -1},')
    w('};')
    w('')
    w('const RemoveDef kRemoveDefs[] = {')
    for lid, idx in remove_defs:
        w('    {%d, %d},' % (lid, idx))
    if not remove_defs:
        w('    {0, 0},')
    w('};')
    w('')
    w('const MoveDef kMoveDefs[] = {')
    for lid, src, dst, cid in move_defs:
        w('    {%d, %d, %d, %d},' % (lid, src, dst, cid))
    if not move_defs:
        w('    {0, 0, 0, 0},')
    w('};')
    w('')
    w('const int16_t kSpecialRemoveIdx[] = {')
    if special_removes:
        w('    ' + ', '.join(str(x) for x in special_removes) + ',')
    else:
        w('    0,')
    w('};')
    w('')
    w('const MonsterDoorDef kMonsterDoorDefs[] = {')
    for md in monster_door_defs:
        doors_pad = md['doors'] + [0] * (8 - len(md['doors']))
        w('    {{%s}, %d, {%s}},' % (', '.join('%du' % x for x in md['monsters']), md['doorCount'], ', '.join('%d' % x for x in doors_pad)))
    if not monster_door_defs:
        w('    {{0,0,0,0}, 0, {0,0,0,0,0,0,0,0}},')
    w('};')
    w('')
    w('} // namespace mt')
    w('')

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out))

    # 摘要
    print('exported:', OUT)
    print('  cells:', len(all_cells), 'doorGroups:', len(all_door_groups), 'monsterEvents:', len(all_monster_events))
    print('  events:', len(event_defs), 'steps:', len(all_steps), 'appearDefs:', len(appear_defs),
          'removeDefs:', len(remove_defs), 'moveDefs:', len(move_defs), 'monsterDoorDefs:', len(monster_door_defs))
    print('  strings:', len(strings.items), 'pages:', len(pages.pages), 'lines:', len(pages.lines))
    print('  aftermaths:', len(aftermaths), 'wallReveals:', len(wall_reveals), 'revealRules:', len(reveal_rules))


if __name__ == '__main__':
    main()
