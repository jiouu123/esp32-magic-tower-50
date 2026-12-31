// 魔塔50层 引擎本机单元测试（g++ 编译）
#include "game_core.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace mt;

static int g_pass = 0, g_fail = 0;
static const char* g_test = "";

#define CHECK(cond) do { if (cond) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, g_test, #cond); } } while (0)
#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); if (_a == _b) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d [%s] %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, g_test, #a, #b, _a, _b); } } while (0)
#define CHECK_STR(a, b) do { std::string _a = (a), _b = (b); if (_a == _b) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d [%s] %s == %s (\"%s\" vs \"%s\")\n", __FILE__, __LINE__, g_test, #a, #b, _a.c_str(), _b.c_str()); } } while (0)

struct TestHost : GameHost {
    std::string lastNotice;
    std::vector<std::string> dialogLines;
    int dialogCount = 0;
    ChoiceRequest lastChoice;
    int choiceCount = 0;
    bool victory = false;
    VictorySummary summary;
    std::vector<uint8_t> storage;
    bool hasStorage = false;
    int stateEvents = 0;
    int64_t nowSec = 0;

    void onStateChanged() override { stateEvents++; }
    int64_t nowSeconds() override { return nowSec; }
    void onNotice(const char* text) override { lastNotice = text; }
    void onDialog(const DialogRequest& req) override {
        dialogLines = req.lines;
        dialogCount++;
    }
    void onChoice(const ChoiceRequest& req) override {
        lastChoice = req;
        choiceCount++;
    }
    void onVictory(const VictorySummary& s) override {
        victory = true;
        summary = s;
    }
    bool storageRead(std::vector<uint8_t>& out) override {
        if (!hasStorage) return false;
        out = storage;
        return true;
    }
    bool storageWrite(const uint8_t* data, size_t len) override {
        storage.assign(data, data + len);
        hasStorage = true;
        return true;
    }
    bool storageExists() override { return hasStorage; }
};

static void begin(const char* name) {
    g_test = name;
    printf("[TEST] %s\n", name);
}

// ---------------------------------------------------------------------------
static void test_formulas() {
    begin("formulas");
    CHECK_EQ(GameCore::pickupRatio(0), 1);
    CHECK_EQ(GameCore::pickupRatio(1), 1);
    CHECK_EQ(GameCore::pickupRatio(10), 1);
    CHECK_EQ(GameCore::pickupRatio(11), 2);
    CHECK_EQ(GameCore::pickupRatio(21), 3);
    CHECK_EQ(GameCore::pickupRatio(31), 4);
    CHECK_EQ(GameCore::pickupRatio(41), 5);
    CHECK_EQ(GameCore::pickupRatio(50), 5);
    CHECK_EQ(GameCore::shopCost(0), 20);
    CHECK_EQ(GameCore::shopCost(1), 40);
    CHECK_EQ(GameCore::shopCost(2), 80);
    CHECK_EQ(GameCore::shopCost(3), 140);
    CHECK_EQ(GameCore::shopCost(4), 220);
    CHECK_EQ(GameCore::shopRatioForFloor(4), 1);
    CHECK_EQ(GameCore::shopRatioForFloor(12), 2);
    CHECK_EQ(GameCore::shopRatioForFloor(32), 4);
    CHECK_EQ(GameCore::shopRatioForFloor(46), 5);
    CHECK_EQ(GameCore::shopRatioForFloor(25), 3);

    GameCore g;
    CHECK_EQ(g.floorLevel(), 1);
    CHECK_EQ(g.heroIndex(), 115);
    CHECK_EQ(g.hero().hp, 1000);
    CHECK_EQ(g.hero().attack, 100);
    CHECK_EQ(g.hero().defence, 100);
    CHECK_EQ(g.hero().gold, 0);
    CHECK_EQ(g.holyWaterGain(), 1480);
    CHECK_EQ(g.predictedDamageId(100), 0);   // 绿史莱姆一击必杀 0 伤
    CHECK_EQ(g.predictedDamageId(132), -1);  // 魔王无法破防
    CHECK_EQ(g.itemCount(1), 0);
}

