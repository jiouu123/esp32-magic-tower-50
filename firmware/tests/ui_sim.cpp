// 主机端 UI 仿真器：用桩替换 Arduino/显示/输入，运行真实的 App 界面代码并导出帧缓冲为 PPM，
// 用于在没有硬件的情况下检查界面布局与流程。
#include "app.h"
#include "config.h"
#include "game_data.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

unsigned long g_ms = 0;
unsigned long millis() { return g_ms; }
SerialStub Serial;
EspStub ESP;
LittleFSClass LittleFS;

static uint8_t g_pendingKey = 0;
static uint16_t* g_fb = nullptr;
static int g_snapIndex = 0;
static std::string g_snapDir;
static std::string g_snapLabel;
static int g_flushCount = 0;

// ---- FileStub / LittleFSClass 桩实现 ----
size_t FileStub::size() {
    if (!valid) return 0;
    auto it = LittleFS.files.find(path);
    return it == LittleFS.files.end() ? 0 : it->second.size();
}
size_t FileStub::read(uint8_t* buf, size_t len) {
    if (!valid) return 0;
    auto it = LittleFS.files.find(path);
    if (it == LittleFS.files.end()) return 0;
    const auto& v = it->second;
    size_t n = v.size() - pos;
    if (n > len) n = len;
    memcpy(buf, v.data() + pos, n);
    pos += n;
    return n;
}
size_t FileStub::write(const uint8_t* buf, size_t len) {
    if (!valid || !writable) return 0;
    auto& v = LittleFS.files[path];
    if (pos + len > v.size()) v.resize(pos + len);
    memcpy(v.data() + pos, buf, len);
    pos += len;
    return len;
}
void FileStub::close() { valid = false; }

bool LittleFSClass::exists(const char* p) { return files.find(p) != files.end(); }
FileStub LittleFSClass::open(const char* p, const char* mode) {
    FileStub f;
    f.path = p;
    if (mode && mode[0] == 'w') {
        files[p] = {};
        f.writable = true;
        f.valid = true;
        f.pos = 0;
    } else {
        f.valid = files.find(p) != files.end();
        f.pos = 0;
    }
    return f;
}
bool LittleFSClass::remove(const char* p) { return files.erase(p) > 0; }
bool LittleFSClass::rename(const char* from, const char* to) {
    auto it = files.find(from);
    if (it == files.end()) return false;
    files[to] = it->second;
    files.erase(it);
    return true;
}

