// 魔塔50层掌机 —— 应用层（界面、输入分发、LittleFS 存档、主循环）
#pragma once
#include "game_core.h"
#include "st7789.h"
#include "input.h"
#include "gen_sprites.h"
#include "gen_font.h"
#include <string>
#include <vector>

class App : public mt::GameHost {
public:
    App();
    bool begin();
    void loop();

    // ---- GameHost 回调 ----
    void onStateChanged() override;
    void onNotice(const char* text) override;
    void onDialog(const mt::DialogRequest& req) override;
    void onChoice(const mt::ChoiceRequest& req) override;
    void onVictory(const mt::VictorySummary& summary) override;
    int64_t nowSeconds() override;
    bool storageRead(std::vector<uint8_t>& out) override;
    bool storageWrite(const uint8_t* data, size_t len) override;
    bool storageExists() override;

private:
    enum class Screen : uint8_t { TITLE, MAP, MENU, ITEMS, CHEAT };
    enum class Modal : uint8_t { NONE, DIALOG, CHOICE, VICTORY };

    St7789 display_;
    Input input_;
    mt::GameCore core_;
    uint16_t* fb_ = nullptr;

    Screen screen_ = Screen::TITLE;
    Modal modal_ = Modal::NONE;
    bool showDamage_ = true;
    bool dirty_ = true;
    uint8_t animFrame_ = 0;
    unsigned long lastAnimMs_ = 0;

    // 提示条
    std::string notice_;
    unsigned long noticeMs_ = 0;
    bool noticeActive_ = false;

    // 菜单/道具列表
    int menuSel_ = 0;
    std::vector<int> itemIds_;
    int itemSel_ = 0;
    int itemScroll_ = 0;
    int cheatSel_ = 0;

    // 对话框
    std::vector<std::vector<std::string>> dlgPages_;
    int dlgPage_ = 0;

    // 选项框
    mt::ChoiceRequest choice_;
    int choiceSel_ = 0;
    int choiceScroll_ = 0;

    // 通关
    bool hasVictory_ = false;
    mt::VictorySummary victory_;

    // ---- 绘制 ----
    void render();
    void drawTitle();
    void drawMapScreen();
    void drawStatusBar();
    void drawMap();
    void drawBottomBar();
    void drawDialogOverlay();
    void drawChoiceOverlay();
    void drawMenuOverlay();
    void drawItemsScreen();
    void drawCheatScreen();
    void drawVictoryScreen();
    void setNotice(const std::string& s);

    // ---- 图形基础（fb_ 上绘制）----
    void fillRect(int x, int y, int w, int h, uint16_t color);
    void drawRect(int x, int y, int w, int h, uint16_t color);
    void drawSprite(int spriteId, int x, int y);
    void drawSpriteScaled(int spriteId, int x, int y, int scale);
    void drawTinyText(int x, int y, const char* s, uint16_t color);
    int textWidth(const char* utf8, int scale = 1) const;
    int drawText(int x, int y, const char* utf8, uint16_t color, int scale = 1);
    int drawTextClipped(int x, int y, const char* utf8, uint16_t color, int maxRight, int scale = 1);
    void drawCentered(int y, const char* utf8, uint16_t color, int scale = 1);
    std::vector<std::string> wrapText(const std::string& text, int maxWidthPx, int scale = 1) const;

    // ---- 交互 ----
    void handleKeys(uint8_t ev);
    void handleTitleKey(uint8_t ev);
    void handleMapKey(uint8_t ev);
    void handleMenuKey(uint8_t ev);
    void handleItemsKey(uint8_t ev);
    void handleCheatKey(uint8_t ev);
    void handleDialogKey(uint8_t ev);
    void handleChoiceKey(uint8_t ev);
    void handleVictoryKey(uint8_t ev);
    void startNewGame();
    void afterLoad();
    void openItemsList();
    void buildDialogPages(const mt::DialogRequest& req);
    void drawKeyHint(int x, int y, const char* key, const char* label);
};