// ---------------------------------------------------------------------------
static void test_playthrough_1_to_3() {
    begin("playthrough 1F->2F->3F event+thief");
    TestHost host;
    GameCore g(&host);
    auto step = [&](int dir) { return g.move(dir); };

    // 拾取黄钥匙 (4,9)=103
    CHECK(step(3)); CHECK_EQ(g.heroIndex(), 114);
    CHECK(step(0)); CHECK_EQ(g.heroIndex(), 103);
    CHECK_EQ(g.itemCount(1), 1);
    CHECK_STR(host.lastNotice, "获得 黄色钥匙");
    // 返回并开黄门 (5,8)=93
    CHECK(step(2)); CHECK(step(1)); CHECK(step(0)); CHECK_EQ(g.heroIndex(), 104);
    CHECK(!step(0)); CHECK_EQ(g.heroIndex(), 104); // 撞门：消耗钥匙，不进入
    CHECK_EQ(g.itemCount(1), 0);
    CHECK_EQ(g.state(1).cells[L_DOOR][93].id, 0);
    CHECK(step(0)); CHECK_EQ(g.heroIndex(), 93);
    CHECK(step(0)); CHECK_EQ(g.heroIndex(), 82);
    for (int i = 0; i < 5; i++) CHECK(step(1));
    CHECK_EQ(g.heroIndex(), 87);
    for (int i = 0; i < 7; i++) CHECK(step(0));
    CHECK_EQ(g.heroIndex(), 10);
    for (int i = 0; i < 5; i++) CHECK(step(3));
    CHECK_EQ(g.heroIndex(), 5);
    // 击败三只史莱姆（撞怪当步不移动）
    CHECK(!step(3)); CHECK_EQ(g.heroIndex(), 5);
    CHECK_EQ(g.hero().gold, 1);   // 绿史莱姆
    CHECK_EQ(g.hero().hp, 1000);
    CHECK_STR(host.lastNotice, "获得 黄色钥匙"); // 0 伤害不覆盖提示
    CHECK(step(3)); CHECK_EQ(g.heroIndex(), 4);
    CHECK(!step(3)); CHECK_EQ(g.heroIndex(), 4); // 红史莱姆
    CHECK_EQ(g.hero().gold, 3);
    CHECK(step(3)); CHECK_EQ(g.heroIndex(), 3);
    CHECK(!step(3)); CHECK_EQ(g.heroIndex(), 3); // 绿史莱姆
    CHECK_EQ(g.hero().gold, 4);
    CHECK(step(3)); CHECK_EQ(g.heroIndex(), 2);
    CHECK(step(3)); CHECK_EQ(g.heroIndex(), 1);
    CHECK(!step(3)); // 上楼楼梯（触发换层）
    CHECK_EQ(g.floorLevel(), 2);
    CHECK_EQ(g.heroIndex(), 11); // 楼梯落点 (0,1)
    // 下到 2F 上楼楼梯 (0,10)=110（踩上楼梯当步触发换层且不移动）
    for (int i = 0; i < 8; i++) CHECK(step(2));
    CHECK_EQ(g.heroIndex(), 99);
    CHECK(!step(2));
    CHECK_EQ(g.floorLevel(), 3);
    CHECK_EQ(g.heroIndex(), 111); // 3F 落点 (1,10)
    // 走向 3F 事件格 (4,8)=92
    CHECK(step(1)); CHECK(step(1)); CHECK(step(1)); CHECK_EQ(g.heroIndex(), 114);
    CHECK(step(0)); CHECK_EQ(g.heroIndex(), 103);
    CHECK(!step(0)); // 触发事件 1
    CHECK(g.eventActive());
    CHECK_EQ(g.activeEventId(), 1);
    CHECK_EQ(host.dialogCount, 1);
    CHECK(host.dialogLines.size() == 1 && host.dialogLines[0].find("魔王Zero") != std::string::npos);
    CHECK(!g.move(1)); // 事件进行中不能移动
    g.acknowledgeDialog();
    CHECK_EQ(host.dialogCount, 2);
    CHECK_STR(host.dialogLines[0], "什么？");
    g.acknowledgeDialog();
    CHECK_EQ(host.dialogCount, 3);
    CHECK_EQ((int)host.dialogLines.size(), 3);
    CHECK_STR(host.dialogLines[2], "------喂！醒醒！");
    // 存档应被禁止（剧情进行中）
    CHECK(!g.saveGame());
    CHECK_STR(host.lastNotice, "剧情进行中，暂时不能存档");
    g.acknowledgeDialog();
    CHECK(!g.eventActive());
    CHECK_EQ(g.floorLevel(), 2);
    CHECK_EQ(g.heroIndex(), 79); // (2,7)
    CHECK_EQ(g.hero().hp, 400);
    CHECK_EQ(g.hero().attack, 10);
    CHECK_EQ(g.hero().defence, 10);
    CHECK_EQ(g.hero().gold, 4);
    CHECK_EQ(g.state(3).cells[L_EVENT][92].id, 0); // 事件格被消耗
    CHECK_EQ(g.state(3).cells[L_MONSTER][70].id, 0); // 魔王Zero 已消失

    // 存档/读档
    CHECK(g.saveGame());
    CHECK_STR(host.lastNotice, "存档完成");
    TestHost host2;
    host2.storage = host.storage; host2.hasStorage = true;
    GameCore g2(&host2);
    CHECK(g2.loadGame());
    CHECK_STR(host2.lastNotice, "读档完成");
    CHECK_EQ(g2.floorLevel(), 2);
    CHECK_EQ(g2.heroIndex(), 79);
    CHECK_EQ(g2.hero().hp, 400);
    CHECK_EQ(g2.hero().attack, 10);
    CHECK_EQ(g2.hero().gold, 4);
    CHECK_EQ(g2.state(3).cells[L_MONSTER][70].id, 0);
    CHECK_EQ(g2.state(1).cells[L_DOOR][93].id, 0);
    // 损坏存档
    std::vector<uint8_t> bad = host.storage; bad[20] ^= 0x55;
    CHECK(!g2.deserialize(bad.data(), bad.size()));
    CHECK_EQ(g2.heroIndex(), 79);

    // 与 2F 小偷对话（第1段）
    CHECK(!step(0));
    CHECK_EQ(g.heroIndex(), 79);
    CHECK_EQ(host.dialogCount, 4);
    CHECK(host.dialogLines[0].find("你清醒了吗") != std::string::npos);
    g.acknowledgeDialog();
    // 小偷移到 (0,8)=88，并打通 (1,6)=67 的墙
    CHECK_EQ(g.state(2).cells[L_NPC][68].id, 0);
    CHECK_EQ(g.state(2).cells[L_NPC][88].id, 1);
    CHECK_EQ(g.state(2).cells[L_WALL][67].id, 0);
    // 走到 (0,8) 继续对话
    CHECK(step(0)); CHECK_EQ(g.heroIndex(), 68);
    CHECK(step(3)); CHECK_EQ(g.heroIndex(), 67);
    CHECK(step(3)); CHECK_EQ(g.heroIndex(), 66);
    CHECK(step(2)); CHECK_EQ(g.heroIndex(), 77);
    CHECK(!step(2)); // 撞到小偷 NPC
    CHECK_EQ(g.heroIndex(), 77);
    CHECK_EQ(host.dialogCount, 5);
    CHECK(host.dialogLines[0].find("我们终于逃出来了") != std::string::npos);
    g.acknowledgeDialog();
    CHECK_EQ(g.state(2).cells[L_NPC][88].id, 0); // 小偷离开
    CHECK(step(2)); CHECK_EQ(g.heroIndex(), 88);
    CHECK(step(2)); CHECK_EQ(g.heroIndex(), 99);
    CHECK(!step(2)); // 踩上楼楼梯
    CHECK_EQ(g.floorLevel(), 3);
    CHECK_EQ(g.heroIndex(), 111);

    // 再读档后应回到事件刚结束的状态
    CHECK(!g2.move(0)); // 与 g2 中 NPC 对话（不移动）
    CHECK_EQ(host2.dialogCount, 1);
    CHECK_EQ(g2.heroIndex(), 79);
}

