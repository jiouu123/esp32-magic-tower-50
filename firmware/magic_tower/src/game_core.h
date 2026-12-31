// 魔塔50层 - 可移植游戏引擎（纯 C++17，不依赖 Arduino，可在 PC 上单元测试）
#pragma once
#include "game_data.h"
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>

namespace mt {

struct ChoiceRequest {
    uint8_t kind = 0; // 1=npc_trade, 2=shop, 3=fly
    std::string title;
    std::string body;
    std::vector<std::string> options;
    std::vector<int> targets; // fly: 每个选项的目标楼层（取消为 -1）
    int npcIndex = -1;
};

struct DialogRequest {
    std::vector<std::string> lines;
};

struct VictorySummary {
    int floor = 0, hp = 0, attack = 0, defence = 0, gold = 0;
    int defeated = 0, steps = 0;
    long long seconds = 0;
};

class GameHost {
public:
    virtual ~GameHost() {}
    virtual void onStateChanged() {}
    virtual void onNotice(const char* text) { (void)text; }
    virtual void onDialog(const DialogRequest& req) { (void)req; }
    virtual void onChoice(const ChoiceRequest& req) { (void)req; }
    virtual void onVictory(const VictorySummary& summary) { (void)summary; }
    virtual int64_t nowSeconds() { return 0; }
    virtual bool storageRead(std::vector<uint8_t>& out) { (void)out; return false; }
    virtual bool storageWrite(const uint8_t* data, size_t len) { (void)data; (void)len; return false; }
    virtual bool storageExists() { return false; }
};

struct Hero {
    int32_t hp = 1000;
    int32_t attack = 100;
    int32_t defence = 100;
    int32_t gold = 0;
    int32_t floor = 1;
    int32_t index = 115;
    int32_t direction = 2;
    int32_t sword_id = 0;
    int32_t shield_id = 0;
    bool magic_immune = false;
    uint8_t items[MAX_ITEM_ID + 1] = {};
};

class GameCore {
public:
    explicit GameCore(GameHost* host = nullptr);
    ~GameCore();
    GameCore(const GameCore&) = delete;
    GameCore& operator=(const GameCore&) = delete;

    void setHost(GameHost* host) { host_ = host; }
    GameHost* host() const { return host_; }

    // ---- 游戏流程 ----
    void resetGame();
    bool move(int dir); // 0=上 1=右 2=下 3=左
    void acknowledgeDialog();
    void resolveChoice(int option);
    void useProp(int itemId);
    bool buyShop(int kind); // 0=生命 1=攻击 2=防御
    bool flyToFloor(int target);
    bool useFeather(int diff);
    bool saveGame();
    bool loadGame();
    void winGame();

    // ---- 状态查询 ----
    const Hero& hero() const { return hero_; }
    int floorLevel() const { return hero_.floor; }
    int heroIndex() const { return hero_.index; }
    const FloorState& state(int level) const;
    FloorState& state(int level);
    bool hasSave() const { return host_ && host_->storageExists(); }
    int itemCount(int itemId) const;
    bool hasMagicImmunity() const;
    bool gameWon() const { return game_won_; }
    int shopPurchases() const { return shop_purchases_; }
    int defeatedMonsters() const { return defeated_monsters_; }
    int stepsTaken() const { return steps_taken_; }
    int64_t elapsedSeconds() const;
    bool isVisible(const Cell* c) const { return c && c->id != 0 && !(c->flags & F_HIDDEN); }

    static int pickupRatio(int level);
    static int shopCost(int purchases);
    static int shopRatioForFloor(int level);
    int holyWaterGain() const;
    int predictedDamageCell(const Cell& cell) const;
    int predictedDamageId(int monsterId) const;
    bool heroNextToStair() const;
    void availableFlyFloors(std::vector<int>& out) const;
    bool floorHasStair(int level) const;
    // 怪物属性（含单元格覆盖值）
    struct MonsterStats {
        const MonsterDef* def = nullptr;
        int id = 0;
        int hp = 0, atk = 0, def_ = 0, gold = 0;
        int eventId = -1;
        bool firstAttack = false;
        int magicKind = 0, magicValue = 0, extraItem = 0;
    };
    MonsterStats monsterStats(const Cell& cell) const;

    // ---- 存档序列化 ----
    std::vector<uint8_t> serialize() const;
    bool deserialize(const uint8_t* data, size_t len);
    static bool isValidSaveData(const uint8_t* data, size_t len);

    // 调试/测试用：直接跳转到指定楼层与格子（不触发到达事件）
    bool debugJump(int level, int index) { return jumpToFloor(level, index, false); }
    Hero& debugHero() { return hero_; }

