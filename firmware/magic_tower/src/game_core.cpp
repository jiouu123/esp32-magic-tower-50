// 魔塔50层 - 可移植游戏引擎实现
// 忠实移植经典 50 层规则：战斗/破防/先攻/属性倍伤/地图魔法/十字架/屠龙匕/幸运金币/
// 钥匙与机关门/暗墙/23F 白墙机关/39F 消失门/41F 墙门/39 类 NPC/4 处商店/32 种道具/27 段脚本事件/存读档
#include "game_core.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>

#ifdef ARDUINO
#include <esp_heap_caps.h>
static void* mt_alloc_psram(size_t n) {
    void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = malloc(n);
    return p;
}
static void mt_free_psram(void* p) { free(p); }
#else
static void* mt_alloc_psram(size_t n) { return malloc(n); }
static void mt_free_psram(void* p) { free(p); }
#endif

namespace mt {

static const int DIR_OFF[4] = {-MAP_W, 1, MAP_W, -1}; // 上 右 下 左
static const int BIG_OFFS[8] = {-1, 1, -12, -11, -10, -23, -22, -21};

static inline int imax(int a, int b) { return a > b ? a : b; }

static bool isBigOccupiedOffset(int d) {
    for (int i = 0; i < 8; ++i)
        if (BIG_OFFS[i] == d) return true;
    return false;
}

// ---------------------------------------------------------------------------
// 文本页访问
// ---------------------------------------------------------------------------
size_t dialogPageLineCount(int pageIndex) {
    if (pageIndex < 0) return 0;
    return kTextPages[pageIndex].lineCount;
}

const char* dialogPageLine(int pageIndex, int lineNo) {
    const TextPageRef& p = kTextPages[pageIndex];
    if (lineNo < 0 || lineNo >= p.lineCount) return "";
    return kStrings[kTextLines[p.firstLine + lineNo]];
}

// ---------------------------------------------------------------------------
// 构造/销毁/初始化
// ---------------------------------------------------------------------------
GameCore::GameCore(GameHost* host) : host_(host) {
    memset(floors_, 0, sizeof(floors_));
    for (int i = 0; i < FLOOR_COUNT; ++i) level_event_cache_[i] = -1;
    resetGame();
}

GameCore::~GameCore() { clearAllFloors(); }

void GameCore::clearAllFloors() {
    for (int i = 0; i < FLOOR_COUNT; ++i) {
        if (floors_[i]) {
            mt_free_psram(floors_[i]);
            floors_[i] = nullptr;
        }
    }
}

FloorState* GameCore::ensureFloor(int level) {
    if (level < 0 || level >= FLOOR_COUNT) return nullptr;
    if (floors_[level]) return floors_[level];
    FloorState* st = (FloorState*)mt_alloc_psram(sizeof(FloorState));
    if (!st) return nullptr;
    memset(st, 0, sizeof(FloorState));
    const FloorInit& fi = kFloorInit[level];
    uint32_t p = fi.cellOffset;
    for (int layer = 0; layer < LAYER_COUNT; ++layer) {
        for (int i = 0; i < CELL_COUNT; ++i) {
            if (fi.mask[layer].test(i)) {
                const CellDef& cd = kFloorCells[p++];
                Cell& c = st->cells[layer][i];
                c.id = cd.id;
                c.flags = cd.flags;
                c.x1 = cd.x1;
                c.x2 = cd.x2;
                c.x3 = cd.x3;
                c.ev = 0;
            }
        }
    }
    st->doorGroupCount = fi.doorGroupCount;
    for (int g = 0; g < fi.doorGroupCount; ++g) st->doorGroups[g] = kDoorGroups[fi.doorGroupOffset + g];
    st->monsterEventCount = fi.monsterEventCount;
    for (int m = 0; m < fi.monsterEventCount; ++m) {
        const MonsterEvent& src = kMonsterEvents[fi.monsterEventOffset + m];
        st->monsterEvents[m] = src;
        st->monsterEvents[m].cancelled = 0;
    }
    st->doorEvents = kDoorEvents[level];
    st->aftermathDone = 0;
    st->initialized = 1;
    floors_[level] = st;
    return st;
}

// 共享的空楼层回落对象（仅一份，避免额外占用内部 RAM）
static FloorState& emptyFloorState() {
    static FloorState empty;
    static bool inited = false;
    if (!inited) {
        memset(&empty, 0, sizeof(empty));
        empty.doorEvents.wallShow = -1;
        inited = true;
    }
    return empty;
}

const FloorState& GameCore::state(int level) const {
    if (level >= 0 && level < FLOOR_COUNT && floors_[level]) return *floors_[level];
    return emptyFloorState();
}

FloorState& GameCore::state(int level) {
    if (level < 0 || level >= FLOOR_COUNT) level = 0;
    FloorState* st = ensureFloor(level);
    if (st) return *st;
    // 分配失败（如 PSRAM 未启用/耗尽）时退回空楼层，避免空指针解引用
    return emptyFloorState();
}

void GameCore::resetGame() {
    clearAllFloors();
    hero_ = Hero();
    uint64_t vm = visited_mask_;
    (void)vm;
    visited_mask_ = 0;
    markVisited(1);
    for (int i = 0; i < FLOOR_COUNT; ++i) level_event_cache_[i] = -1;
    shop_purchases_ = 0;
    defeated_monsters_ = 0;
    steps_taken_ = 0;
    started_at_ = host_ ? host_->nowSeconds() : 0;
    game_won_ = false;
    active_ = ActiveEvent();
    stack_size_ = 0;
    event_waiting_monster_ = false;
    resume_event_after_dialog_ = false;
    pending_kind_ = 0;
    pending_index_ = -1;
    pending_event_talk_ = false;
    choice_kind_ = 0;
    choice_npc_index_ = -1;
    choice_targets_.clear();
    ensureFloor(1);
    emitState();
}

Cell* GameCore::visibleCell(int layer, int idx) {
    if (idx < 0 || idx >= CELL_COUNT) return nullptr;
    Cell& c = state(hero_.floor).cells[layer][idx];
    if (c.id == 0 || (c.flags & F_HIDDEN)) return nullptr;
    return &c;
}

const Cell* GameCore::visibleCell(int layer, int idx) const {
    if (idx < 0 || idx >= CELL_COUNT) return nullptr;
    const Cell& c = state(hero_.floor).cells[layer][idx];
    if (c.id == 0 || (c.flags & F_HIDDEN)) return nullptr;
    return &c;
}

// ---------------------------------------------------------------------------
// 基础工具
// ---------------------------------------------------------------------------
bool GameCore::sameNeighbor(int a, int b) {
    if (b < 0 || b >= CELL_COUNT) return false;
    int dx = abs((a % MAP_W) - (b % MAP_W));
    int dy = abs((a / MAP_W) - (b / MAP_W));
    return dx + dy == 1;
}

int GameCore::pickupRatio(int level) {
    int r = (level + 9) / 10; // ceil(level/10)
    if (level <= 0) r = 1;
    if (r < 1) r = 1;
    if (r > 5) r = 5;
    return r;
}

int GameCore::shopCost(int purchases) { return 20 + 10 * purchases * (purchases + 1); }

int GameCore::shopRatioForFloor(int level) {
    switch (level) {
        case 4: return 1;
        case 12: return 2;
        case 32: return 4;
        case 46: return 5;
        default: break;
    }
    int r = (level + 9) / 10;
    return r < 1 ? 1 : r;
}

int GameCore::holyWaterGain() const {
    double v = 0.74 * (double)(hero_.attack + hero_.defence);
    return (int)floor(v + 0.5) * 10;
}

bool GameCore::hasMagicImmunity() const {
    return hero_.magic_immune || hero_.shield_id == 17;
}

int GameCore::itemCount(int itemId) const {
    if (itemId < 0 || itemId > MAX_ITEM_ID) return 0;
    return hero_.items[itemId];
}

void GameCore::addItem(int itemId, int amount) {
    if (itemId < 1 || itemId > MAX_ITEM_ID) return;
    int v = (int)hero_.items[itemId] + amount;
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    hero_.items[itemId] = (uint8_t)v;
}

bool GameCore::wallCanBreak(const Cell& c) const {
    if (c.id == 0 || (c.flags & F_HIDDEN)) return false;
    return (c.flags & F_CAN_BREAK) != 0;
}

// ---------------------------------------------------------------------------
// 怪物属性/伤害预测
// ---------------------------------------------------------------------------
GameCore::MonsterStats GameCore::monsterStats(const Cell& cell) const {
    MonsterStats s;
    s.id = cell.id;
    const MonsterDef* d = (cell.id < 134) ? &kMonsters[cell.id] : nullptr;
    if (!d) d = &kMonsters[0];
    s.def = d;
    s.hp = cell.x1 > 0 ? cell.x1 : (int)d->hp;
    s.atk = cell.x2 > 0 ? cell.x2 : (int)d->atk;
    s.def_ = cell.x3 > 0 ? cell.x3 : (int)d->def;
    s.gold = d->gold;
    s.eventId = cell.ev > 0 ? cell.ev : d->eventId;
    s.firstAttack = d->firstAttack || (cell.flags & F_FIRST_ATTACK);
    s.magicKind = d->magicKind;
    s.magicValue = d->magicValue;
    s.extraItem = d->extraItem;
    return s;
}

int GameCore::predictedDamageCell(const Cell& cell) const {
    MonsterStats ms = monsterStats(cell);
    int atk = hero_.attack;
    if (ms.extraItem > 0 && itemCount(ms.extraItem) > 0) atk *= 2;
    int perHit = atk - ms.def_;
    if (perHit <= 0) return -1;
    int heroHits = (ms.hp + perHit - 1) / perHit;
    int monsterHits = heroHits - 1;
    if ((cell.flags & F_FIRST_ATTACK) || ms.firstAttack) monsterHits += 1;
    int dmg = monsterHits * imax(0, ms.atk - (int)hero_.defence);
    return dmg;
}

int GameCore::predictedDamageId(int monsterId) const {
    Cell c;
    memset(&c, 0, sizeof(c));
    c.id = (uint16_t)monsterId;
    return predictedDamageCell(c);
}

// ---------------------------------------------------------------------------
// 地图魔法 (40F+ 巫师与魔法警卫)
// ---------------------------------------------------------------------------
int GameCore::mapMagicResultingHp(const FloorState& st, int index, int startingHp) const {
    int result = startingHp;
    for (int d = 0; d < 4; ++d) {
        int mi = index + DIR_OFF[d];
        if (!sameNeighbor(index, mi)) continue;
        const Cell& mc = st.cells[L_MONSTER][mi];
        if (mc.id == 0 || (mc.flags & F_HIDDEN)) continue;
        if (mc.id != 125 && mc.id != 126) continue;
        result -= (int)kMonsters[mc.id].magicValue;
    }
    if (result <= 0) return result;
    for (int k = 0; k < 2; ++k) {
        int off = (k == 0) ? 1 : MAP_W;
        int left = index - off, right = index + off;
        if (!sameNeighbor(index, left) || !sameNeighbor(index, right)) continue;
        const Cell& a = st.cells[L_MONSTER][left];
        const Cell& b = st.cells[L_MONSTER][right];
        bool av = a.id != 0 && !(a.flags & F_HIDDEN);
        bool bv = b.id != 0 && !(b.flags & F_HIDDEN);
        if (av && bv && a.id == 130 && b.id == 130) {
            result = (result + 1) / 2; // ceil(result * 0.5)
            break;
        }
    }
    return result;
}

bool GameCore::canSurviveMapMagic(const FloorState& st, int index, int startingHp, int shieldId) const {
    if (hero_.floor < 40 || hasMagicImmunity() || shieldId == 17) return true;
    if (mapMagicResultingHp(st, index, startingHp) > 0) return true;
    notice("踏入此格会被巫师杀死");
    return false;
}

bool GameCore::tileIsClear(const FloorState& st, int index) const {
    if (index < 0 || index >= CELL_COUNT) return false;
    static const int layers[] = {L_BUILDING, L_WALL, L_LAVA, L_DOOR, L_STAIR, L_PROP, L_MONSTER, L_NPC, L_EVENT};
    for (int k = 0; k < 9; ++k) {
        const Cell& c = st.cells[layers[k]][index];
        if (c.id != 0 && !(c.flags & F_HIDDEN)) return false;
    }
    return true;
}

bool GameCore::applyMapMagic(int index) {
    FloorState& st = state(hero_.floor);
    int wizardDamage = 0;
    int movingWizards[4];
    int movingCount = 0;
    bool immune = hasMagicImmunity();
    for (int d = 0; d < 4; ++d) {
        int mi = index + DIR_OFF[d];
        if (!sameNeighbor(index, mi)) continue;
        const Cell& mc = st.cells[L_MONSTER][mi];
        if (mc.id == 0 || (mc.flags & F_HIDDEN)) continue;
        if (mc.id == 125 || mc.id == 126) {
            if (!immune) wizardDamage += (int)kMonsters[mc.id].magicValue;
            if (mc.flags & F_MONSTER_MOVE) movingWizards[movingCount++] = mi;
        }
    }
    if (wizardDamage > 0) {
        if (hero_.hp <= wizardDamage) {
            notice("踏入此格会被巫师杀死");
            return false;
        }
        hero_.hp -= wizardDamage;
    }
    for (int k = 0; k < movingCount; ++k) {
        int mi = movingWizards[k];
        int dest = 2 * mi - index;
        if (dest >= 0 && dest < CELL_COUNT && tileIsClear(st, dest)) {
            st.cells[L_MONSTER][dest] = st.cells[L_MONSTER][mi];
            clearCell(st.cells[L_MONSTER][mi]);
            movingWizards[k] = dest;
        }
    }
    if (immune) return true;
    for (int k = 0; k < 2; ++k) {
        int off = (k == 0) ? 1 : MAP_W;
        int left = index - off, right = index + off;
        if (!sameNeighbor(index, left) || !sameNeighbor(index, right)) continue;
        const Cell& a = st.cells[L_MONSTER][left];
        const Cell& b = st.cells[L_MONSTER][right];
        bool av = a.id != 0 && !(a.flags & F_HIDDEN);
        bool bv = b.id != 0 && !(b.flags & F_HIDDEN);
        if (av && bv && a.id == 130 && b.id == 130) {
            hero_.hp = (hero_.hp + 1) / 2; // ceil(hp * 0.5)
            break;
        }
    }
    return true;
}

bool GameCore::settleMapMagicBeforeEntry(int index) {
    if (!collisionWillEnter(index)) return true;
    FloorState& st = state(hero_.floor);
    if (!canSurviveMapMagic(st, index, hero_.hp, hero_.shield_id)) return false;
    if (hero_.floor < 40) return true;
    return applyMapMagic(index);
}

bool GameCore::collisionWillEnter(int index) const {
    const FloorState& st = state(hero_.floor);
    const Cell& hd = st.cells[L_DOOR][index];
    if (hd.id != 0 && (hd.flags & F_HIDDEN) && (hd.flags & F_APPEAR_DOOR)) return false;
    const Cell& bd = st.cells[L_BUILDING][index];
    if (bd.id != 0 && !(bd.flags & F_HIDDEN)) return false;
    const Cell& wall = st.cells[L_WALL][index];
    if (wall.id != 0 && !(wall.flags & F_HIDDEN)) return false;
    const Cell& lava = st.cells[L_LAVA][index];
    if (lava.id != 0 && !(lava.flags & F_HIDDEN)) return false;
    const Cell& prop = st.cells[L_PROP][index];
    if (prop.id != 0 && !(prop.flags & F_HIDDEN)) return true;
    const Cell& door = st.cells[L_DOOR][index];
    if (door.id != 0 && !(door.flags & F_HIDDEN)) return false;
    if (monsterOwnerAt(index) >= 0) return false;
    const Cell& npc = st.cells[L_NPC][index];
    if (npc.id != 0 && !(npc.flags & F_HIDDEN)) return false;
    return true;
}

// ---------------------------------------------------------------------------
// 怪物占位
// ---------------------------------------------------------------------------
int GameCore::monsterOwnerAt(int index) const {
    const FloorState& st = state(hero_.floor);
    if (index < 0 || index >= CELL_COUNT) return -1;
    const Cell& direct = st.cells[L_MONSTER][index];
    if (direct.id != 0 && !(direct.flags & F_HIDDEN)) return index;
    for (int owner = 0; owner < CELL_COUNT; ++owner) {
        const Cell& c = st.cells[L_MONSTER][owner];
        if (c.id != 0 && !(c.flags & F_HIDDEN) && (c.flags & F_BIG)) {
            if (isBigOccupiedOffset(index - owner)) return owner;
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------
// 道具拾取 / 门 / 战斗
// ---------------------------------------------------------------------------
void GameCore::collectProp(int index, Cell& cell) {
    int propId = cell.id;
    const PropDef& info = (propId >= 0 && propId <= MAX_ITEM_ID) ? kProps[propId] : kProps[0];
    clearCell(cell);
    int ratio = pickupRatio(hero_.floor);
    switch (info.type) {
        case 1: addItem(propId, 1); break;
        case 2: hero_.hp += info.value * ratio; break;
        case 3: hero_.attack += info.value * ratio; break;
        case 4: hero_.defence += info.value * ratio; break;
        case 5:
            hero_.sword_id = propId;
            hero_.attack += info.value;
            break;
        case 6:
            hero_.shield_id = propId;
            hero_.defence += info.value;
            if (propId == 17) hero_.magic_immune = true;
            break;
        default: addItem(propId, info.initNum); break;
    }
    char buf[96];
    snprintf(buf, sizeof(buf), "获得 %s", info.name);
    notice(buf);
}

GameCore::Outcome GameCore::openDoor(int index, Cell& cell) {
    int doorId = cell.id;
    if (doorId >= 1001 && doorId <= 1003) {
        int keyId = doorId - 1000;
        if (itemCount(keyId) <= 0) {
            static const char* keyNames[3] = {"黄", "蓝", "红"};
            char buf[64];
            snprintf(buf, sizeof(buf), "缺少%s钥匙", keyNames[keyId - 1]);
            notice(buf);
            return {false, false};
        }
        FloorState& st = state(hero_.floor);
        if (!canSurviveMapMagic(st, index, hero_.hp, hero_.shield_id)) return {false, false};
        addItem(keyId, -1);
        clearCell(cell);
        triggerDisappearDoorEvent(st, index);
        return {false, true};
    }
    if (doorId == 1006 && !(cell.flags & (F_APPEAR_DOOR | F_HIDE_DOOR | F_PASSIVE_DOOR))) {
        FloorState& st = state(hero_.floor);
        if (!canSurviveMapMagic(st, index, hero_.hp, hero_.shield_id)) return {false, false};
        clearCell(cell);
        if (st.doorEvents.wallShow >= 0) showHiddenIndex(st.doorEvents.wallShow);
        return {false, true};
    }
    notice("这扇门由机关控制");
    return {false, false};
}

GameCore::Outcome GameCore::fightMonster(int owner, bool fromEvent, int entryIndex) {
    FloorState& st = state(hero_.floor);
    Cell& cell = st.cells[L_MONSTER][owner];
    MonsterStats ms = monsterStats(cell);
    int monsterId = cell.id;
    const char* monsterName = ms.def->name;
    int effAtk = hero_.attack;
    if (ms.extraItem > 0 && itemCount(ms.extraItem) > 0) effAtk *= 2;
    int perHit = effAtk - ms.def_;
    if (perHit <= 0) {
        notice("攻击力不足，无法破防");
        return {false, false};
    }
    int heroHits = (ms.hp + perHit - 1) / perHit;
    int monsterHits = heroHits - 1;
    if ((cell.flags & F_FIRST_ATTACK) || ms.firstAttack) monsterHits += 1;
    int received = monsterHits * imax(0, ms.atk - (int)hero_.defence);
    int hpBefore = hero_.hp;
    int hpAvailable = hpBefore;
    if (!fromEvent && hero_.floor >= 40) {
        int targetIndex = (entryIndex < 0) ? owner : entryIndex;
        if (!hasMagicImmunity()) hpAvailable = mapMagicResultingHp(st, targetIndex, hpAvailable);
    }
    if (hpAvailable <= received) {
        char buf[128];
        snprintf(buf, sizeof(buf), "战斗与目标格场伤共需 %d 生命，当前生命不足", received + (hpBefore - hpAvailable));
        notice(buf);
        return {false, false};
    }
    // 40F+ 魔法领域：hpAvailable 已扣除目标格场伤，胜利后连同战斗伤害一起结算
    hero_.hp = hpAvailable - received;
    int totalLoss = hpBefore - hero_.hp;
    int goldRatio = itemCount(27) > 0 ? 2 : 1;
    hero_.gold += ms.gold * goldRatio;
    defeated_monsters_ += 1;
    clearCell(cell);
    triggerMonsterRemoved(owner);
    if (ms.eventId >= 0) {
        startEvent(ms.eventId, -1);
    } else if (monsterId == 133 && hero_.floor == 50) {
        winGame();
    }
    if (totalLoss > 0) {
        char buf[128];
        snprintf(buf, sizeof(buf), "击败 %s，损失 %d 生命", monsterName, totalLoss);
        notice(buf);
    }
    return {false, true};
}

// ---------------------------------------------------------------------------
// 碰撞处理
// ---------------------------------------------------------------------------
GameCore::Outcome GameCore::collide(int index, bool fromEvent) {
    FloorState& st = state(hero_.floor);

    // 隐身暗门 (appear)
    {
        Cell& hd = st.cells[L_DOOR][index];
        if (hd.id != 0 && (hd.flags & F_HIDDEN) && (hd.flags & F_APPEAR_DOOR)) {
            hd.flags &= ~F_HIDDEN;
            triggerAppearDoorEvent(st, index);
            notice("暗门出现了");
            return {false, true};
        }
    }
    // 商店建筑
    {
        Cell& bd = st.cells[L_BUILDING][index];
        if (bd.id != 0 && !(bd.flags & F_HIDDEN)) {
            requestShop();
            return {false, false};
        }
    }
    // 墙
    {
        Cell& wall = st.cells[L_WALL][index];
        if (wall.id != 0 && !(wall.flags & F_HIDDEN)) {
            if (wall.flags & F_APPEAR_PUZZLE) {
                wall.flags &= ~F_APPEAR_PUZZLE;
                triggerAppearDoorEvent(st, index);
                notice("白墙机关发生了变化");
                return {false, true};
            }
            if (wall.flags & F_SECRET) {
                clearCell(wall);
                revealAfterSecretOpen(index);
                notice("发现了暗墙通道");
                return {false, true};
            }
            if ((wall.flags & F_WALL_DOOR) && !(wall.flags & (F_APPEAR_DOOR | F_HIDE_DOOR | F_PASSIVE_DOOR))) {
                if (!wallDoorRequirementsMet(index)) {
                    notice("机关尚未解除");
                    return {false, false};
                }
                clearCell(wall);
                if (st.doorEvents.wallShow == index) {
                    showHiddenIndex(index);
                    st.doorEvents.wallShow = -1;
                }
                return {false, true};
            }
            return {false, false};
        }
    }
    // 熔岩
    {
        Cell& lava = st.cells[L_LAVA][index];
        if (lava.id != 0 && !(lava.flags & F_HIDDEN)) {
            notice("熔岩挡住了去路");
            return {false, false};
        }
    }
    // 道具
    {
        Cell& prop = st.cells[L_PROP][index];
        if (prop.id != 0 && !(prop.flags & F_HIDDEN)) {
            collectProp(index, prop);
            return {true, true};
        }
    }
    // 门
    {
        Cell& door = st.cells[L_DOOR][index];
        if (door.id != 0 && !(door.flags & F_HIDDEN)) {
            return openDoor(index, door);
        }
    }
    // 怪物
    {
        int owner = monsterOwnerAt(index);
        if (owner >= 0) return fightMonster(owner, fromEvent, index);
    }
    // 楼梯
    {
        Cell& stair = st.cells[L_STAIR][index];
        if (stair.id != 0 && !(stair.flags & F_HIDDEN)) {
            switchFloor(stair.x1, stair.x2);
            return {false, true};
        }
    }
    // NPC
    {
        Cell& npc = st.cells[L_NPC][index];
        if (npc.id != 0 && !(npc.flags & F_HIDDEN)) {
            interactNpc(index, npc);
            return {false, false};
        }
    }
    // 事件格
    {
        Cell& ev = st.cells[L_EVENT][index];
        if (ev.id != 0 && !(ev.flags & F_HIDDEN)) {
            hero_.index = index;
            startEvent(ev.id, index);
            return {false, false};
        }
    }
    return {true, true};
}

bool GameCore::move(int dir) {
    if (game_won_ || (active_.active && !event_waiting_monster_) || pending_kind_ != 0) return false;
    if (dir < 0 || dir > 3) return false;
    hero_.direction = dir;
    int oldIndex = hero_.index;
    int ox = oldIndex % MAP_W, oy = oldIndex / MAP_W;
    int tx = ox + ((dir == 1) ? 1 : (dir == 3) ? -1 : 0);
    int ty = oy + ((dir == 0) ? -1 : (dir == 2) ? 1 : 0);
    if (tx < 0 || tx >= MAP_W || ty < 0 || ty >= MAP_H) {
        emitState();
        return false;
    }
    int target = ty * MAP_W + tx;
    if (!settleMapMagicBeforeEntry(target)) {
        emitState();
        return false;
    }
    Outcome out = collide(target, false);
    if (out.move) hero_.index = target;
    if (out.move) steps_taken_ += 1;
    if (out.changed || out.move) emitState();
    return out.move;
}

// ---------------------------------------------------------------------------
// 机关/门组/怪物移除触发
// ---------------------------------------------------------------------------
bool GameCore::wallDoorRequirementsMet(int index) const {
    for (int i = 0; i < kWallRevealCount; ++i) {
        const WallRevealRule& r = kWallRevealRules[i];
        if (r.floor != hero_.floor || r.index != index) continue;
        if (hero_.index != r.approach) return false;
        if (!visited(r.requiresVisited)) return false;
    }
    return true;
}

void GameCore::revealAfterSecretOpen(int index) {
    for (int i = 0; i < kRevealCount; ++i) {
        const RevealRule& r = kRevealRules[i];
        if (r.floor == hero_.floor && r.index == index) addEntity(r.layer, index, r.id, -1);
    }
}

void GameCore::triggerAppearDoorEvent(FloorState& st, int index) {
    if (!st.doorEvents.hasAppear) return;
    st.doorEvents.appearRemaining.reset(index);
    if (st.doorEvents.appearRemaining.empty()) {
        st.doorEvents.hasAppear = 0;
        startEvent(st.doorEvents.appearEvent, -1);
    }
}

void GameCore::triggerDisappearDoorEvent(FloorState& st, int index) {
    if (!st.doorEvents.hasDisappear) return;
    if (st.doorEvents.disappearCancel.test(index)) {
        st.doorEvents.hasDisappear = 0;
        return;
    }
    if (!st.doorEvents.disappearRemaining.test(index)) return;
    st.doorEvents.disappearRemaining.reset(index);
    if (st.doorEvents.disappearRemaining.empty()) {
        st.doorEvents.hasDisappear = 0;
        startEvent(st.doorEvents.disappearEvent, -1);
    }
}

void GameCore::applyDoorGroupRewards(const DoorGroup& g) {
    for (int i = 0; i < g.rewardCount && i < 4; ++i) {
        const RewardDef& r = g.rewards[i];
        if (r.id > 0) addEntity(r.layer, r.index, r.id, -1);
    }
}

void GameCore::applyScriptedAftermath(FloorState& st, int index) {
    for (int i = 0; i < kAftermathCount; ++i) {
        const AftermathDef& ad = kAftermaths[i];
        if (ad.floor != hero_.floor || ad.index != index) continue;
        if (st.aftermathDone & (1u << i)) continue;
        for (int k = 0; k < CELL_COUNT; ++k) {
            if (ad.removeDoor.test(k)) clearCell(st.cells[L_DOOR][k]);
            if (ad.removeWall.test(k)) clearCell(st.cells[L_WALL][k]);
        }
        for (int k = 0; k < ad.addPropCount && k < 4; ++k) {
            addEntity(L_PROP, ad.addPropIdx[k], ad.addPropId[k], -1);
        }
        for (int k = 0; k < ad.addWallCount && k < 8; ++k) {
            addEntity(L_WALL, ad.addWallIdx[k], 0, -1);
        }
        st.aftermathDone |= (uint8_t)(1u << i);
    }
}

void GameCore::triggerMonsterRemoved(int index) {
    FloorState& st = state(hero_.floor);
    for (int gi = st.doorGroupCount - 1; gi >= 0; --gi) {
        DoorGroup& g = st.doorGroups[gi];
        g.monsters.reset(index);
        if (g.monsters.empty()) {
            for (int k = 0; k < CELL_COUNT; ++k) {
                if (g.doors.test(k)) {
                    clearCell(st.cells[L_DOOR][k]);
                    clearCell(st.cells[L_WALL][k]);
                }
            }
            applyDoorGroupRewards(g);
            for (int k = gi; k + 1 < st.doorGroupCount; ++k) st.doorGroups[k] = st.doorGroups[k + 1];
            st.doorGroupCount -= 1;
        }
    }
    if (st.doorEvents.hasMonsterCondition && st.doorEvents.condMonster == index) {
        int di = st.doorEvents.condDoor;
        Cell* dc = &st.cells[L_DOOR][di];
        if (dc->id == 0) dc = &st.cells[L_WALL][di];
        if (dc->id != 0) dc->flags &= (uint16_t)~(F_APPEAR_DOOR | F_HIDE_DOOR | F_PASSIVE_DOOR);
    }
    applyScriptedAftermath(st, index);

    int eventToStart = 0;
    for (int i = 0; i < st.monsterEventCount; ++i) {
        MonsterEvent& me = st.monsterEvents[i];
        if (me.cancelled) continue;
        if (me.type == 2 && me.mustExist.test(index)) {
            me.cancelled = 1;
            continue;
        }
        me.remaining.reset(index);
        if (me.remaining.empty()) {
            eventToStart = me.eventId;
            me.cancelled = 1;
        }
    }
    if (eventToStart > 0) {
        startEvent(eventToStart, -1);
    } else if (event_waiting_monster_ && active_.active) {
        event_waiting_monster_ = false;
        continueEvent();
    }
}

// ---------------------------------------------------------------------------
// 实体增删 / 显示隐藏
// ---------------------------------------------------------------------------
void GameCore::addEntity(int layer, int index, int id, int overrideEvent) {
    if (layer < 0 || layer >= LAYER_COUNT || index < 0 || index >= CELL_COUNT) return;
    FloorState& st = state(hero_.floor);
    Cell& c = st.cells[layer][index];
    clearCell(c);
    switch (layer) {
        case L_MONSTER:
            c.id = (uint16_t)id;
            c.ev = (overrideEvent > 0) ? (int16_t)overrideEvent : 0;
            break;
        case L_PROP:
            c.id = (uint16_t)id;
            break;
        case L_DOOR:
            c.id = (uint16_t)id;
            break;
        case L_NPC:
            c.id = (uint16_t)id;
            break;
        case L_WALL:
            c.id = 1;
            c.flags = F_CAN_BREAK;
            c.x3 = 0;
            break;
        case L_EVENT:
            c.id = (uint16_t)id;
            break;
        default:
            c.id = (uint16_t)id;
            break;
    }
}

void GameCore::showHiddenIndex(int index) {
    static const int layers[] = {L_WALL, L_DOOR, L_STAIR, L_MONSTER, L_NPC, L_PROP, L_EVENT};
    FloorState& st = state(hero_.floor);
    for (int k = 0; k < 7; ++k) {
        Cell& c = st.cells[layers[k]][index];
        if (c.id != 0 && (c.flags & F_HIDDEN)) {
            c.flags &= (uint16_t)~F_HIDDEN;
            return;
        }
    }
}

void GameCore::weakMonster(int index, int percent) {
    FloorState& st = state(hero_.floor);
    Cell& c = st.cells[L_MONSTER][index];
    if (c.id == 0 || c.id >= 134) return;
    const MonsterDef& d = kMonsters[c.id];
    c.x1 = (int16_t)((int)d.hp * percent / 100);
    c.x2 = (int16_t)((int)d.atk * percent / 100);
    c.x3 = (int16_t)((int)d.def * percent / 100);
}

void GameCore::applyAppear(int offset, int count) {
    for (int i = 0; i < count; ++i) {
        const AppearDef& ad = kAppearDefs[offset + i];
        addEntity(ad.layer, ad.index, ad.id, ad.overrideEvent);
    }
}

void GameCore::applyDisappear(int offset, int count) {
    FloorState& st = state(hero_.floor);
    for (int i = 0; i < count; ++i) {
        const RemoveDef& rd = kRemoveDefs[offset + i];
        if (rd.layer < LAYER_COUNT) clearCell(st.cells[rd.layer][rd.index]);
    }
}

void GameCore::applyMove(int offset, int count) {
    FloorState& st = state(hero_.floor);
    for (int i = 0; i < count; ++i) {
        const MoveDef& md = kMoveDefs[offset + i];
        if (md.layer >= LAYER_COUNT) continue;
        Cell& src = st.cells[md.layer][md.src];
        if (src.id != 0) {
            st.cells[md.layer][md.dst] = src;
            clearCell(src);
        } else if (md.compatId > 0) {
            addEntity(md.layer, md.dst, md.compatId, -1);
        }
    }
}

// ---------------------------------------------------------------------------
// 事件系统
// ---------------------------------------------------------------------------
void GameCore::applyFirstStrike(int eventId) {
    if (eventId <= 0 || eventId >= 28) return;
    const EventDef& ed = kEvents[eventId];
    if (ed.firstStrikeFloor < 0 || ed.firstStrikeFloor != hero_.floor) return;
    FloorState& st = state(hero_.floor);
    for (int i = 0; i < CELL_COUNT; ++i) {
        Cell& c = st.cells[L_MONSTER][i];
        if (c.id == 0) continue;
        if (c.id < 160 && ((ed.firstStrikeMask[c.id >> 5] >> (c.id & 31)) & 1u)) {
            c.flags |= F_FIRST_ATTACK;
        }
    }
}

void GameCore::addMonsterDoorGroups(int eventId) {
    const EventDef& ed = kEvents[eventId];
    FloorState& st = state(hero_.floor);
    for (int i = 0; i < ed.monsterDoorCount; ++i) {
        const MonsterDoorDef& md = kMonsterDoorDefs[ed.monsterDoorOffset + i];
        DoorGroup g;
        memset(&g, 0, sizeof(g));
        g.monsters = md.monsters;
        for (int k = 0; k < md.doorCount; ++k) {
            int di = md.doors[k];
            if (di < 0 || di >= CELL_COUNT) continue;
            g.doors.set(di);
            if (st.cells[L_DOOR][di].id == 0) addEntity(L_DOOR, di, 1004, -1);
        }
        if (st.doorGroupCount < 8) st.doorGroups[st.doorGroupCount++] = g;
    }
}

void GameCore::startEvent(int eventId, int triggerIndex) {
    if (eventId <= 0 || eventId >= 28) return;
    const EventDef& ed = kEvents[eventId];
    if (ed.saveFloor >= 0 && ed.saveFloor != hero_.floor) {
        level_event_cache_[ed.saveFloor] = (int16_t)eventId;
        return;
    }
    if (active_.active) {
        if (stack_size_ < 8) stack_[stack_size_++] = active_;
        else return;
    }
    applyFirstStrike(eventId);
    active_ = ActiveEvent();
    active_.active = true;
    active_.id = (uint8_t)eventId;
    active_.step = 0;
    active_.chat = active_.appear = active_.disappear = active_.move = 0;
    active_.triggerIndex = (int16_t)triggerIndex;
    active_.triggerFloor = (uint8_t)hero_.floor;
    if (ed.monsterDoorCount > 0) addMonsterDoorGroups(eventId);
    continueEvent();
}

void GameCore::continueEvent() {
    while (active_.active) {
        const EventDef& ed = kEvents[active_.id];
        if (active_.step >= ed.stepCount) {
            finishEvent();
            return;
        }
        const EventStep& st = kEventSteps[ed.stepOffset + active_.step];
        active_.step += 1;
        switch (st.op) {
            case EV_WAIT_MONSTER:
                event_waiting_monster_ = true;
                return;
            case EV_CHAT: {
                resume_event_after_dialog_ = true;
                DialogRequest req;
                parseDialogPage(st.a, req);
                emitDialog(req);
                return;
            }
            case EV_APPEAR: applyAppear(st.a, st.b); break;
            case EV_DISAPPEAR: applyDisappear(st.a, st.b); break;
            case EV_MOVE: applyMove(st.a, st.b); break;
            case EV_SPECIAL_MOVE: {
                FloorState& fs = state(hero_.floor);
                for (int i = 0; i < st.b; ++i) {
                    int idx = kSpecialRemoveIdx[st.a + i];
                    if (idx >= 0 && idx < CELL_COUNT) {
                        clearCell(fs.cells[L_MONSTER][idx]);
                        clearCell(fs.cells[L_NPC][idx]);
                    }
                }
                break;
            }
            case EV_DO: {
                int battleIndex = st.a;
                bool hadMonster = monsterOwnerAt(battleIndex) >= 0;
                Outcome out = collide(battleIndex, true);
                if (hadMonster && !out.changed) {
                    active_.step -= 1;
                    event_waiting_monster_ = true;
                    return;
                }
                break;
            }
            case EV_SHOW: showHiddenIndex(st.a); break;
            case EV_WEAK: weakMonster(st.a, st.b); break;
            case EV_JUMP: jumpToFloor(st.a, st.b, true); break;
            case EV_SCENE_APPEAR:
                hero_.hp = 400;
                hero_.attack = 10;
                hero_.defence = 10;
                hero_.sword_id = 0;
                hero_.shield_id = 0;
                jumpToFloor(st.a, st.b, true);
                break;
            case EV_CLEAR_NPC_EVENT: {
                FloorState& fs = state(hero_.floor);
                if (st.a >= 0 && st.a < CELL_COUNT && fs.cells[L_NPC][st.a].id != 0) {
                    fs.cells[L_NPC][st.a].flags |= F_EVENT_CLEARED;
                }
                break;
            }
            case EV_NOP:
            default:
                break;
        }
        if (resume_event_after_dialog_ || event_waiting_monster_) return;
    }
    emitState();
}

void GameCore::finishEvent() {
    int16_t triggerIndex = active_.triggerIndex;
    uint8_t triggerFloor = active_.triggerFloor;
    if (triggerIndex >= 0 && triggerFloor < FLOOR_COUNT) {
        FloorState* fs = ensureFloor(triggerFloor);
        if (fs) clearCell(fs->cells[L_EVENT][triggerIndex]);
    }
    active_ = ActiveEvent();
    event_waiting_monster_ = false;
    emitState();
    if (stack_size_ > 0) {
        active_ = stack_[--stack_size_];
        continueEvent();
    }
}

// ---------------------------------------------------------------------------
// NPC
// ---------------------------------------------------------------------------
static bool npcHasTrade(const NpcDef& info) {
    return info.gold != 0 || info.propGold != 0 || info.hp != 0 || info.atkVal != 0 ||
           info.defVal != 0 || info.propCount > 0;
}

void GameCore::interactNpc(int index, Cell& cell) {
    if (cell.id >= 40) return;
    const NpcDef& info = kNpcs[cell.id];
    if (npcHasTrade(info) && !(cell.flags & F_TRADE_USED)) {
        ChoiceRequest req;
        req.kind = 1;
        req.title = info.name;
        if (info.talkPageCount > 0) {
            const TextPageRef& pg = kTextPages[info.talkPageOffset];
            req.body = kStrings[kTextLines[pg.firstLine]];
        } else {
            req.body = "是否交易？";
        }
        req.options.push_back("接受");
        req.options.push_back("拒绝");
        req.npcIndex = index;
        choice_kind_ = 1;
        choice_npc_index_ = (int16_t)index;
        choice_targets_.clear();
        emitChoice(req);
        return;
    }
    showNpcTalk(index, cell, info);
}

void GameCore::parseDialogPage(int pageIndex, DialogRequest& req) const {
    if (pageIndex < 0) return;
    const TextPageRef& pg = kTextPages[pageIndex];
    for (int i = 0; i < pg.lineCount; ++i) {
        req.lines.push_back(kStrings[kTextLines[pg.firstLine + i]]);
    }
}

void GameCore::showNpcTalk(int index, Cell& cell, const NpcDef& info) {
    bool hasEventTalk = info.eventTalkPageCount > 0;
    bool usesEventTalk = hasEventTalk && !(cell.flags & F_EVENT_CLEARED);
    int page = -1;
    if (usesEventTalk) {
        page = info.eventTalkPageOffset;
    } else {
        int talks = info.talkPageCount;
        if (talks <= 0) {
            DialogRequest req;
            req.lines.push_back("……");
            pending_kind_ = 1;
            pending_index_ = (int16_t)index;
            pending_event_talk_ = false;
            emitDialog(req);
            return;
        }
        int step = cell.x1;
        if (step < 0) step = 0;
        if (step > talks - 1) step = talks - 1;
        page = info.talkPageOffset + step;
    }
    pending_kind_ = 1;
    pending_index_ = (int16_t)index;
    pending_event_talk_ = usesEventTalk;
    DialogRequest req;
    parseDialogPage(page, req);
    emitDialog(req);
}

void GameCore::resolveNpcTrade(int index) {
    FloorState& st = state(hero_.floor);
    if (index < 0 || index >= CELL_COUNT) return;
    Cell& cell = st.cells[L_NPC][index];
    if (cell.id == 0 || cell.id >= 40) return;
    const NpcDef& info = kNpcs[cell.id];
    if (info.propGold < 0 && hero_.gold + info.propGold < 0) {
        notice("金币不足");
        return;
    }
    for (int i = 0; i < info.propCount && i < 4; ++i) {
        int amt = info.propAmts[i];
        if (amt < 0 && itemCount(info.propIds[i]) < -amt) {
            notice("道具数量不足");
            return;
        }
    }
    hero_.gold += info.gold + info.propGold;
    if (info.atkVal != 0) {
        if (info.atkPercent) hero_.attack += (int)((int64_t)hero_.attack * info.atkVal / 10000);
        else hero_.attack += info.atkVal;
    }
    if (info.defVal != 0) {
        if (info.defPercent) hero_.defence += (int)((int64_t)hero_.defence * info.defVal / 10000);
        else hero_.defence += info.defVal;
    }
    if (info.hp != 0) hero_.hp += info.hp;
    for (int i = 0; i < info.propCount && i < 4; ++i) addItem(info.propIds[i], info.propAmts[i]);
    if (!info.unlimit) cell.flags |= F_TRADE_USED;
    showNpcTalk(index, cell, info);
    emitState();
}

void GameCore::moveThief(int index, Cell& cell, const NpcDef& info) {
    FloorState& st = state(hero_.floor);
    if (info.moveCount > 0) {
        int moveStep = cell.x2;
        if (moveStep < 0) moveStep = 0;
        if (moveStep >= info.moveCount) {
            clearCell(cell);
            if (info.eventId >= 0) startEvent(info.eventId, -1);
            return;
        }
        if (moveStep < info.wallCount && moveStep < 2) {
            int wi = info.walls[moveStep];
            if (wi >= 0 && wi < CELL_COUNT) {
                clearCell(st.cells[L_DOOR][wi]);
                clearCell(st.cells[L_WALL][wi]);
            }
        }
        int dest = moveStep < 2 ? info.moves[moveStep] : 0;
        Cell moved = cell;
        moved.x2 = (int16_t)(moveStep + 1);
        clearCell(cell);
        if (moved.x2 < info.moveCount) {
            if (dest >= 0 && dest < CELL_COUNT) st.cells[L_NPC][dest] = moved;
        } else if (info.eventId >= 0) {
            startEvent(info.eventId, -1);
        }
    } else if (info.eventId >= 0) {
        clearCell(cell);
        startEvent(info.eventId, -1);
    }
}

void GameCore::completeNpcDialog(int index, bool eventTalk) {
    FloorState& st = state(hero_.floor);
    if (index < 0 || index >= CELL_COUNT) return;
    Cell& cell = st.cells[L_NPC][index];
    if (cell.id == 0 || cell.id >= 40) return;
    const NpcDef& info = kNpcs[cell.id];
    if (!eventTalk && !info.unlimit) cell.x1 = (int16_t)(cell.x1 + 1);
    if (info.type == 1 && !eventTalk) {
        moveThief(index, cell, info);
    } else if (info.type == 5 && info.eventId >= 0 && !(cell.flags & F_EVENT_CLEARED)) {
        startEvent(info.eventId, -1);
        cell.flags |= F_EVENT_CLEARED;
    } else if (!info.unlimit && cell.x1 >= info.talkPageCount) {
        clearCell(cell);
    }
}

// ---------------------------------------------------------------------------
// 对话确认 / 选项处理
// ---------------------------------------------------------------------------
void GameCore::acknowledgeDialog() {
    if (pending_kind_ == 1) {
        int idx = pending_index_;
        bool evTalk = pending_event_talk_;
        pending_kind_ = 0;
        pending_index_ = -1;
        pending_event_talk_ = false;
        completeNpcDialog(idx, evTalk);
    }
    if (resume_event_after_dialog_) {
        resume_event_after_dialog_ = false;
        continueEvent();
    }
    emitState();
}

void GameCore::resolveChoice(int option) {
    uint8_t kind = choice_kind_;
    int npcIdx = choice_npc_index_;
    std::vector<int> targets = choice_targets_;
    choice_kind_ = 0;
    choice_npc_index_ = -1;
    choice_targets_.clear();
    if (kind == 1) {
        if (option == 0) resolveNpcTrade(npcIdx);
        else emitState();
    } else if (kind == 2) {
        if (option >= 0 && option <= 2) {
            buyShop(option);
            requestShop();
        }
    } else if (kind == 3) {
        if (option >= 0 && (size_t)option < targets.size()) {
            int t = targets[option];
            if (t >= 0) flyToFloor(t);
        }
    }
}

// ---------------------------------------------------------------------------
// 商店
// ---------------------------------------------------------------------------
void GameCore::requestShop() {
    int ratio = shopRatioForFloor(hero_.floor);
    int cost = shopCost(shop_purchases_);
    int hpGain = 100 * (shop_purchases_ + 1);
    char body[160];
    snprintf(body, sizeof(body), "需要 %d 金币\n生命 +%d  /  攻击 +%d  /  防御 +%d",
             cost, hpGain, 2 * ratio, 4 * ratio);
    ChoiceRequest req;
    req.kind = 2;
    req.title = "能力祭坛";
    req.body = body;
    req.options = {"生命", "攻击", "防御", "离开"};
    choice_kind_ = 2;
    choice_npc_index_ = -1;
    choice_targets_.clear();
    emitChoice(req);
}

bool GameCore::buyShop(int kind) {
    int cost = shopCost(shop_purchases_);
    if (hero_.gold < cost) {
        notice("金币不足");
        return false;
    }
    int ratio = shopRatioForFloor(hero_.floor);
    hero_.gold -= cost;
    if (kind == 0) hero_.hp += 100 * (shop_purchases_ + 1);
    else if (kind == 1) hero_.attack += 2 * ratio;
    else if (kind == 2) hero_.defence += 4 * ratio;
    shop_purchases_ += 1;
    emitState();
    return true;
}

// ---------------------------------------------------------------------------
// 道具使用
// ---------------------------------------------------------------------------
void GameCore::useBomb() {
    FloorState& st = state(hero_.floor);
    int owners[4];
    int ownerCount = 0;
    for (int d = 0; d < 4; ++d) {
        int ni = hero_.index + DIR_OFF[d];
        if (!sameNeighbor(hero_.index, ni)) continue;
        int owner = monsterOwnerAt(ni);
        if (owner < 0) continue;
        bool dup = false;
        for (int k = 0; k < ownerCount; ++k) if (owners[k] == owner) { dup = true; break; }
        if (dup) continue;
        MonsterStats ms = monsterStats(st.cells[L_MONSTER][owner]);
        if (ms.hp < 500) owners[ownerCount++] = owner;
    }
    int reward = 0;
    int afterEvents[4];
    int afterCount = 0;
    for (int k = 0; k < ownerCount; ++k) {
        int owner = owners[k];
        MonsterStats ms = monsterStats(st.cells[L_MONSTER][owner]);
        reward += ms.gold;
        if (ms.eventId >= 0 && afterCount < 4) afterEvents[afterCount++] = ms.eventId;
        clearCell(st.cells[L_MONSTER][owner]);
        defeated_monsters_ += 1;
        triggerMonsterRemoved(owner);
    }
    hero_.gold += reward;
    for (int k = 0; k < afterCount; ++k) startEvent(afterEvents[k], -1);
    char buf[96];
    snprintf(buf, sizeof(buf), "炸弹消灭 %d 个敌人，获得 %d 金币", ownerCount, reward);
    notice(buf);
}

void GameCore::requestMonsterBook() {
    FloorState& st = state(hero_.floor);
    int order[64];
    int orderCount = 0;
    int cellOfId[134];
    for (int i = 0; i < 134; ++i) cellOfId[i] = -1;
    for (int i = 0; i < CELL_COUNT; ++i) {
        const Cell& c = st.cells[L_MONSTER][i];
        if (c.id == 0 || (c.flags & F_HIDDEN)) continue;
        int id = c.id;
        if (id >= 134) continue;
        if (cellOfId[id] < 0) order[orderCount++] = id;
        cellOfId[id] = i;
    }
    DialogRequest req;
    if (orderCount == 0) {
        req.lines.push_back("本层已无怪物");
    } else {
        for (int k = 0; k < orderCount; ++k) {
            int id = order[k];
            const Cell& c = st.cells[L_MONSTER][cellOfId[id]];
            MonsterStats ms = monsterStats(c);
            int dmg = predictedDamageCell(c);
            char buf[160];
            if (dmg < 0) {
                snprintf(buf, sizeof(buf), "%s  HP %d  攻 %d  防 %d  金 %d  伤害 无法破防",
                         ms.def->name, ms.hp, ms.atk, ms.def_, ms.gold);
            } else {
                snprintf(buf, sizeof(buf), "%s  HP %d  攻 %d  防 %d  金 %d  伤害 %d",
                         ms.def->name, ms.hp, ms.atk, ms.def_, ms.gold, dmg);
            }
            req.lines.push_back(buf);
        }
    }
    emitDialog(req);
}

void GameCore::useProp(int itemId) {
    if (itemId < 1 || itemId > MAX_ITEM_ID) return;
    if (itemCount(itemId) <= 0) {
        notice("尚未获得该道具");
        return;
    }
    FloorState& st = state(hero_.floor);
    switch (itemId) {
        case 18:
            requestMonsterBook();
            break;
        case 20:
            requestFly();
            break;
        case 21: {
            for (int d = 0; d < 4; ++d) {
                int ni = hero_.index + DIR_OFF[d];
                if (sameNeighbor(hero_.index, ni) && wallCanBreak(st.cells[L_WALL][ni])) clearCell(st.cells[L_WALL][ni]);
            }
            addItem(21, -1);
            break;
        }
        case 22: {
            for (int i = 0; i < CELL_COUNT; ++i) {
                if (wallCanBreak(st.cells[L_WALL][i])) clearCell(st.cells[L_WALL][i]);
            }
            addItem(22, -1);
            break;
        }
        case 23: {
            for (int d = 0; d < 4; ++d) {
                int ni = hero_.index + DIR_OFF[d];
                if (sameNeighbor(hero_.index, ni)) clearCell(st.cells[L_LAVA][ni]);
            }
            break;
        }
        case 24:
            useBomb();
            addItem(24, -1);
            break;
        case 25: {
            int opened[CELL_COUNT];
            int openedCount = 0;
            for (int i = 0; i < CELL_COUNT; ++i) {
                Cell& dc = st.cells[L_DOOR][i];
                if (dc.id != 0 && !(dc.flags & F_HIDDEN) && dc.id == 1001) {
                    clearCell(dc);
                    opened[openedCount++] = i;
                }
            }
            addItem(25, -1);
            // 用魔法钥匙清掉的黄门同样算作已开启，触发消失门等机关事件（如 39F）
            for (int k = 0; k < openedCount; ++k) triggerDisappearDoorEvent(st, opened[k]);
            break;
        }
        case 26:
            hero_.hp += holyWaterGain();
            addItem(26, -1);
            break;
        case 30:
            if (useFeather(1)) addItem(30, -1);
            break;
        case 31:
            if (useFeather(-1)) addItem(31, -1);
            break;
        case 32: {
            int target = CELL_COUNT - 1 - hero_.index;
            if (tileIsClear(st, target)) {
                hero_.index = target;
                addItem(32, -1);
            } else {
                notice("中心对称位置有障碍");
            }
            break;
        }
        default:
            notice("该道具无需主动使用");
            break;
    }
    emitState();
}

// ---------------------------------------------------------------------------
// 楼层切换
// ---------------------------------------------------------------------------
int GameCore::arrivalIndexForStair(const FloorState& st, int diff) const {
    bool wantedUp = diff < 0;
    for (int i = 0; i < CELL_COUNT; ++i) {
        const Cell& c = st.cells[L_STAIR][i];
        if (c.id == 0 || (c.flags & F_HIDDEN)) continue;
        bool isUp = (c.id == 1);
        if (isUp == wantedUp) return c.x2;
    }
    return -1;
}

int GameCore::arrivalIndexForFlight(int targetFloor, int diff) const {
    if (targetFloor < 0 || targetFloor >= FLOOR_COUNT) return hero_.index;
    const FloorState* fs = floors_[targetFloor];
    if (!fs) return hero_.index;
    bool wantedUp = diff < 0;
    for (int i = 0; i < CELL_COUNT; ++i) {
        const Cell& c = fs->cells[L_STAIR][i];
        if (c.id == 0) continue;
        bool isUp = (c.id == 1);
        if (isUp == wantedUp) return c.x2;
    }
    return hero_.index;
}

void GameCore::consumeArrivalEvent() {
    if (hero_.floor < 0 || hero_.floor >= FLOOR_COUNT) return;
    if (level_event_cache_[hero_.floor] < 0) return;
    int eid = level_event_cache_[hero_.floor];
    level_event_cache_[hero_.floor] = -1;
    startEvent(eid, -1);
}

bool GameCore::switchFloor(int diff, int standIndex) {
    int newLevel = hero_.floor + diff;
    if (newLevel < 0 || newLevel > 50) return false;
    FloorState* dest = ensureFloor(newLevel);
    if (!dest) return false;
    int arrival = arrivalIndexForStair(*dest, diff);
    if (arrival < 0) arrival = standIndex;
    if (arrival < 0 || arrival >= CELL_COUNT) arrival = 0;
    hero_.floor = newLevel;
    hero_.index = arrival;
    if (!visited(newLevel)) markVisited(newLevel);
    consumeArrivalEvent();
    return true;
}

bool GameCore::jumpToFloor(int level, int index, bool consumeEvent) {
    if (level < 0 || level > 50 || index < 0 || index >= CELL_COUNT) return false;
    ensureFloor(level);
    hero_.floor = level;
    hero_.index = index;
    if (!visited(level)) markVisited(level);
    if (consumeEvent) consumeArrivalEvent();
    emitState();
    return true;
}

bool GameCore::floorHasStair(int level) const {
    if (level < 0 || level >= FLOOR_COUNT || !floors_[level]) return false;
    for (int i = 0; i < CELL_COUNT; ++i) {
        if (floors_[level]->cells[L_STAIR][i].id != 0) return true;
    }
    return false;
}

bool GameCore::heroNextToStair() const {
    const FloorState& st = state(hero_.floor);
    for (int i = 0; i < CELL_COUNT; ++i) {
        const Cell& c = st.cells[L_STAIR][i];
        if (c.id != 0 && !(c.flags & F_HIDDEN) && sameNeighbor(hero_.index, i)) return true;
    }
    return false;
}

void GameCore::availableFlyFloors(std::vector<int>& out) const {
    out.clear();
    int cur = hero_.floor;
    for (int level = 0; level <= 50; ++level) {
        if (!visited(level) || level == cur || level == 44 || level == 50) continue;
        if (floorHasStair(level)) out.push_back(level);
    }
}

void GameCore::requestFly() {
    if (!heroNextToStair()) {
        notice("请站在楼梯旁使用");
        return;
    }
    std::vector<int> floors;
    availableFlyFloors(floors);
    if (floors.empty()) {
        notice("暂无其他可传送楼层");
        return;
    }
    ChoiceRequest req;
    req.kind = 3;
    req.title = "楼层传送";
    char body[160];
    snprintf(body, sizeof(body), "当前第 %d 层；可前往任意已到达且设有楼梯的楼层", hero_.floor);
    req.body = body;
    for (int fl : floors) {
        char buf[24];
        snprintf(buf, sizeof(buf), "第 %d 层", fl);
        req.options.push_back(buf);
        req.targets.push_back(fl);
    }
    req.options.push_back("取消");
    req.targets.push_back(-1);
    choice_kind_ = 3;
    choice_npc_index_ = -1;
    choice_targets_ = req.targets;
    emitChoice(req);
}

bool GameCore::flyToFloor(int target) {
    int cur = hero_.floor;
    if (itemCount(20) <= 0) {
        notice("尚未获得飞行魔杖");
        return false;
    }
    if (target == cur) {
        char buf[48];
        snprintf(buf, sizeof(buf), "已经在第 %d 层", target);
        notice(buf);
        return false;
    }
    if (target == 44 || target == 50) {
        char buf[64];
        snprintf(buf, sizeof(buf), "第 %d 层不能作为飞行目标", target);
        notice(buf);
        return false;
    }
    if (!heroNextToStair()) {
        notice("请站在楼梯旁使用");
        return false;
    }
    if (target < 0 || target > 50 || !visited(target)) {
        notice("尚未到达该楼层");
        return false;
    }
    FloorState* ts = ensureFloor(target);
    bool hasStair = false;
    if (ts) {
        for (int i = 0; i < CELL_COUNT; ++i) {
            if (ts->cells[L_STAIR][i].id != 0) { hasStair = true; break; }
        }
    }
    if (!hasStair) {
        notice("目标楼层没有可用楼梯");
        return false;
    }
    int dest = arrivalIndexForFlight(target, target - cur);
    return jumpToFloor(target, dest, true);
}

bool GameCore::useFeather(int diff) {
    int cur = hero_.floor;
    if (diff > 0 && cur >= 49) {
        notice("已在上楼器可到达的最高层");
        return false;
    }
    int nf = cur + diff;
    if (nf < 0 || nf > 50) {
        notice("无法飞出魔塔范围");
        return false;
    }
    int dest = hero_.index;
    FloorState* ds = ensureFloor(nf);
    if (!ds || !tileIsClear(*ds, dest)) {
        notice("目标楼层对应位置有障碍");
        return false;
    }
    return jumpToFloor(nf, dest, true);
}

// ---------------------------------------------------------------------------
// 胜利 / 存读档
// ---------------------------------------------------------------------------
int64_t GameCore::elapsedSeconds() const {
    int64_t now = host_ ? host_->nowSeconds() : 0;
    return now > started_at_ ? now - started_at_ : 0;
}

void GameCore::winGame() {
    game_won_ = true;
    VictorySummary sum;
    sum.floor = hero_.floor;
    sum.hp = hero_.hp;
    sum.attack = hero_.attack;
    sum.defence = hero_.defence;
    sum.gold = hero_.gold;
    sum.defeated = defeated_monsters_;
    sum.steps = steps_taken_;
    sum.seconds = (long long)elapsedSeconds();
    saveGame();
    if (host_) host_->onVictory(sum);
    emitState();
}

static uint32_t crc32_calc(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1)));
    }
    return ~crc;
}