// ---------------------------------------------------------------------------
static void test_npc_trade_and_shop() {
    begin("npc trade / shop");
    TestHost host;
    GameCore g(&host);
    // 祝福商人 NPC3 在 2F (10,6)=76；站在 (10,7)=87? 检查地图 (10,7) 是 '.'
    g.resetGame();
    g.debugJump(2, 87);
    // 面向商人 (10,6)=76 向上
    CHECK(!g.move(0));
    CHECK_EQ(host.lastChoice.kind, 1);
    CHECK_EQ(host.lastChoice.npcIndex, 76);
    CHECK_STR(host.lastChoice.title, "商人");
    CHECK_STR(host.lastChoice.options[0], "接受");
    CHECK_STR(host.lastChoice.options[1], "拒绝");
    int atk0 = g.hero().attack, def0 = g.hero().defence;
    g.resolveChoice(1); // 拒绝
    CHECK_EQ(g.hero().attack, atk0);
    CHECK_EQ(g.hero().defence, def0);
    CHECK_EQ(host.dialogCount, 0);
    // 再对话，接受：攻击/防御 +3%
    CHECK(!g.move(0));
    CHECK_EQ(host.choiceCount, 2);
    g.resolveChoice(0);
    CHECK_EQ(g.hero().attack, atk0 + atk0 * 3 / 100);
    CHECK_EQ(g.hero().defence, def0 + def0 * 3 / 100);
    CHECK_EQ(host.dialogCount, 1);
    g.acknowledgeDialog();
    // 祝福商人只有 1 页台词，未限制(false) 且台词已讲完 -> NPC 离开
    CHECK_EQ(g.state(2).cells[L_NPC][76].id, 0);
    int choiceBase = host.choiceCount;

    // 商店：4F 建筑 (5,0)=5，站在 (5,1)=16 向上进入
    g.resetGame();
    g.debugJump(4, 16);
    g.debugHero().gold = 1000;
    CHECK(!g.move(0));
    CHECK_EQ(host.lastChoice.kind, 2);
    CHECK_STR(host.lastChoice.title, "能力祭坛");
    CHECK_EQ((int)host.lastChoice.options.size(), 4);
    CHECK(host.lastChoice.body.find("需要 20 金币") != std::string::npos);
    int hp0 = g.hero().hp, atk1 = g.hero().attack, def1 = g.hero().defence;
    g.resolveChoice(2); // 买防御 +4*1
    CHECK_EQ(g.hero().defence, def1 + 4);
    CHECK_EQ(g.hero().gold, 980);
    CHECK_EQ(g.shopPurchases(), 1);
    CHECK_EQ(host.choiceCount, choiceBase + 2); // 重新弹出商店
    CHECK(host.lastChoice.body.find("需要 40 金币") != std::string::npos);
    g.resolveChoice(0); // 买生命 +200
    CHECK_EQ(g.hero().hp, hp0 + 200);
    CHECK_EQ(g.hero().gold, 940);
    CHECK_EQ(g.shopPurchases(), 2);
    CHECK(host.lastChoice.body.find("需要 80 金币") != std::string::npos);
    g.resolveChoice(1); // 买攻击 +2*1
    CHECK_EQ(g.hero().attack, atk1 + 2);
    CHECK_EQ(g.hero().gold, 860);
    CHECK(host.lastChoice.body.find("需要 140 金币") != std::string::npos);
    g.resolveChoice(3); // 离开
    CHECK_EQ(g.shopPurchases(), 3);
    CHECK_EQ(host.choiceCount, choiceBase + 4); // 三次购买各重弹一次
    // 金币不足
    g.debugHero().gold = 5;
    CHECK(!g.buyShop(0));
    CHECK_STR(host.lastNotice, "金币不足");
}