    // ---- 事件系统（供测试/调试） ----
    bool eventActive() const { return active_.active; }
    int activeEventId() const { return active_.active ? active_.id : 0; }
    bool waitingForMonster() const { return event_waiting_monster_; }
    int doorGroupCount() const { return state(hero_.floor).doorGroupCount; }

private:
    struct ActiveEvent {
        bool active = false;
        uint8_t id = 0;
        uint16_t step = 0;
        uint8_t chat = 0, appear = 0, disappear = 0, move = 0;
        int16_t triggerIndex = -1;
        uint8_t triggerFloor = 0;
    };
    GameHost* host_ = nullptr;
    FloorState* floors_[FLOOR_COUNT] = {};
    Hero hero_;
    uint64_t visited_mask_ = 0;
    int16_t level_event_cache_[FLOOR_COUNT];
    int32_t shop_purchases_ = 0;
    int32_t defeated_monsters_ = 0;
    int32_t steps_taken_ = 0;
    int64_t started_at_ = 0;
    bool game_won_ = false;

    ActiveEvent active_;
    ActiveEvent stack_[8];
    uint8_t stack_size_ = 0;
    bool event_waiting_monster_ = false;
    bool resume_event_after_dialog_ = false;
    // 待确认对话（NPC 对话完成后推进台词/移动小偷）
    uint8_t pending_kind_ = 0; // 0=无 1=npc
    int16_t pending_index_ = -1;
    bool pending_event_talk_ = false;
    // 当前选项上下文（resolveChoice 使用）
    uint8_t choice_kind_ = 0;
    int16_t choice_npc_index_ = -1;
    std::vector<int> choice_targets_;

    // ---- 内部实现 ----
    FloorState* ensureFloor(int level);
    void clearAllFloors();
    static void clearCell(Cell& c) { c.id = 0; c.flags = 0; c.x1 = c.x2 = c.x3 = 0; c.ev = 0; }
    Cell* visibleCell(int layer, int idx);
    const Cell* visibleCell(int layer, int idx) const;
    bool visited(int level) const { return (visited_mask_ >> level) & 1u; }
    void markVisited(int level) { visited_mask_ |= (1ull << level); }

    void emitState() const { if (host_) host_->onStateChanged(); }
    void notice(const std::string& s) const { if (host_) host_->onNotice(s.c_str()); }
    void emitDialog(const DialogRequest& req) const { if (host_) host_->onDialog(req); }
    void emitChoice(const ChoiceRequest& req) const { if (host_) host_->onChoice(req); }

    // 碰撞/移动
    struct Outcome { bool move = false; bool changed = false; };
    Outcome collide(int index, bool fromEvent);
    bool collisionWillEnter(int index) const;
    int monsterOwnerAt(int index) const;
    void collectProp(int index, Cell& cell);
    Outcome openDoor(int index, Cell& cell);
    Outcome fightMonster(int owner, bool fromEvent, int entryIndex);
    void addItem(int itemId, int amount);

    // 地图魔法
    bool settleMapMagicBeforeEntry(int index);
    bool canSurviveMapMagic(const FloorState& st, int index, int startingHp, int shieldId) const;
    int mapMagicResultingHp(const FloorState& st, int index, int startingHp) const;
    bool applyMapMagic(int index);
    bool tileIsClear(const FloorState& st, int index) const;
    static bool sameNeighbor(int a, int b);

    // 楼层切换
    bool switchFloor(int diff, int standIndex);
    bool jumpToFloor(int level, int index, bool consumeArrivalEvent);
    void consumeArrivalEvent();
    int arrivalIndexForStair(const FloorState& st, int diff) const;
    int arrivalIndexForFlight(int targetFloor, int diff) const;

    // 门/怪物触发器
    void triggerAppearDoorEvent(FloorState& st, int index);
    void triggerDisappearDoorEvent(FloorState& st, int index);
    void triggerMonsterRemoved(int index);
    void applyScriptedAftermath(FloorState& st, int index);
    void applyDoorGroupRewards(const DoorGroup& g);
    void revealAfterSecretOpen(int index);
    bool wallDoorRequirementsMet(int index) const;

    // 事件
    void startEvent(int eventId, int triggerIndex = -1);
    void continueEvent();
    void finishEvent();
    void applyFirstStrike(int eventId);
    void addMonsterDoorGroups(int eventId);
    void addEntity(int layer, int index, int id, int overrideEvent = -1);
    void showHiddenIndex(int index);
    void weakMonster(int index, int percent);
    void applyAppear(int offset, int count);
    void applyDisappear(int offset, int count);
    void applyMove(int offset, int count);

    // NPC
    void interactNpc(int index, Cell& cell);
    void showNpcTalk(int index, Cell& cell, const NpcDef& info);
    void resolveNpcTrade(int index);
    void completeNpcDialog(int index, bool eventTalk);
    void moveThief(int index, Cell& cell, const NpcDef& info);

    // 商店/道具/飞行
    void requestShop();
    void requestFly();
    void requestMonsterBook();
    void useBomb();
    bool wallCanBreak(const Cell& c) const;
    void parseDialogPage(int pageIndex, DialogRequest& req) const;
};

size_t dialogPageLineCount(int pageIndex);
const char* dialogPageLine(int pageIndex, int lineNo);

} // namespace mt