// ---- St7789 桩实现：捕获帧缓冲并写 PPM ----
bool St7789::begin(uint16_t* framebuffer) {
    fb_ = framebuffer;
    g_fb = framebuffer;
    ready_ = true;
    return true;
}
void St7789::setBacklight(uint8_t) {}
void St7789::flush() {
    if (!g_fb) return;
    ++g_flushCount;
    char name[256];
    if (!g_snapLabel.empty()) {
        snprintf(name, sizeof(name), "%s/%02d_%s.ppm", g_snapDir.c_str(), g_snapIndex, g_snapLabel.c_str());
    } else {
        snprintf(name, sizeof(name), "%s/%02d.ppm", g_snapDir.c_str(), g_snapIndex);
    }
    printf("[SNAP] %s\n", name);
    g_snapIndex++;
    g_snapLabel.clear();
    FILE* f = fopen(name, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", LCD_WIDTH, LCD_HEIGHT);
    const uint8_t* bytes = (const uint8_t*)g_fb;
    for (int i = 0; i < LCD_WIDTH * LCD_HEIGHT; ++i) {
        uint16_t raw = (uint16_t)((bytes[2 * i] << 8) | bytes[2 * i + 1]); // 大端 RGB565
        uint8_t r5 = (raw >> 11) & 0x1F, g6 = (raw >> 5) & 0x3F, b5 = raw & 0x1F;
        uint8_t rgb[3] = {(uint8_t)((r5 << 3) | (r5 >> 2)), (uint8_t)((g6 << 2) | (g6 >> 4)), (uint8_t)((b5 << 3) | (b5 >> 2))};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

uint8_t Input::poll(unsigned long) {
    uint8_t v = g_pendingKey;
    g_pendingKey = 0;
    return v;
}
void Input::begin() {}

// ---- 仿真驱动 ----
static void label(const char* s) { g_snapLabel = s; }
static void feed(App& app, uint8_t keys, unsigned long dt = 120) {
    g_pendingKey = keys;
    g_ms += dt;
    app.loop();
}
static void idle(App& app, unsigned long dt = 100) {
    g_pendingKey = 0;
    g_ms += dt;
    app.loop();
}
static void putSave(const std::vector<uint8_t>& data) {
    LittleFS.files["/mt50_save.bin"] = data;
    LittleFS.files.erase("/mt50_save.tmp");
    LittleFS.files.erase("/mt50_save.bak");
}

#define K_UP (1u << BTN_UP)
#define K_DOWN (1u << BTN_DOWN)
#define K_LEFT (1u << BTN_LEFT)
#define K_RIGHT (1u << BTN_RIGHT)
#define K_A (1u << BTN_A)
#define K_B (1u << BTN_B)
#define K_MENU (1u << BTN_MENU)

int main(int argc, char** argv) {
    g_snapDir = argc > 1 ? argv[1] : ".";
    LittleFS.files.clear();

    // ---------- 场景 1：空存档 → 标题 → 新游戏 → 地图/拾取/菜单/空道具栏 ----------
    {
        printf("=== scenario 1: title & new game ===\n");
        App* app = new App();
        label("title_empty");
        app->begin();
        label("map_new_game");
        feed(*app, K_A);
        feed(*app, K_LEFT);   // (4,10)
        label("map_pickup_key");
        feed(*app, K_UP);     // 拾取黄钥匙 (4,9)
        label("map_door_open");
        feed(*app, K_DOWN); feed(*app, K_RIGHT); feed(*app, K_UP); feed(*app, K_UP); // 撞门消耗钥匙
        feed(*app, K_UP);     // 进入门上格
        label("menu");
        feed(*app, K_B);
        label("items_empty");
        feed(*app, K_A);
        feed(*app, K_B);
        feed(*app, K_B);
        // 长按方向键连发不需要仿真
        delete app;
    }

    // ---------- 场景 2：读档（2F 小偷旁，带多种道具）→ 地图/对话/道具栏/怪物手册/菜单 ----------
    {
        printf("=== scenario 2: load save on 2F ===\n");
        mt::GameCore g;
        g.resetGame();
        g.debugHero().gold = 320;
        g.debugHero().items[18] = 1; // 怪物手册
        g.debugHero().items[20] = 1; // 飞行魔杖
        g.debugHero().items[24] = 1; // 炸弹
        g.debugHero().items[26] = 1; // 圣水
        g.debugHero().items[1] = 2;  // 黄钥匙
        g.debugHero().items[2] = 1;  // 蓝钥匙
        g.debugHero().attack = 120;
        g.debugHero().defence = 110;
        g.debugJump(2, 79);
        putSave(g.serialize());

        App* app = new App();
        label("title_with_save");
        app->begin();
        label("map_loaded_f2");
        feed(*app, K_A);       // 继续游戏(读档)
        label("dialog_thief");
        feed(*app, K_UP);      // 与 2F 小偷对话
        label("dialog_thief_after_ack");
        feed(*app, K_A);       // 关闭对话，小偷移动
        label("menu_on_map");
        feed(*app, K_B);       // 打开菜单
        label("items_list");
        feed(*app, K_A);       // 道具列表
        label("items_list_sel2");
        feed(*app, K_DOWN);
        label("dialog_monster_book");
        feed(*app, K_UP); feed(*app, K_A); // 选中 怪物手册 使用
        label("after_book_close");
        feed(*app, K_A);
        // 再打开菜单看怪物手册/道具
        delete app;
    }

    // ---------- 场景 3：4F 商店选项框 ----------
    {
        printf("=== scenario 3: shop on 4F ===\n");
        mt::GameCore g;
        g.resetGame();
        g.debugHero().gold = 520;
        g.debugHero().hp = 880;
        g.debugHero().items[1] = 3;
        g.debugJump(4, 16);
        putSave(g.serialize());
        App* app = new App();
        app->begin();
        feed(*app, K_A);
        label("choice_shop");
        feed(*app, K_UP);      // 进入建筑 -> 打开商店
        label("choice_shop_sel_attack");
        feed(*app, K_DOWN);    // 选中 攻击
        label("choice_shop_after_buy");
        feed(*app, K_A);       // 购买攻击 -> 重新弹窗
        label("map_after_leave_shop");
        feed(*app, K_B);       // 取消/离开
        delete app;
    }

    // ---------- 场景 4：飞行魔杖选项框 ----------
    {
        printf("=== scenario 4: fly choice ===\n");
        mt::GameCore g;
        g.resetGame();
        g.debugHero().items[20] = 1;
        g.debugJump(2, 1); // 2F 楼梯旁 (0,1)
        putSave(g.serialize());
        App* app = new App();
        app->begin();
        feed(*app, K_A);   // 读档
        feed(*app, K_B);   // 菜单
        feed(*app, K_A);   // 道具
        label("items_list_fly");
        feed(*app, K_DOWN); // 选中飞行魔杖
        label("choice_fly");
        feed(*app, K_A);    // 使用
        label("map_after_fly");
        feed(*app, K_A);    // 飞到第 1 层
        delete app;
    }

    // ---------- 场景 5：3F 事件剧情（对话框多页） ----------
    {
        printf("=== scenario 5: 3F event 1 ===\n");
        mt::GameCore g;
        g.resetGame();
        g.debugHero().items[1] = 3;
        g.debugHero().gold = 50;
        g.debugJump(3, 103);
        putSave(g.serialize());
        App* app = new App();
        app->begin();
        feed(*app, K_A);
        label("event_chat1");
        feed(*app, K_UP);      // 踏入事件格
        label("event_chat2");
        feed(*app, K_A);
        label("event_chat3");
        feed(*app, K_A);
        label("map_after_event_scene");
        feed(*app, K_A);
        delete app;
    }

    // ---------- 场景 6：通关界面 ----------
    {
        printf("=== scenario 6: victory screen ===\n");
        LittleFS.files.clear();
        App* app = new App();
        app->begin();
        mt::VictorySummary s;
        s.floor = 50; s.hp = 21023; s.attack = 418; s.defence = 517; s.gold = 1195;
        s.defeated = 463; s.steps = 1660; s.seconds = 1832;
        label("victory");
        app->onVictory(s);
        idle(*app);
        delete app;
    }

    // ---------- 场景 7：作弊菜单 ----------
    {
        printf("=== scenario 7: cheat menu ===\n");
        LittleFS.files.clear();
        App* app = new App();
        app->begin();
        feed(*app, K_A);   // 标题 -> 新游戏
        feed(*app, K_B);   // 打开菜单
        for (int i = 0; i < 5; ++i) feed(*app, K_DOWN); // 选中“作弊”
        label("menu_cheat_selected");
        idle(*app);
        label("cheat_screen");
        feed(*app, K_A);   // 进入作弊菜单
        // 依次执行：黄钥匙、蓝钥匙、红钥匙、生命、攻击、防御、金币
        for (int i = 0; i < 7; ++i) {
            feed(*app, K_A);
            if (i < 6) feed(*app, K_DOWN);
        }
        label("cheat_after_actions");
        idle(*app);
        feed(*app, K_DOWN); // 选中“返回”
        feed(*app, K_A);   // 回到普通菜单
        label("menu_after_cheat");
        idle(*app);
        feed(*app, K_B);   // 关闭菜单回到地图
        label("map_after_cheat");
        idle(*app);
        delete app;
    }

    printf("done, snapshots written to %s (%d flushes)\n", g_snapDir.c_str(), g_flushCount);
    return 0;
}