// ---------------------------------------------------------------------------
static void test_items() {
    begin("items");
    TestHost host;
    GameCore g(&host);

    // 圣水：holy water gain = round(0.74*(atk+def))*10
    g.resetGame();
    g.debugHero().attack = 100; g.debugHero().defence = 100;
    g.debugHero().items[26] = 1;
    g.useProp(26);
    CHECK_EQ(g.hero().hp, 1000 + 1480);
    CHECK_EQ(g.itemCount(26), 0);

    // 幸运金币：战斗金币 x2
    g.resetGame();
    g.debugHero().items[27] = 1;
    FloorState& F1 = g.state(1);
    memset(&F1.cells[L_PROP][104], 0, sizeof(Cell));
    F1.cells[L_MONSTER][104].id = 100;
    g.move(0); // 击败绿史莱姆，金钱 1*2=2
    CHECK_EQ(g.hero().gold, 2);
    CHECK_EQ(g.hero().hp, 1000);

    // 十字架：对兽人 111 攻击翻倍；无十字架时攻击 100<def? 兽人 def=5, atk 10 -> 无十字架可破防但伤害高
    {
        GameCore c;
        c.debugHero().attack = 10; c.debugHero().defence = 10;
        FloorState& st = c.state(1);
        memset(&st.cells[L_MONSTER][104], 0, sizeof(Cell));
        st.cells[L_MONSTER][104].id = 111; // 兽人 hp260 atk85 def5 gold18
        int dmgNoCross = c.predictedDamageId(111);
        // per_hit=5, hits=52, monster_hits=51, atk-def=75 -> 3825
        CHECK_EQ(dmgNoCross, 3825);
        c.debugHero().items[28] = 1;
        int dmgCross = c.predictedDamageId(111);
        // per_hit=20-5=15, hits=ceil(260/15)=18, monster_hits=17, 17*75=1275
        CHECK_EQ(dmgCross, 1275);
    }

    // 炸弹：炸死相邻 hp<500 的怪物，不伤 boss；获得金币
    g.resetGame();
    g.debugHero().items[24] = 1;
    {
        FloorState& st = g.state(1);
        memset(&st.cells[L_MONSTER][104], 0, sizeof(Cell));
        st.cells[L_MONSTER][104].id = 100; // 绿史莱姆 hp35 gold1
        g.useProp(24);
        CHECK_EQ(st.cells[L_MONSTER][104].id, 0);
        CHECK_EQ(g.hero().gold, 1);
        CHECK_EQ(g.itemCount(24), 0);
        CHECK_STR(host.lastNotice, "炸弹消灭 1 个敌人，获得 1 金币");
        // 对魔王无效
        g.debugHero().items[24] = 1;
        st.cells[L_MONSTER][104].id = 132; // hp8000
        g.useProp(24);
        CHECK_EQ(st.cells[L_MONSTER][104].id, 132);
        CHECK_EQ(g.itemCount(24), 0);
    }

    // 镐：打掉相邻可破墙，消耗
    g.resetGame();
    g.debugHero().items[21] = 1;
    g.debugJump(1, 114); // (4,10) 左侧 113 为墙
    {
        FloorState& st = g.state(1);
        CHECK(st.cells[L_WALL][113].id != 0);
        g.useProp(21);
        CHECK_EQ(st.cells[L_WALL][113].id, 0);
        CHECK_EQ(g.itemCount(21), 0);
    }

    // 地震卷轴：清除全层可破墙
    g.resetGame();
    g.debugHero().items[22] = 1;
    {
        int wallsBefore = 0;
        FloorState& st = g.state(1);
        for (int i = 0; i < 121; i++) if (g.isVisible(&st.cells[L_WALL][i]) && (st.cells[L_WALL][i].flags & F_CAN_BREAK)) wallsBefore++;
        g.useProp(22);
        int wallsAfter = 0;
        for (int i = 0; i < 121; i++) if (g.isVisible(&st.cells[L_WALL][i]) && (st.cells[L_WALL][i].flags & F_CAN_BREAK)) wallsAfter++;
        CHECK(wallsBefore > 0);
        CHECK_EQ(wallsAfter, 0);
        CHECK_EQ(g.itemCount(22), 0);
    }

    // 魔法钥匙：打开全层黄门
    g.resetGame();
    g.debugHero().items[25] = 1;
    {
        FloorState& st = g.state(1);
        g.useProp(25);
        int yellowLeft = 0;
        for (int i = 0; i < 121; i++) if (st.cells[L_DOOR][i].id == 1001 && g.isVisible(&st.cells[L_DOOR][i])) yellowLeft++;
        CHECK_EQ(yellowLeft, 0);
        CHECK_EQ(g.itemCount(25), 0);
    }

    // 冰冻魔法：清除相邻熔岩，不消耗
    g.resetGame();
    g.debugHero().items[23] = 1;
    g.debugJump(13, 49); // (5,4) 熔岩层，位置本身需可站立；下方 60 为熔岩
    {
        static const int offs[4] = {-11, 1, 11, -1};
        FloorState& st = g.state(13);
        int cleared = 0;
        for (int d = 0; d < 4; d++) {
            int ni = 49 + offs[d];
            if (ni >= 0 && ni < 121 && st.cells[L_LAVA][ni].id != 0) cleared++;
        }
        g.useProp(23);
        int left = 0;
        for (int d = 0; d < 4; d++) {
            int ni = 49 + offs[d];
            if (ni >= 0 && ni < 121 && st.cells[L_LAVA][ni].id != 0) left++;
        }
        CHECK(cleared > 0);
        CHECK_EQ(left, 0);
        CHECK_EQ(g.itemCount(23), 1);
    }

    // 中心飞行器
    g.resetGame();
    g.debugHero().items[32] = 1;
    g.useProp(32);
    CHECK_EQ(g.heroIndex(), 120 - 115);
    CHECK_EQ(g.itemCount(32), 0);

    // 上楼器 / 下楼器
    g.resetGame();
    g.debugHero().items[30] = 1;
    g.debugHero().items[31] = 1;
    // 当前位置 (5,10) 在 2F 为 "G"(怪物门) 不空，故先跳到空位
    g.debugJump(2, 11);
    g.useProp(30);
    CHECK_EQ(g.floorLevel(), 3);
    CHECK_EQ(g.heroIndex(), 11);
    CHECK_EQ(g.itemCount(30), 0);
    g.useProp(31);
    CHECK_EQ(g.floorLevel(), 2);
    CHECK_EQ(g.heroIndex(), 11);
    CHECK_EQ(g.itemCount(31), 0);

    // 怪物手册
    g.resetGame();
    g.debugHero().items[18] = 1;
    int dc = host.dialogCount;
    g.useProp(18);
    CHECK_EQ(host.dialogCount, dc + 1);
    CHECK(host.dialogLines.size() >= 1);
    CHECK(host.dialogLines[0].find("绿色史莱姆") != std::string::npos);
    CHECK(host.dialogLines[0].find("伤害 0") != std::string::npos);
    CHECK_EQ(g.itemCount(18), 1);
}

