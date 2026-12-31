// 魔塔50层 - 静态数据表定义（由 tools/export_data.py 生成数据，本文件为手写类型声明）
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace mt {

constexpr int MAP_W = 11;
constexpr int MAP_H = 11;
constexpr int CELL_COUNT = MAP_W * MAP_H; // 121
constexpr int FLOOR_COUNT = 51;           // 0F..50F
constexpr int MAX_ITEM_ID = 32;

// 运行时图层索引（与导出的层顺序一致）
enum LayerId : uint8_t {
    L_BUILDING = 0,
    L_WALL,
    L_LAVA,
    L_DOOR,
    L_STAIR,
    L_PROP,
    L_MONSTER,
    L_NPC,
    L_EVENT,
    LAYER_COUNT
};

// 单元格标志位
enum CellFlags : uint16_t {
    F_HIDDEN        = 0x0001, // hidden
    F_SECRET        = 0x0002, // secret_passage 暗墙通道
    F_CAN_BREAK     = 0x0004, // can_break 镐/地震卷轴可破
    F_APPEAR_PUZZLE = 0x0008, // appear_puzzle (23F 白墙机关)
    F_WALL_DOOR     = 0x0010, // wall_door 墙层机关门
    F_APPEAR_DOOR   = 0x0020, // door_state = appear
    F_HIDE_DOOR     = 0x0040, // door_state = hide
    F_PASSIVE_DOOR  = 0x0080, // door_state = passive
    F_FIRST_ATTACK  = 0x0100, // monster first_attack
    F_MONSTER_MOVE  = 0x0200, // monster_move 巫师会移动
    F_BIG           = 0x0400, // 3x3 大型怪物（占位锚点）
    F_TRADE_USED    = 0x0800, // npc trade_consumed
    F_EVENT_CLEARED = 0x1000  // npc event_cleared
};

// 121 格位图
struct Mask121 {
    uint32_t w[4];
    void clear() { w[0] = w[1] = w[2] = w[3] = 0; }
    bool test(int i) const { return (w[i >> 5] >> (i & 31)) & 1u; }
    void set(int i) { w[i >> 5] |= (1u << (i & 31)); }
    void reset(int i) { w[i >> 5] &= ~(1u << (i & 31)); }
    bool empty() const { return (w[0] | w[1] | w[2] | w[3]) == 0; }
    bool intersects(const Mask121& o) const {
        return (w[0] & o.w[0]) | (w[1] & o.w[1]) | (w[2] & o.w[2]) | (w[3] & o.w[3]);
    }
    void orWith(const Mask121& o) {
        w[0] |= o.w[0]; w[1] |= o.w[1]; w[2] |= o.w[2]; w[3] |= o.w[3];
    }
};

// 运行时单元格（12 字节）
// x1/x2/x3 含义：
//   L_STAIR   : x1=level_diff, x2=stand_index
//   L_MONSTER : x1=hp覆盖, x2=atk覆盖, x3=def覆盖 (0 表示使用基础值)
//   L_NPC     : x1=talk_step, x2=move_step
//   L_WALL    : x3=砖墙贴图变体 0..3
//   L_LAVA    : x3=0 火焰 / 1 星空
//   ev        : 0=使用基础怪物 eventId, >0=覆盖 eventId
struct Cell {
    uint16_t id;
    uint16_t flags;
    int16_t x1, x2, x3;
    int16_t ev;
};

struct RewardDef {
    uint8_t layer;
    uint8_t index;
    uint8_t id;
    uint8_t pad;
};

struct DoorGroup {
    Mask121 doors;
    Mask121 monsters;
    uint8_t rewardCount;
    uint8_t pad;
    RewardDef rewards[4];
};

struct DoorEvents {
    uint8_t hasAppear;
    int16_t appearEvent;
    Mask121 appearRemaining;
    uint8_t hasDisappear;
    int16_t disappearEvent;
    Mask121 disappearRemaining;
    Mask121 disappearCancel;
    uint8_t hasMonsterCondition;
    int8_t condDoor, condMonster;
    int8_t wallShow; // -1 无
};

struct MonsterEvent {
    uint8_t type;     // 1=destroy_all, 2=destroy_if_others_exist
    uint8_t cancelled;
    int16_t eventId;
    Mask121 remaining;
    Mask121 mustExist;
};

struct FloorState {
    Cell cells[LAYER_COUNT][CELL_COUNT];
    uint8_t doorGroupCount;
    DoorGroup doorGroups[8];
    uint8_t monsterEventCount;
    MonsterEvent monsterEvents[4];
    DoorEvents doorEvents;
    uint8_t aftermathDone; // bit i -> kAftermaths[i] 已执行
    uint8_t initialized;
};

// ---------------- 生成的常量数据 ----------------
struct CellDef {
    uint16_t id;
    uint16_t flags;
    int16_t x1, x2, x3;
};

struct FloorInit {
    Mask121 mask[LAYER_COUNT];
    uint32_t cellOffset;
    uint16_t cellCount;
    uint8_t doorGroupCount;
    uint16_t doorGroupOffset;
    uint8_t monsterEventCount;
    uint16_t monsterEventOffset;
};

struct AftermathDef {
    uint8_t floor;
    uint8_t index;
    Mask121 removeDoor;
    Mask121 removeWall;
    uint8_t addPropCount;
    uint8_t addPropIdx[4];
    uint16_t addPropId[4];
    uint8_t addWallCount;
    uint8_t addWallIdx[8];
};

struct WallRevealRule {
    uint8_t floor;
    uint8_t index;
    uint8_t approach;
    uint8_t requiresVisited;
};

struct RevealRule {
    uint8_t floor;
    uint8_t index;
    uint8_t layer;
    uint8_t id;
};

struct MonsterDef {
    const char* name;
    uint16_t hp, atk, def, gold;
    int16_t eventId;      // -1 表示无
    uint16_t magicValue;  // 固定伤害，或百分比(50=减半)
    uint8_t magicKind;    // 0 无, 1 固定伤害(巫师), 2 百分比(魔法警卫)
    uint8_t extraItem;    // 0 或道具 id（十字架28/屠龙匕29）
    uint8_t bigKind;      // 0 普通, 1 3x3 大型
    uint8_t boss;
    uint8_t firstAttack;
    uint8_t reserved;
};

struct PropDef {
    const char* name;
    const char* desc;
    int16_t value;
    uint8_t type;
    uint8_t initNum;
    uint8_t consumption;
    uint8_t reserved;
};

struct NpcDef {
    const char* name;
    uint16_t talkPageOffset;
    uint8_t talkPageCount;
    uint8_t pad0;
    uint16_t eventTalkPageOffset;
    uint8_t eventTalkPageCount;
    uint8_t pad1;
    int16_t eventId;      // -1 无
    int16_t gold;
    int16_t propGold;
    int16_t hp;
    int16_t atkVal;
    int16_t defVal;
    uint8_t atkPercent;   // 1 表示 atkVal 为万分比(300=3%)
    uint8_t defPercent;
    uint8_t propCount;
    uint8_t propIds[4];
    int16_t propAmts[4];
    uint8_t moveCount;
    uint8_t moves[2];
    uint8_t wallCount;
    uint8_t walls[2];
    uint8_t type;
    uint8_t unlimit;
    uint8_t reserved2[2];
};

struct TextPageRef {
    uint16_t firstLine;
    uint8_t lineCount;
    uint8_t reserved;
};

enum EventOp : uint8_t {
    EV_WAIT_MONSTER = 0, // 等待怪物战斗结束（null 步骤）
    EV_CHAT,             // a=对话框页索引
    EV_APPEAR,           // a=AppearDef 偏移, b=数量
    EV_DISAPPEAR,        // a=RemoveDef 偏移, b=数量
    EV_MOVE,             // a=MoveDef 偏移, b=数量
    EV_SPECIAL_MOVE,     // a=特殊清除索引偏移, b=数量
    EV_DO,               // a=战斗格索引
    EV_SHOW,             // a=显示隐藏格索引
    EV_WEAK,             // a=怪物格索引, b=百分比(10=一成)
    EV_JUMP,             // a=楼层, b=落点索引
    EV_SCENE_APPEAR,     // a=楼层, b=落点索引（重置主角属性）
    EV_CLEAR_NPC_EVENT,  // a=NPC 格索引
    EV_NOP
};

struct EventStep {
    uint8_t op;
    int16_t a;
    int16_t b;
    int16_t c;
};

struct AppearDef {
    uint8_t layer;
    uint8_t index;
    uint16_t id;
    int16_t overrideEvent; // -1 无
};

struct RemoveDef {
    uint8_t layer;
    uint8_t index;
};

struct MoveDef {
    uint8_t layer;
    uint8_t src;
    uint8_t dst;
    uint16_t compatId; // 0 无
};

struct MonsterDoorDef {
    Mask121 monsters;
    uint8_t doorCount;
    uint8_t doors[8];
};

struct EventDef {
    int16_t saveFloor;        // -1 无
    int16_t firstStrikeFloor; // -1 无
    uint32_t firstStrikeMask[5]; // 怪物 id 位图 (0..133)
    uint16_t stepOffset;
    uint8_t stepCount;
    uint8_t monsterDoorCount;
    uint16_t monsterDoorOffset;
    uint8_t pad;
};

extern const FloorInit kFloorInit[FLOOR_COUNT];
extern const CellDef kFloorCells[];
extern const DoorGroup kDoorGroups[];
extern const MonsterEvent kMonsterEvents[];
extern const DoorEvents kDoorEvents[FLOOR_COUNT];
extern const AftermathDef kAftermaths[];
extern const uint8_t kAftermathCount;
extern const WallRevealRule kWallRevealRules[];
extern const uint8_t kWallRevealCount;
extern const RevealRule kRevealRules[];
extern const uint8_t kRevealCount;

extern const MonsterDef kMonsters[134];
extern const PropDef kProps[MAX_ITEM_ID + 1];
extern const NpcDef kNpcs[40];
extern const EventDef kEvents[28];
extern const EventStep kEventSteps[];
extern const AppearDef kAppearDefs[];
extern const RemoveDef kRemoveDefs[];
extern const MoveDef kMoveDefs[];
extern const int16_t kSpecialRemoveIdx[];
extern const MonsterDoorDef kMonsterDoorDefs[];

// 文本池
extern const char* const kStrings[];
extern const uint16_t kStringCount;
extern const TextPageRef kTextPages[];
extern const uint16_t kTextLines[];

} // namespace mt