bool GameCore::isValidSaveData(const uint8_t* data, size_t len) {
    if (!data || len < 8 + 2 + 4) return false;
    if (memcmp(data, "MT50SAVE", 8) != 0) return false;
    size_t bodyLen = len - 4;
    uint32_t crcStored = (uint32_t)data[bodyLen] | ((uint32_t)data[bodyLen + 1] << 8) |
                         ((uint32_t)data[bodyLen + 2] << 16) | ((uint32_t)data[bodyLen + 3] << 24);
    return crc32_calc(data, bodyLen) == crcStored;
}

struct Writer {
    std::vector<uint8_t> buf;
    void u8(uint8_t v) { buf.push_back(v); }
    void u16(uint16_t v) { buf.push_back(v & 0xFF); buf.push_back(v >> 8); }
    void u32(uint32_t v) { for (int i = 0; i < 4; ++i) buf.push_back((v >> (8 * i)) & 0xFF); }
    void i16(int16_t v) { u16((uint16_t)v); }
    void i32(int32_t v) { u32((uint32_t)v); }
    void i64(int64_t v) { u32((uint32_t)(uint64_t)v); u32((uint32_t)((uint64_t)v >> 32)); }
    void bytes(const void* p, size_t n) {
        const uint8_t* q = (const uint8_t*)p;
        buf.insert(buf.end(), q, q + n);
    }
    void mask(const Mask121& m) { for (int i = 0; i < 4; ++i) u32(m.w[i]); }
};