// ---------------------------------------------------------------------------
static void test_map_magic_and_combat() {
    begin("map magic & combat");
    TestHost host;
    GameCore g(&host);
    g.resetGame();
    g.debugJump(40, 60);
    FloorState& st = g.state(40);
    // 清空周围（构造干净的地图魔法测试场景）
    for (int l = 0; l < LAYER_COUNT; l++)
        for (int i = 0; i < 121; i++) memset(&st.cells[l][i], 0, sizeof(Cell));
    g.debugHero().hp = 1000; g.debugHero().attack = 500; g.debugHero().defence = 100;
    // 目标格 60 (x5,y5)，巫师 125 在左侧 59
    st.cells[L_MONSTER][59].id = 125; // 初级巫师 magic 100
    // 英雄在 49 (x5,y4)，向下进入 60
    g.debugJump(40, 49);
    bool moved = g.move(2);
    CHECK(moved);
    CHECK_EQ(g.heroIndex(), 60);
    CHECK_EQ(g.hero().hp, 900); // 1000 - 100

    // 魔法警卫夹击：130 在 59 与 61，进入 60 生命减半
    g.debugHero().hp = 1000;
    st.cells[L_MONSTER][59].id = 130;
    st.cells[L_MONSTER][61].id = 130;
    g.debugJump(40, 49);
    CHECK(g.move(2));
    CHECK_EQ(g.hero().hp, 500);
    CHECK_EQ(g.heroIndex(), 60);

    // 神圣盾(17) / 魔法免疫：不受地图魔法影响
    g.debugHero().hp = 1000;
    g.debugHero().shield_id = 17;
    g.debugHero().magic_immune = true;
    g.debugJump(40, 49);
    CHECK(g.move(2));
    CHECK_EQ(g.hero().hp, 1000);
    // 巫师旁战斗：不扣场伤；并且先攻/倍伤等
    st.cells[L_MONSTER][59].id = 125;
    memset(&st.cells[L_MONSTER][61], 0, sizeof(Cell));
    g.debugJump(40, 49);
    CHECK(g.move(2));
    CHECK_EQ(g.hero().hp, 1000);

    // 非免疫状态下攻击巫师旁怪物：战斗后应连同目标格场伤一起扣除
    g.debugHero().hp = 1000;
    g.debugHero().shield_id = 0;
    g.debugHero().magic_immune = false;
    st.cells[L_MONSTER][59].id = 125;
    st.cells[L_MONSTER][60].id = 100; // 绿史莱姆，一击必杀，战斗伤害 0
    g.debugJump(40, 49);
    CHECK(!g.move(2)); // 击败怪物不前进
    CHECK_EQ(st.cells[L_MONSTER][60].id, 0);
    CHECK_EQ(g.hero().hp, 900); // 1000 - 巫师场伤 100

    // 魔法警卫夹击下攻击怪物：场伤减半同样要在战后扣除
    g.debugHero().hp = 1000;
    memset(&st.cells[L_MONSTER][59], 0, sizeof(Cell));
    st.cells[L_MONSTER][59].id = 130;
    st.cells[L_MONSTER][61].id = 130;
    st.cells[L_MONSTER][60].id = 100;
    g.debugJump(40, 49);
    CHECK(!g.move(2));
    CHECK_EQ(g.hero().hp, 500);

    // 巫师伤害会阻止进入（致死判定）
    g.debugHero().shield_id = 0; g.debugHero().magic_immune = false;
    g.debugHero().hp = 100;
    st.cells[L_MONSTER][59].id = 125;
    g.debugJump(40, 49);
    CHECK(!g.move(2));
    CHECK_EQ(g.heroIndex(), 49);
    CHECK_STR(host.lastNotice, "踏入此格会被巫师杀死");

    // 战斗：先攻怪物 (first_attack) 多打一次
    g.resetGame();
    g.debugJump(1, 104); // (5,9)
    {
        FloorState& st1 = g.state(1);
        memset(&st1.cells[L_MONSTER][104], 0, sizeof(Cell));
        memset(&st1.cells[L_STAIR][0], 0, sizeof(Cell));
    }
    // 用 125 巫师 vs 英雄 攻击 200 防 50：不适用；改在 104 放置 骷髅士兵 105 (hp55 atk52 def12 gold8)
    // 先把英雄挪到 104 下方? 英雄已在 104。放在 115 下方不行。
    // 把怪物放在 93? 它是门已被清除；使用 (5,9)=104 的邻居 (5,10)=115 放置怪并站 104。
    g.resetGame();
    g.debugJump(1, 104);
    {
        FloorState& st1 = g.state(1);
        memset(&st1.cells[L_MONSTER][115], 0, sizeof(Cell));
        st1.cells[L_MONSTER][115].id = 105; // 骷髅士兵
        st1.cells[L_MONSTER][115].flags = F_FIRST_ATTACK;
        g.debugHero().attack = 40; g.debugHero().defence = 30; g.debugHero().hp = 1000;
        // hero_atk=40, def=12 -> per_hit=28, hits=ceil(55/28)=2, monster_hits = 1 + 1(先攻) = 2, atk-def=22 -> 44
        CHECK_EQ(g.predictedDamageCell(st1.cells[L_MONSTER][115]), 44);
        CHECK(!g.move(2));
        CHECK_EQ(g.hero().hp, 956);
        CHECK_EQ(g.hero().gold, 8);
        CHECK_EQ(st1.cells[L_MONSTER][115].id, 0);
    }

    // 最终魔王 133 在 50F 被击败 -> 通关
    g.resetGame();
    g.debugJump(50, 60);
    {
        FloorState& st50 = g.state(50);
        for (int i = 0; i < 121; i++) {
            memset(&st50.cells[L_MONSTER][i], 0, sizeof(Cell));
            memset(&st50.cells[L_LAVA][i], 0, sizeof(Cell));
            memset(&st50.cells[L_NPC][i], 0, sizeof(Cell));
        }
        st50.cells[L_MONSTER][49].id = 133; // 英雄在 60，上方邻居 49
        g.debugHero().hp = 30000; g.debugHero().attack = 2000; g.debugHero().defence = 1000;
        // 魔王133: hp5000 atk1580 def190 -> per_hit 1810, hits 3, monster_hits 2, dmg 2*580=1160
        CHECK(!g.move(0));
        CHECK_EQ(g.hero().hp, 30000 - 1160);
        CHECK(g.gameWon());
        CHECK(host.victory);
        CHECK_EQ(host.summary.floor, 50);
    }
}

// ---------------------------------------------------------------------------
static void test_special_floors() {
    begin("special floors 23/39/41");
    TestHost host;
    GameCore g(&host);

    // 23F 白墙机关：触碰 67 号墙 -> 变异并剩余数-1
    g.resetGame();
    g.debugJump(23, 56); // (1,5)
    {
        FloorState& st = g.state(23);
        CHECK(st.doorEvents.hasAppear == 1);
        int before = 0;
        for (int i = 0; i < 121; i++) if (st.doorEvents.appearRemaining.test(i)) before++;
        CHECK(st.cells[L_WALL][67].flags & F_APPEAR_PUZZLE);
        CHECK(!g.move(2)); // 撞击 67
        CHECK_EQ(g.heroIndex(), 56);
        CHECK(!(st.cells[L_WALL][67].flags & F_APPEAR_PUZZLE));
        int after = 0;
        for (int i = 0; i < 121; i++) if (st.doorEvents.appearRemaining.test(i)) after++;
        CHECK_EQ(after, before - 1);
        CHECK_STR(host.lastNotice, "白墙机关发生了变化");
    }

    // 39F 消失门：开 14 与 38 两扇剩余门后触发事件 16 -> 出现 prop32 在 36，门 36 消失
    g.resetGame();
    g.debugHero().items[1] = 5;
    g.debugJump(39, 3); // (3,0) 门 14 在下方 (3,1)
    {
        FloorState& st = g.state(39);
        CHECK(st.cells[L_DOOR][14].id == 1001);
        CHECK(!g.move(2));
        CHECK_EQ(st.cells[L_DOOR][14].id, 0);
        CHECK_EQ(g.itemCount(1), 4);
        CHECK(st.doorEvents.hasDisappear == 1);
    }
    g.debugJump(39, 27); // (5,2) 门 38 在下方 (5,3)
    {
        FloorState& st = g.state(39);
        CHECK(!g.move(2));
        CHECK_EQ(st.cells[L_DOOR][38].id, 0);
        // 事件 16: disappear door 36, appear prop 32 at 36
        CHECK_EQ(st.cells[L_DOOR][36].id, 0);
        CHECK_EQ(st.cells[L_PROP][36].id, 32);
    }
    // 取消门：重开后打开 12（取消列表）不应触发事件，且清除消失门追踪
    g.resetGame();
    g.debugHero().items[1] = 5;
    g.debugJump(39, 1); // (1,0) 门 12 在下方 (1,1)
    {
        FloorState& st = g.state(39);
        CHECK(!g.move(2));
        CHECK_EQ(st.cells[L_DOOR][12].id, 0);
        CHECK(st.doorEvents.hasDisappear == 0);
        CHECK_EQ(st.cells[L_PROP][36].id, 0);
    }

    // 39F 用魔法钥匙清掉全部黄门：取消门 12 同时被打开，消失门事件按规则取消，
    // 不能停留在 remaining 未清空的悬空状态
    g.resetGame();
    g.debugHero().items[25] = 1;
    g.debugJump(39, 60);
    {
        FloorState& st = g.state(39);
        g.useProp(25);
        CHECK_EQ(g.itemCount(25), 0);
        CHECK_EQ(st.cells[L_DOOR][14].id, 0);
        CHECK_EQ(st.cells[L_DOOR][38].id, 0);
        CHECK_EQ(st.cells[L_DOOR][36].id, 0);
        CHECK_EQ(st.cells[L_PROP][36].id, 0);
        CHECK(st.doorEvents.hasDisappear == 0);
    }

    // 41F 墙门：先击败 (1,1)=12 的机关守卫触发 monsterCondition，再在到过 42F 后从 (8,1)=19 接近
    g.resetGame();
    g.debugHero().attack = 1000; g.debugHero().defence = 1000; g.debugHero().hp = 50000;
    g.debugJump(41, 13); // (2,1) 与 12 相邻
    {
        FloorState& st = g.state(41);
        CHECK_EQ(st.cells[L_MONSTER][12].id, 126);
        CHECK(st.cells[L_WALL][20].flags & F_PASSIVE_DOOR);
        CHECK(st.cells[L_MONSTER][20].id == 126 && (st.cells[L_MONSTER][20].flags & F_HIDDEN));
        CHECK(!g.move(3)); // 击败 126 高级巫师
        CHECK_EQ(st.cells[L_MONSTER][12].id, 0);
        CHECK(!(st.cells[L_WALL][20].flags & F_PASSIVE_DOOR)); // 机关解除
        // 未到过 42F：从 19 接近机关尚未解除
        g.debugJump(41, 19);
        CHECK(!g.move(1));
        CHECK_STR(host.lastNotice, "机关尚未解除");
        CHECK(st.cells[L_WALL][20].id != 0);
        // 到过 42F 后从 19 接近：墙消失，隐藏怪显现
        g.debugJump(42, 0);
        g.debugJump(41, 19);
        CHECK(!g.move(1));
        CHECK_EQ(st.cells[L_WALL][20].id, 0);
        CHECK(st.cells[L_MONSTER][20].id != 0);
        CHECK(!(st.cells[L_MONSTER][20].flags & F_HIDDEN));
    }
}