struct Reader {
    const uint8_t* p;
    size_t len, pos;
    Reader(const uint8_t* d, size_t l) : p(d), len(l), pos(0) {}
    bool ok(size_t n) const { return pos + n <= len; }
    uint8_t u8() { return ok(1) ? p[pos++] : 0; }
    uint16_t u16() { if (!ok(2)) return 0; uint16_t v = p[pos] | (p[pos + 1] << 8); pos += 2; return v; }
    uint32_t u32() { if (!ok(4)) return 0; uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= (uint32_t)p[pos + i] << (8 * i); pos += 4; return v; }
    int16_t i16() { return (int16_t)u16(); }
    int32_t i32() { return (int32_t)u32(); }
    int64_t i64() { uint64_t lo = u32(); uint64_t hi = u32(); return (int64_t)(lo | (hi << 32)); }
    void mask(Mask121& m) { for (int i = 0; i < 4; ++i) m.w[i] = u32(); }
};

std::vector<uint8_t> GameCore::serialize() const {
    Writer w;
    w.bytes("MT50SAVE", 8);
    w.u16(1); // version
    // hero
    w.i32(hero_.hp); w.i32(hero_.attack); w.i32(hero_.defence); w.i32(hero_.gold);
    w.i32(hero_.floor); w.i32(hero_.index); w.i32(hero_.direction);
    w.i32(hero_.sword_id); w.i32(hero_.shield_id);
    w.u8(hero_.magic_immune ? 1 : 0);
    w.bytes(hero_.items, sizeof(hero_.items));
    // progress
    w.i64((int64_t)visited_mask_);
    for (int i = 0; i < FLOOR_COUNT; ++i) w.i16(level_event_cache_[i]);
    w.i32(shop_purchases_);
    w.i32(defeated_monsters_);
    w.i32(steps_taken_);
    w.i64(elapsedSeconds()); // 记录已游玩秒数（不是开机时间戳），重启读档后可继续累计
    w.u8(game_won_ ? 1 : 0);
    // floors
    uint8_t floorCount = 0;
    for (int i = 0; i < FLOOR_COUNT; ++i) if (floors_[i] && floors_[i]->initialized) floorCount++;
    w.u8(floorCount);
    for (int lvl = 0; lvl < FLOOR_COUNT; ++lvl) {
        const FloorState* st = floors_[lvl];
        if (!st || !st->initialized) continue;
        w.u8((uint8_t)lvl);
        for (int layer = 0; layer < LAYER_COUNT; ++layer) {
            uint16_t cnt = 0;
            for (int i = 0; i < CELL_COUNT; ++i) if (st->cells[layer][i].id != 0) cnt++;
            w.u16(cnt);
            for (int i = 0; i < CELL_COUNT; ++i) {
                const Cell& c = st->cells[layer][i];
                if (c.id == 0) continue;
                w.u8((uint8_t)i);
                w.u16(c.id);
                w.u16(c.flags);
                w.i16(c.x1); w.i16(c.x2); w.i16(c.x3); w.i16(c.ev);
            }
        }
        w.u8(st->doorGroupCount);
        for (int g = 0; g < st->doorGroupCount && g < 8; ++g) {
            const DoorGroup& dg = st->doorGroups[g];
            w.mask(dg.doors);
            w.mask(dg.monsters);
            w.u8(dg.rewardCount);
            for (int r = 0; r < dg.rewardCount && r < 4; ++r) {
                w.u8(dg.rewards[r].layer);
                w.u8(dg.rewards[r].index);
                w.u8(dg.rewards[r].id);
            }
        }
        w.u8(st->monsterEventCount);
        for (int m = 0; m < st->monsterEventCount && m < 4; ++m) {
            const MonsterEvent& me = st->monsterEvents[m];
            w.u8(me.type); w.u8(me.cancelled); w.i16(me.eventId);
            w.mask(me.remaining); w.mask(me.mustExist);
        }
        const DoorEvents& de = st->doorEvents;
        w.u8(de.hasAppear); w.i16(de.appearEvent); w.mask(de.appearRemaining);
        w.u8(de.hasDisappear); w.i16(de.disappearEvent); w.mask(de.disappearRemaining); w.mask(de.disappearCancel);
        w.u8(de.hasMonsterCondition); w.u8((uint8_t)de.condDoor); w.u8((uint8_t)de.condMonster);
        w.i16(de.wallShow);
        w.u8(st->aftermathDone);
    }
    uint32_t crc = crc32_calc(w.buf.data(), w.buf.size());
    w.u32(crc);
    return w.buf;
}