// ---------------------------------------------------------------------------
static void test_fly_and_feather() {
    begin("fly wand & feathers");
    TestHost host;
    GameCore g(&host);
    g.resetGame();
    g.debugHero().items[20] = 1;
    // 不在楼梯旁
    g.useProp(20);
    CHECK_STR(host.lastNotice, "请站在楼梯旁使用");
    // 访问 2F 并站在楼梯旁 (0,1)=11，1F 楼梯在 (0,0)=0 旁
    g.debugJump(2, 11);
    g.debugJump(2, 1); // (0,1) 与 stair 0 相邻
    g.useProp(20);
    CHECK_EQ(host.lastChoice.kind, 3);
    // 可选楼层包含 1F (已访问且有楼梯)
    bool has1 = false; for (size_t i = 0; i < host.lastChoice.targets.size(); i++) if (host.lastChoice.targets[i] == 1) has1 = true;
    CHECK(has1);
    int idx1 = -1;
    for (size_t i = 0; i < host.lastChoice.targets.size(); i++) if (host.lastChoice.targets[i] == 1) idx1 = (int)i;
    g.resolveChoice(idx1);
    CHECK_EQ(g.floorLevel(), 1);
    // 1F 飞行落点应为 down 楼梯? target<cur(1<2) → diff=-1 → wanted_up=true → 1F stair_up idx0 的 stand_index=1
    CHECK_EQ(g.heroIndex(), 1);
    // 目标 44/50 禁止
    g.debugHero().items[20] = 1;
    g.debugJump(1, 1);
    CHECK(!g.flyToFloor(44));
    CHECK(g.flyToFloor(2)); // 2F 已访问，站在 stair 旁
    CHECK_EQ(g.floorLevel(), 2);
}