bool GameCore::deserialize(const uint8_t* data, size_t len) {
    if (!isValidSaveData(data, len)) return false;
    size_t bodyLen = len - 4;
    Reader r(data, bodyLen);
    r.pos = 8;
    uint16_t version = r.u16();
    if (version != 1) return false;

    Hero nh;
    nh.hp = r.i32(); nh.attack = r.i32(); nh.defence = r.i32(); nh.gold = r.i32();
    nh.floor = r.i32(); nh.index = r.i32(); nh.direction = r.i32();
    nh.sword_id = r.i32(); nh.shield_id = r.i32();
    nh.magic_immune = r.u8() != 0;
    if (!r.ok(sizeof(nh.items))) return false;
    memcpy(nh.items, r.p + r.pos, sizeof(nh.items));
    r.pos += sizeof(nh.items);
    if (nh.hp < 1 || nh.attack < 0 || nh.defence < 0 || nh.gold < 0) return false;
    if (nh.floor < 0 || nh.floor > 50 || nh.index < 0 || nh.index >= CELL_COUNT) return false;
    if (nh.direction < 0 || nh.direction > 3) return false;

    uint64_t nVisited = (uint64_t)r.i64();
    int16_t nCache[FLOOR_COUNT];
    for (int i = 0; i < FLOOR_COUNT; ++i) nCache[i] = r.i16();
    int32_t nShop = r.i32(), nDefeat = r.i32(), nSteps = r.i32();
    int64_t nElapsed = r.i64();
    if (nElapsed < 0) nElapsed = 0;
    bool nWon = r.u8() != 0;
    if (!r.ok(1)) return false;
    uint8_t floorCount = r.u8();
    if (floorCount == 0 || floorCount > FLOOR_COUNT) return false;

    FloorState* newFloors[FLOOR_COUNT];
    memset(newFloors, 0, sizeof(newFloors));
    bool ok = true;
    for (int f = 0; f < floorCount && ok; ++f) {
        if (!r.ok(1)) { ok = false; break; }
        uint8_t lvl = r.u8();
        if (lvl >= FLOOR_COUNT || newFloors[lvl]) { ok = false; break; }
        FloorState* st = (FloorState*)mt_alloc_psram(sizeof(FloorState));
        if (!st) { ok = false; break; }
        memset(st, 0, sizeof(FloorState));
        newFloors[lvl] = st;
        st->initialized = 1;
        for (int layer = 0; layer < LAYER_COUNT && ok; ++layer) {
            uint16_t cnt = r.u16();
            if (cnt > CELL_COUNT) { ok = false; break; }
            for (int k = 0; k < cnt; ++k) {
                if (!r.ok(1 + 2 + 2 + 8)) { ok = false; break; }
                uint8_t idx = r.u8();
                if (idx >= CELL_COUNT) { ok = false; break; }
                Cell& c = st->cells[layer][idx];
                c.id = r.u16();
                c.flags = r.u16();
                c.x1 = r.i16(); c.x2 = r.i16(); c.x3 = r.i16(); c.ev = r.i16();
            }
        }
        if (!ok) break;
        st->doorGroupCount = r.u8();
        if (st->doorGroupCount > 8) { ok = false; break; }
        for (int g = 0; g < st->doorGroupCount && ok; ++g) {
            DoorGroup& dg = st->doorGroups[g];
            r.mask(dg.doors);
            r.mask(dg.monsters);
            dg.rewardCount = r.u8();
            if (dg.rewardCount > 4) { ok = false; break; }
            for (int k = 0; k < dg.rewardCount; ++k) {
                dg.rewards[k].layer = r.u8();
                dg.rewards[k].index = r.u8();
                dg.rewards[k].id = r.u8();
                dg.rewards[k].pad = 0;
            }
        }
        if (!ok) break;
        st->monsterEventCount = r.u8();
        if (st->monsterEventCount > 4) { ok = false; break; }
        for (int m = 0; m < st->monsterEventCount && ok; ++m) {
            MonsterEvent& me = st->monsterEvents[m];
            me.type = r.u8(); me.cancelled = r.u8(); me.eventId = r.i16();
            r.mask(me.remaining); r.mask(me.mustExist);
        }
        if (!ok) break;
        DoorEvents& de = st->doorEvents;
        de.hasAppear = r.u8(); de.appearEvent = r.i16(); r.mask(de.appearRemaining);
        de.hasDisappear = r.u8(); de.disappearEvent = r.i16(); r.mask(de.disappearRemaining); r.mask(de.disappearCancel);
        de.hasMonsterCondition = r.u8(); de.condDoor = (int8_t)r.u8(); de.condMonster = (int8_t)r.u8();
        de.wallShow = r.i16();
        st->aftermathDone = r.u8();
        if (!r.ok(0)) { ok = false; break; }
    }
    if (ok) {
        if (r.pos != bodyLen) ok = false;
    }
    if (ok) {
        if (newFloors[nh.floor] == nullptr) ok = false;
        else if (!((nVisited >> nh.floor) & 1ull)) ok = false;
    }
    if (!ok) {
        for (int i = 0; i < FLOOR_COUNT; ++i) if (newFloors[i]) mt_free_psram(newFloors[i]);
        return false;
    }
    // 提交
    clearAllFloors();
    for (int i = 0; i < FLOOR_COUNT; ++i) floors_[i] = newFloors[i];
    hero_ = nh;
    visited_mask_ = nVisited;
    for (int i = 0; i < FLOOR_COUNT; ++i) level_event_cache_[i] = nCache[i];
    shop_purchases_ = nShop;
    defeated_monsters_ = nDefeat;
    steps_taken_ = nSteps;
    // 存档记录的是已游玩秒数：把基准换算到本次开机的 nowSeconds() 时间轴上
    started_at_ = (host_ ? host_->nowSeconds() : 0) - nElapsed;
    game_won_ = nWon;
    active_ = ActiveEvent();
    stack_size_ = 0;
    event_waiting_monster_ = false;
    resume_event_after_dialog_ = false;
    pending_kind_ = 0;
    pending_index_ = -1;
    pending_event_talk_ = false;
    choice_kind_ = 0;
    choice_npc_index_ = -1;
    choice_targets_.clear();
    return true;
}

bool GameCore::saveGame() {
    if (active_.active || pending_kind_ != 0) {
        notice("剧情进行中，暂时不能存档");
        return false;
    }
    std::vector<uint8_t> data = serialize();
    if (!host_ || !host_->storageWrite(data.data(), data.size())) {
        notice("无法写入存档");
        return false;
    }
    notice("存档完成");
    return true;
}

bool GameCore::loadGame() {
    if (!host_) return false;
    std::vector<uint8_t> data;
    if (!host_->storageRead(data)) {
        notice("尚无存档");
        return false;
    }
    if (!deserialize(data.data(), data.size())) {
        notice("存档损坏或版本不兼容");
        return false;
    }
    notice("读档完成");
    emitState();
    return true;
}

} // namespace mt