// ---------------------------------------------------------------------------
static void test_save_time_and_validation() {
    begin("save elapsed time & validation");
    TestHost h1;
    GameCore g(&h1);
    h1.nowSec = 500;
    g.resetGame();          // 以 500s 为起点
    h1.nowSec = 620;        // 已游玩 120s
    CHECK(g.saveGame());
    CHECK(GameCore::isValidSaveData(h1.storage.data(), h1.storage.size()));
    std::vector<uint8_t> bad = h1.storage;
    bad[20] ^= 0x55;
    CHECK(!GameCore::isValidSaveData(bad.data(), bad.size()));

    // 模拟重启：设备 uptime 从 30s 重新开始，读档后已用时应保持 120s 并继续累计
    TestHost h2;
    h2.storage = h1.storage;
    h2.hasStorage = true;
    h2.nowSec = 30;
    GameCore g2(&h2);
    CHECK(g2.loadGame());
    CHECK_EQ(g2.elapsedSeconds(), 120);
    h2.nowSec = 80;
    CHECK_EQ(g2.elapsedSeconds(), 170);
}

int main() {
    test_formulas();
    test_playthrough_1_to_3();
    test_npc_trade_and_shop();
    test_items();
    test_map_magic_and_combat();
    test_special_floors();
    test_fly_and_feather();
    test_save_time_and_validation();
    printf("\nRESULT: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
