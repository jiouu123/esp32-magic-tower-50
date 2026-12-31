// 魔塔50层掌机 —— 应用层实现
#include "app.h"
#include "config.h"
#include "game_data.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

using namespace mt;

static constexpr int SW = LCD_WIDTH;
static constexpr int SH = LCD_HEIGHT;

// RGB565 颜色（返回字节交换后的值，与帧缓冲/精灵图的大端存储一致）
static constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    uint16_t c = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    return (uint16_t)((c >> 8) | (c << 8));
}

static constexpr uint16_t C_BG     = rgb565(10, 14, 22);
static constexpr uint16_t C_PANEL  = rgb565(18, 24, 36);
static constexpr uint16_t C_PANEL2 = rgb565(34, 46, 66);
static constexpr uint16_t C_BORDER = rgb565(190, 146, 74);
static constexpr uint16_t C_BORDER_DIM = rgb565(92, 74, 44);
static constexpr uint16_t C_TEXT   = rgb565(232, 236, 242);
static constexpr uint16_t C_DIM    = rgb565(150, 160, 176);
static constexpr uint16_t C_GOLD   = rgb565(255, 210, 102);
static constexpr uint16_t C_HP     = rgb565(255, 107, 107);
static constexpr uint16_t C_ATK    = rgb565(255, 169, 77);
static constexpr uint16_t C_DEF    = rgb565(116, 192, 252);
static constexpr uint16_t C_GREEN  = rgb565(105, 219, 124);
static constexpr uint16_t C_RED    = rgb565(255, 96, 96);
static constexpr uint16_t C_BLUE   = rgb565(116, 172, 252);
static constexpr uint16_t C_YELLOW = rgb565(255, 224, 102);

static const int MAP_X = 10;
static const int MAP_Y = 64;
static const int TILE = 20;

// ---------------------------------------------------------------------------
// 基础图元
// ---------------------------------------------------------------------------
static void putRect(uint16_t* fb, int x, int y, int w, int h, uint16_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SW) w = SW - x;
    if (y + h > SH) h = SH - y;
    if (w <= 0 || h <= 0) return;
    for (int yy = y; yy < y + h; ++yy) {
        uint16_t* row = fb + yy * SW + x;
        for (int xx = 0; xx < w; ++xx) row[xx] = c;
    }
}

void App::fillRect(int x, int y, int w, int h, uint16_t color) { putRect(fb_, x, y, w, h, color); }

void App::drawRect(int x, int y, int w, int h, uint16_t color) {
    fillRect(x, y, w, 1, color);
    fillRect(x, y + h - 1, w, 1, color);
    fillRect(x, y, 1, h, color);
    fillRect(x + w - 1, y, 1, h, color);
}

static void triRight(uint16_t* fb, int x, int y, uint16_t c) {
    for (int i = 0; i < 5; ++i) putRect(fb, x + i, y + i, 1, 9 - 2 * i, c);
}
static void triUp(uint16_t* fb, int x, int y, uint16_t c) {
    for (int i = 0; i < 5; ++i) putRect(fb, x + i, y + i, 9 - 2 * i, 1, c);
}
static void triDown(uint16_t* fb, int x, int y, uint16_t c) {
    for (int i = 0; i < 5; ++i) putRect(fb, x + i, y + 4 - i, 9 - 2 * i, 1, c);
}

void App::drawSprite(int spriteId, int x, int y) {
    if (spriteId <= 0 || spriteId >= (int)kSpriteCount) return;
    const SpriteInfo& s = kSpriteInfo[spriteId];
    int rowBytes = (s.w + 7) >> 3;
    for (int yy = 0; yy < s.h; ++yy) {
        int py = y + yy;
        if (py < 0 || py >= SH) continue;
        const uint8_t* mrow = kSpriteMask + s.maskOffset + yy * rowBytes;
        const uint16_t* prow = kSpritePixels + s.pixOffset + yy * s.w;
        uint16_t* dst = fb_ + py * SW;
        for (int xx = 0; xx < s.w; ++xx) {
            int px = x + xx;
            if (px < 0 || px >= SW) continue;
            if (mrow[xx >> 3] & (0x80 >> (xx & 7))) dst[px] = prow[xx];
        }
    }
}

void App::drawSpriteScaled(int spriteId, int x, int y, int scale) {
    if (spriteId <= 0 || spriteId >= (int)kSpriteCount) return;
    const SpriteInfo& s = kSpriteInfo[spriteId];
    int rowBytes = (s.w + 7) >> 3;
    for (int yy = 0; yy < s.h; ++yy) {
        const uint8_t* mrow = kSpriteMask + s.maskOffset + yy * rowBytes;
        const uint16_t* prow = kSpritePixels + s.pixOffset + yy * s.w;
        for (int xx = 0; xx < s.w; ++xx) {
            if (mrow[xx >> 3] & (0x80 >> (xx & 7))) {
                putRect(fb_, x + xx * scale, y + yy * scale, scale, scale, prow[xx]);
            }
        }
    }
}

// 5x7 数字/字母小字体（用于地图上的预计伤害）
static const uint8_t kTinyDigits[11][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, // 0
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, // 1
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, // 2
    {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}, // 3
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, // 4
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, // 5
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, // 6
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, // 7
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, // 8
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, // 9
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}, // X
};

void App::drawTinyText(int x, int y, const char* s, uint16_t color) {
    int cx = x;
    for (const char* p = s; *p; ++p) {
        int idx = -1;
        if (*p >= '0' && *p <= '9') idx = *p - '0';
        else if (*p == 'X' || *p == 'x') idx = 10;
        if (idx < 0) { cx += 4; continue; }
        for (int row = 0; row < 7; ++row) {
            uint8_t bits = kTinyDigits[idx][row];
            for (int col = 0; col < 5; ++col) {
                if (bits & (0x10 >> col)) {
                    int px = cx + col, py = y + row;
                    if (px >= 0 && px < SW && py >= 0 && py < SH) fb_[py * SW + px] = color;
                }
            }
        }
        cx += 6;
    }
}

// ---------------------------------------------------------------------------
// UTF-8 与字库
// ---------------------------------------------------------------------------
static uint16_t utf8Next(const char*& p) {
    uint8_t c = (uint8_t)*p;
    if (c == 0) return 0;
    if (c < 0x80) { p++; return c; }
    if ((c & 0xE0) == 0xC0) {
        uint8_t c1 = (uint8_t)p[1];
        if ((c1 & 0xC0) != 0x80) { p++; return '?'; }
        uint16_t cp = (uint16_t)(((c & 0x1F) << 6) | (c1 & 0x3F));
        p += 2;
        return cp;
    }
    if ((c & 0xF0) == 0xE0) {
        uint8_t c1 = (uint8_t)p[1], c2 = (uint8_t)p[2];
        if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80) { p++; return '?'; }
        uint16_t cp = (uint16_t)(((c & 0x0F) << 12) | ((c1 & 0x3F) << 6) | (c2 & 0x3F));
        p += 3;
        return cp;
    }
    if ((c & 0xF8) == 0xF0) {
        // 4 字节（超出 BMP，字库不含）跳过
        p += 4;
        return '?';
    }
    p++;
    return '?';
}

static const GlyphInfo* glyphFind(uint16_t cp) {
    int lo = 0, hi = (int)kGlyphCount - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        if (kGlyphs[mid].cp == cp) return &kGlyphs[mid];
        if (kGlyphs[mid].cp < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return nullptr;
}

static int cpWidth(uint16_t cp) { return cp < 0x80 ? 8 : 16; }

int App::textWidth(const char* utf8, int scale) const {
    const char* p = utf8;
    int w = 0;
    while (*p) {
        uint16_t cp = utf8Next(p);
        if (cp == 0) break;
        if (cp == '\n') break;
        w += cpWidth(cp) * scale;
    }
    return w;
}

int App::drawText(int x, int y, const char* utf8, uint16_t color, int scale) {
    const char* p = utf8;
    int cx = x;
    while (*p) {
        uint16_t cp = utf8Next(p);
        if (cp == 0) break;
        if (cp == '\n') break;
        if (cp == ' ') { cx += 8 * scale; continue; }
        const GlyphInfo* g = glyphFind(cp);
        if (!g) g = glyphFind('?');
        if (!g) { cx += 8 * scale; continue; }
        int w = g->width;
        for (int row = 0; row < 16; ++row) {
            uint16_t bits = kGlyphRows[g->offset + row];
            if (!bits) continue;
            for (int col = 0; col < w; ++col) {
                if (bits & (1u << (15 - col))) {
                    if (scale == 1) {
                        int px = cx + col, py = y + row;
                        if (px >= 0 && px < SW && py >= 0 && py < SH) fb_[py * SW + px] = color;
                    } else {
                        fillRect(cx + col * scale, y + row * scale, scale, scale, color);
                    }
                }
            }
        }
        cx += w * scale;
    }
    return cx;
}

int App::drawTextClipped(int x, int y, const char* utf8, uint16_t color, int maxRight, int scale) {
    const char* p = utf8;
    int cx = x;
    while (*p) {
        const char* save = p;
        uint16_t cp = utf8Next(p);
        if (cp == 0) break;
        if (cp == '\n') break;
        int cw = (cp == ' ') ? 8 * scale : cpWidth(cp) * scale;
        if (cx + cw > maxRight) break;
        p = save;
        // 绘制单个字符
        cp = utf8Next(p);
        if (cp == ' ') { cx += 8 * scale; continue; }
        const GlyphInfo* g = glyphFind(cp);
        if (!g) g = glyphFind('?');
        if (!g) { cx += 8 * scale; continue; }
        int w = g->width;
        for (int row = 0; row < 16; ++row) {
            uint16_t bits = kGlyphRows[g->offset + row];
            if (!bits) continue;
            for (int col = 0; col < w; ++col) {
                if (bits & (1u << (15 - col))) {
                    if (scale == 1) {
                        int px = cx + col, py = y + row;
                        if (px >= 0 && px < SW && py >= 0 && py < SH) fb_[py * SW + px] = color;
                    } else {
                        fillRect(cx + col * scale, y + row * scale, scale, scale, color);
                    }
                }
            }
        }
        cx += w * scale;
    }
    return cx;
}

void App::drawCentered(int y, const char* utf8, uint16_t color, int scale) {
    int w = textWidth(utf8, scale);
    int x = (SW - w) / 2;
    if (x < 0) x = 0;
    drawText(x, y, utf8, color, scale);
}

static void appendUtf8(std::string& out, uint16_t cp) {
    if (cp < 0x80) {
        out.push_back((char)cp);
    } else if (cp < 0x800) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

std::vector<std::string> App::wrapText(const std::string& text, int maxWidthPx, int scale) const {
    std::vector<std::string> lines;
    std::string cur;
    int curW = 0;
    const char* p = text.c_str();
    while (*p) {
        const char* save = p;
        uint16_t cp = utf8Next(p);
        if (cp == 0) break;
        if (cp == '\n') {
            lines.push_back(cur);
            cur.clear();
            curW = 0;
            continue;
        }
        int cw = cpWidth(cp) * scale;
        if (curW + cw > maxWidthPx && !cur.empty()) {
            lines.push_back(cur);
            cur.clear();
            curW = 0;
        }
        if (cur.empty() && cp == ' ' && lines.empty() && text.size() > 1) {
            // 保留行首缩进也没关系；跳过连续空格
        }
        cur.append(save, (size_t)(p - save));
        curW += cw;
    }
    if (!cur.empty() || lines.empty()) lines.push_back(cur);
    return lines;
}

// ---------------------------------------------------------------------------
// 构造 / 初始化 / 主循环
// ---------------------------------------------------------------------------
App::App() : core_(nullptr) {}

bool App::begin() {
    Serial.begin(115200);
    delay(50);
    // 帧缓冲放在内部 DMA 内存（240*320*2 = 153600 字节）
    size_t fbBytes = (size_t)SW * SH * 2;
    fb_ = (uint16_t*)heap_caps_malloc(fbBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!fb_) fb_ = (uint16_t*)heap_caps_malloc(fbBytes, MALLOC_CAP_8BIT);
    if (!fb_) {
        Serial.println("ERROR: framebuffer alloc failed");
        return false;
    }
    memset(fb_, 0, fbBytes);

    if (!LittleFS.begin(true)) Serial.println("WARN: LittleFS mount failed");

    if (!display_.begin(fb_)) {
        Serial.println("ERROR: ST7789 init failed");
        return false;
    }
    input_.begin();
    core_.setHost(this);
    core_.resetGame();
    core_.setHost(this);
    screen_ = Screen::TITLE;
    modal_ = Modal::NONE;
    dirty_ = true;
    render();
    display_.flush();
    dirty_ = false;
    lastAnimMs_ = millis();
    Serial.printf("Magic Tower 50F ready. free heap=%u psram=%u\n",
                  (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
    return true;
}

void App::loop() {
    unsigned long now = millis();
    uint8_t ev = input_.poll(now);
    if (ev) handleKeys(ev);
    if (now - lastAnimMs_ >= 350) {
        lastAnimMs_ = now;
        animFrame_ ^= 1;
        if (screen_ == Screen::MAP || screen_ == Screen::TITLE) dirty_ = true;
    }
    if (noticeActive_ && (now - noticeMs_) > 4000) {
        noticeActive_ = false;
        dirty_ = true;
    }
    if (dirty_) {
        dirty_ = false;
        render();
        display_.flush();
    }
}

// ---------------------------------------------------------------------------
// GameHost 回调
// ---------------------------------------------------------------------------
void App::onStateChanged() { dirty_ = true; }

void App::setNotice(const std::string& s) {
    notice_ = s;
    noticeMs_ = millis();
    noticeActive_ = true;
    dirty_ = true;
}

void App::onNotice(const char* text) { setNotice(text ? text : ""); }

void App::buildDialogPages(const mt::DialogRequest& req) {
    std::vector<std::string> all;
    for (const std::string& line : req.lines) {
        if (line.find('\n') != std::string::npos) {
            // 行内换行
            size_t start = 0;
            while (start <= line.size()) {
                size_t pos = line.find('\n', start);
                std::string sub = (pos == std::string::npos) ? line.substr(start) : line.substr(start, pos - start);
                std::vector<std::string> ws = wrapText(sub, 212, 1);
                for (auto& w : ws) all.push_back(w);
                if (pos == std::string::npos) break;
                start = pos + 1;
            }
        } else {
            std::vector<std::string> ws = wrapText(line, 212, 1);
            for (auto& w : ws) all.push_back(w);
        }
    }
    if (all.empty()) all.push_back("……");
    dlgPages_.clear();
    std::vector<std::string> page;
    for (size_t i = 0; i < all.size(); ++i) {
        page.push_back(all[i]);
        if (page.size() == 8 || i + 1 == all.size()) {
            dlgPages_.push_back(page);
            page.clear();
        }
    }
}

void App::onDialog(const mt::DialogRequest& req) {
    buildDialogPages(req);
    dlgPage_ = 0;
    if (screen_ == Screen::MENU || screen_ == Screen::ITEMS) screen_ = Screen::MAP;
    modal_ = Modal::DIALOG;
    dirty_ = true;
}

void App::onChoice(const mt::ChoiceRequest& req) {
    choice_ = req;
    choiceSel_ = 0;
    choiceScroll_ = 0;
    if (screen_ == Screen::MENU || screen_ == Screen::ITEMS) screen_ = Screen::MAP;
    modal_ = Modal::CHOICE;
    dirty_ = true;
}

void App::onVictory(const mt::VictorySummary& summary) {
    victory_ = summary;
    hasVictory_ = true;
    modal_ = Modal::VICTORY;
    dirty_ = true;
}

int64_t App::nowSeconds() { return (int64_t)(millis() / 1000); }

// ---------------------------------------------------------------------------
// LittleFS 存档
// ---------------------------------------------------------------------------
bool App::storageExists() {
    return LittleFS.exists(SAVE_FILE) || LittleFS.exists(SAVE_TMP) || LittleFS.exists(SAVE_BAK);
}

bool App::storageRead(std::vector<uint8_t>& out) {
    out.clear();
    const char* paths[3] = {SAVE_FILE, SAVE_TMP, SAVE_BAK};
    for (int i = 0; i < 3; ++i) {
        if (!LittleFS.exists(paths[i])) continue;
        File f = LittleFS.open(paths[i], "r");
        if (!f) continue;
        size_t sz = f.size();
        if (sz < 20 || sz > 700000) { f.close(); continue; }
        out.resize(sz);
        size_t rd = f.read(out.data(), sz);
        f.close();
        // 校验 CRC 后才接受，主档损坏时继续尝试 .tmp / .bak
        if (rd == sz && GameCore::isValidSaveData(out.data(), out.size())) return true;
        out.clear();
    }
    return false;
}

bool App::storageWrite(const uint8_t* data, size_t len) {
    // 1) 写临时文件
    File f = LittleFS.open(SAVE_TMP, "w");
    if (!f) return false;
    size_t wr = f.write(data, len);
    f.close();
    if (wr != len) { LittleFS.remove(SAVE_TMP); return false; }
    // 2) 回读校验（分块比较，避免再分配一份完整存档）
    File v = LittleFS.open(SAVE_TMP, "r");
    if (!v) { LittleFS.remove(SAVE_TMP); return false; }
    size_t sz = v.size();
    bool ok = (sz == len);
    if (ok) {
        uint8_t chunk[256];
        size_t off = 0;
        while (off < len) {
            size_t want = len - off;
            if (want > sizeof(chunk)) want = sizeof(chunk);
            size_t rd = v.read(chunk, want);
            if (rd != want || memcmp(chunk, data + off, want) != 0) { ok = false; break; }
            off += want;
        }
    }
    v.close();
    if (!ok) { LittleFS.remove(SAVE_TMP); return false; }
    // 3) 旧存档备份 → 新存档替换
    if (LittleFS.exists(SAVE_BAK)) LittleFS.remove(SAVE_BAK);
    bool hadOld = LittleFS.exists(SAVE_FILE);
    if (hadOld && !LittleFS.rename(SAVE_FILE, SAVE_BAK)) { LittleFS.remove(SAVE_TMP); return false; }
    if (!LittleFS.rename(SAVE_TMP, SAVE_FILE)) {
        if (hadOld) LittleFS.rename(SAVE_BAK, SAVE_FILE);
        LittleFS.remove(SAVE_TMP);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// 交互
// ---------------------------------------------------------------------------
void App::startNewGame() {
    core_.resetGame();
    screen_ = Screen::MAP;
    modal_ = Modal::NONE;
    hasVictory_ = false;
    noticeActive_ = false;
    dirty_ = true;
}

void App::afterLoad() {
    screen_ = Screen::MAP;
    modal_ = Modal::NONE;
    if (core_.gameWon()) {
        VictorySummary s;
        s.floor = core_.hero().floor;
        s.hp = core_.hero().hp;
        s.attack = core_.hero().attack;
        s.defence = core_.hero().defence;
        s.gold = core_.hero().gold;
        s.defeated = core_.defeatedMonsters();
        s.steps = core_.stepsTaken();
        s.seconds = (long long)core_.elapsedSeconds();
        victory_ = s;
        hasVictory_ = true;
        modal_ = Modal::VICTORY;
    }
    dirty_ = true;
}

void App::openItemsList() {
    itemIds_.clear();
    for (int id = 18; id <= 32; ++id) {
        if (core_.itemCount(id) > 0) itemIds_.push_back(id);
    }
    itemSel_ = 0;
    itemScroll_ = 0;
    screen_ = Screen::ITEMS;
    dirty_ = true;
}

static int choiceRows(int n) { return n > 6 ? 6 : n; }

void App::handleTitleKey(uint8_t ev) {
    if (ev & (1u << BTN_A)) {
        if (storageExists()) {
            if (core_.loadGame()) {
                afterLoad();
            } else {
                // 主档/临时档/备份档都无法通过校验：清掉损坏文件，避免下次启动仍提示“继续游戏”
                LittleFS.remove(SAVE_FILE);
                LittleFS.remove(SAVE_TMP);
                LittleFS.remove(SAVE_BAK);
                startNewGame();
            }
        } else {
            startNewGame();
        }
    } else if (ev & (1u << BTN_B)) {
        startNewGame();
    }
}

void App::handleMapKey(uint8_t ev) {
    if (ev & ((1u << BTN_B) | (1u << BTN_MENU))) {
        screen_ = Screen::MENU;
        menuSel_ = 0;
        dirty_ = true;
        return;
    }
    if (ev & (1u << BTN_UP)) core_.move(0);
    else if (ev & (1u << BTN_RIGHT)) core_.move(1);
    else if (ev & (1u << BTN_DOWN)) core_.move(2);
    else if (ev & (1u << BTN_LEFT)) core_.move(3);
    dirty_ = true;
}

void App::handleMenuKey(uint8_t ev) {
    const int MENU_COUNT = 7;
    if (ev & (1u << BTN_B)) { screen_ = Screen::MAP; dirty_ = true; return; }
    if (ev & (1u << BTN_UP)) { menuSel_ = (menuSel_ + MENU_COUNT - 1) % MENU_COUNT; dirty_ = true; return; }
    if (ev & (1u << BTN_DOWN)) { menuSel_ = (menuSel_ + 1) % MENU_COUNT; dirty_ = true; return; }
    if (ev & (1u << BTN_A)) {
        switch (menuSel_) {
            case 0: openItemsList(); break;
            case 1:
                if (core_.itemCount(18) > 0) core_.useProp(18);
                else setNotice("尚未获得该道具");
                break;
            case 2:
                core_.saveGame();
                screen_ = Screen::MAP;
                dirty_ = true;
                break;
            case 3:
                if (core_.loadGame()) afterLoad();
                else { screen_ = Screen::MAP; dirty_ = true; }
                break;
            case 4:
                showDamage_ = !showDamage_;
                dirty_ = true;
                break;
            case 5:
                cheatSel_ = 0;
                screen_ = Screen::CHEAT;
                dirty_ = true;
                break;
            default:
                screen_ = Screen::MAP;
                dirty_ = true;
                break;
        }
    }
}

void App::handleCheatKey(uint8_t ev) {
    const int CHEAT_COUNT = 8;
    if (ev & (1u << BTN_B)) { screen_ = Screen::MENU; menuSel_ = 5; dirty_ = true; return; }
    if (ev & (1u << BTN_UP)) { cheatSel_ = (cheatSel_ + CHEAT_COUNT - 1) % CHEAT_COUNT; dirty_ = true; return; }
    if (ev & (1u << BTN_DOWN)) { cheatSel_ = (cheatSel_ + 1) % CHEAT_COUNT; dirty_ = true; return; }
    if (ev & (1u << BTN_A)) {
        Hero& h = core_.debugHero();
        switch (cheatSel_) {
            case 0: h.items[1] = (h.items[1] + 5 > 255) ? 255 : (uint8_t)(h.items[1] + 5); break;
            case 1: h.items[2] = (h.items[2] + 5 > 255) ? 255 : (uint8_t)(h.items[2] + 5); break;
            case 2: h.items[3] = (h.items[3] + 5 > 255) ? 255 : (uint8_t)(h.items[3] + 5); break;
            case 3: h.hp += 1000; break;
            case 4: h.attack += 10; break;
            case 5: h.defence += 10; break;
            case 6: h.gold += 100; break;
            default: screen_ = Screen::MENU; menuSel_ = 5; break;
        }
        dirty_ = true;
    }
}

void App::handleItemsKey(uint8_t ev) {
    const int VISIBLE = 10;
    if (ev & (1u << BTN_B)) { screen_ = Screen::MENU; menuSel_ = 0; dirty_ = true; return; }
    int n = (int)itemIds_.size();
    if (n <= 0) return;
    if (ev & (1u << BTN_UP)) {
        itemSel_ = (itemSel_ + n - 1) % n;
    } else if (ev & (1u << BTN_DOWN)) {
        itemSel_ = (itemSel_ + 1) % n;
    } else if (ev & (1u << BTN_A)) {
        int id = itemIds_[itemSel_];
        screen_ = Screen::MAP;
        core_.useProp(id);
        dirty_ = true;
        return;
    }
    if (itemSel_ < itemScroll_) itemScroll_ = itemSel_;
    if (itemSel_ >= itemScroll_ + VISIBLE) itemScroll_ = itemSel_ - VISIBLE + 1;
    if (itemScroll_ > n - VISIBLE) itemScroll_ = n - VISIBLE;
    if (itemScroll_ < 0) itemScroll_ = 0;
    dirty_ = true;
}

void App::handleDialogKey(uint8_t ev) {
    bool confirm = (ev & ((1u << BTN_A) | (1u << BTN_B) | (1u << BTN_MENU))) != 0;
    if (!confirm) { dirty_ = true; return; }
    dlgPage_++;
    if (dlgPage_ >= (int)dlgPages_.size()) {
        modal_ = Modal::NONE;
        core_.acknowledgeDialog();
    }
    dirty_ = true;
}

void App::handleChoiceKey(uint8_t ev) {
    int n = (int)choice_.options.size();
    if (n <= 0) { modal_ = Modal::NONE; dirty_ = true; return; }
    int rows = choiceRows(n);
    if (ev & (1u << BTN_UP)) {
        choiceSel_ = (choiceSel_ + n - 1) % n;
    } else if (ev & (1u << BTN_DOWN)) {
        choiceSel_ = (choiceSel_ + 1) % n;
    } else if (ev & (1u << BTN_B)) {
        modal_ = Modal::NONE;
        core_.resolveChoice(n - 1); // 拒绝/离开/取消（各选项最后一个）
        dirty_ = true;
        return;
    } else if (ev & (1u << BTN_A)) {
        int sel = choiceSel_;
        modal_ = Modal::NONE;
        core_.resolveChoice(sel);
        dirty_ = true;
        return;
    }
    if (choiceSel_ < choiceScroll_) choiceScroll_ = choiceSel_;
    if (choiceSel_ >= choiceScroll_ + rows) choiceScroll_ = choiceSel_ - rows + 1;
    if (choiceScroll_ > n - rows) choiceScroll_ = n - rows;
    if (choiceScroll_ < 0) choiceScroll_ = 0;
    dirty_ = true;
}

void App::handleVictoryKey(uint8_t ev) {
    if (!(ev & ((1u << BTN_A) | (1u << BTN_B) | (1u << BTN_MENU)))) return;
    hasVictory_ = false;
    modal_ = Modal::NONE;
    LittleFS.remove(SAVE_FILE);
    LittleFS.remove(SAVE_TMP);
    LittleFS.remove(SAVE_BAK);
    core_.resetGame();
    screen_ = Screen::TITLE;
    dirty_ = true;
}

void App::handleKeys(uint8_t ev) {
    switch (modal_) {
        case Modal::VICTORY: handleVictoryKey(ev); return;
        case Modal::DIALOG: handleDialogKey(ev); return;
        case Modal::CHOICE: handleChoiceKey(ev); return;
        case Modal::NONE: break;
    }
    switch (screen_) {
        case Screen::TITLE: handleTitleKey(ev); break;
        case Screen::MAP: handleMapKey(ev); break;
        case Screen::MENU: handleMenuKey(ev); break;
        case Screen::ITEMS: handleItemsKey(ev); break;
        case Screen::CHEAT: handleCheatKey(ev); break;
    }
}

// ---------------------------------------------------------------------------
// 渲染
// ---------------------------------------------------------------------------
void App::render() {
    if (modal_ == Modal::VICTORY) {
        drawVictoryScreen();
        return;
    }
    if (modal_ == Modal::DIALOG || modal_ == Modal::CHOICE) {
        drawMapScreen();
        if (modal_ == Modal::DIALOG) drawDialogOverlay();
        else drawChoiceOverlay();
        return;
    }
    switch (screen_) {
        case Screen::TITLE: drawTitle(); break;
        case Screen::MAP: drawMapScreen(); break;
        case Screen::MENU:
            drawMapScreen();
            drawMenuOverlay();
            break;
        case Screen::ITEMS: drawItemsScreen(); break;
        case Screen::CHEAT: drawCheatScreen(); break;
    }
}

void App::drawTitle() {
    fillRect(0, 0, SW, SH, C_BG);
    drawRect(4, 4, SW - 8, SH - 8, C_BORDER_DIM);
    drawRect(7, 7, SW - 14, SH - 14, C_BG);
    // 装饰：顶部与底部细线
    fillRect(30, 52, 180, 1, C_BORDER_DIM);
    fillRect(30, 132, 180, 1, C_BORDER_DIM);
    // 大标题
    drawCentered(66, "魔塔50层", C_GOLD, 2);
    drawCentered(114, "经典50层魔塔 · 掌机版", C_DIM, 1);
    // 勇者与魔王对视
    drawSpriteScaled(kPlayerSprites[2][0], 78, 150, 2);
    drawSpriteScaled(kMonsterSprite0[132], 118, 150, 2);
    drawCentered(204, "ESP32-S3 · ST7789 240x320", C_DIM, 1);

    if (storageExists()) {
        // 有存档：A 继续（读档），B 新游戏
        static char aLine[16] = "A 继续游戏";
        drawCentered(244, aLine, C_GOLD, 1);
        drawCentered(268, "B 新游戏", C_DIM, 1);
    } else {
        drawCentered(254, "A 开始游戏", C_GOLD, 1);
    }
    if (noticeActive_) {
        drawCentered(284, notice_.c_str(), C_TEXT, 1);
    } else {
        drawCentered(296, "方向键移动  B 菜单", C_DIM, 1);
    }
}

void App::drawStatusBar() {
    fillRect(0, 0, SW, 62, C_PANEL);
    fillRect(0, 60, SW, 1, C_BORDER_DIM);
    fillRect(0, 61, SW, 1, C_BG);

    char buf[64];
    // 第一行：楼层 + 步数
    snprintf(buf, sizeof(buf), "第 %d 层", (int)core_.floorLevel());
    drawText(4, 3, buf, C_GOLD);
    snprintf(buf, sizeof(buf), "步数 %d", (int)core_.stepsTaken());
    int w = textWidth(buf);
    drawText(SW - 4 - w, 3, buf, C_DIM);

    // 第二行：生命 / 攻击 / 防御
    snprintf(buf, sizeof(buf), "生命 %d", (int)core_.hero().hp);
    drawText(4, 21, buf, C_HP);
    snprintf(buf, sizeof(buf), "攻击 %d", (int)core_.hero().attack);
    drawText(86, 21, buf, C_ATK);
    snprintf(buf, sizeof(buf), "防御 %d", (int)core_.hero().defence);
    drawText(166, 21, buf, C_DEF);

    // 第三行：金币 + 三色钥匙
    snprintf(buf, sizeof(buf), "金币 %d", (int)core_.hero().gold);
    drawText(4, 39, buf, C_GOLD);
    snprintf(buf, sizeof(buf), "黄 %d", (int)core_.itemCount(1));
    drawText(88, 39, buf, C_YELLOW);
    snprintf(buf, sizeof(buf), "蓝 %d", (int)core_.itemCount(2));
    drawText(134, 39, buf, C_BLUE);
    snprintf(buf, sizeof(buf), "红 %d", (int)core_.itemCount(3));
    drawText(180, 39, buf, C_RED);
}

void App::drawMap() {
    const FloorState& st = core_.state(core_.floorLevel());
    fillRect(MAP_X, MAP_Y, MAP_W * TILE, MAP_H * TILE, C_BG);
    // 地板
    int floorSpr = kFixedSprites[SK_FLOOR];
    for (int y = 0; y < MAP_H; ++y)
        for (int x = 0; x < MAP_W; ++x)
            drawSprite(floorSpr, MAP_X + x * TILE, MAP_Y + y * TILE);

    for (int layer = 0; layer < LAYER_COUNT; ++layer) {
        if (layer == L_EVENT || layer == L_BUILDING) continue;
        for (int i = 0; i < CELL_COUNT; ++i) {
            const Cell& c = st.cells[layer][i];
            if (c.id == 0 || (c.flags & F_HIDDEN)) continue;
            int x = i % MAP_W, y = i / MAP_W;
            int px = MAP_X + x * TILE, py = MAP_Y + y * TILE;
            switch (layer) {
                case L_WALL: {
                    // door1006_1..3 是墙门打开动画帧，不是静态墙体变体；所有墙统一使用完整墙面帧 door1006_0
                    drawSprite(kFixedSprites[SK_WALL0], px, py);
                    break;
                }
                case L_LAVA: {
                    int sid = (c.x3 == 1) ? (SK_STAR0 + animFrame_) : (SK_FIRE0 + animFrame_);
                    drawSprite(kFixedSprites[sid], px, py);
                    break;
                }
                case L_DOOR: {
                    int sid = (c.id < 1007) ? kDoorSprite0[c.id] : 0;
                    drawSprite(sid, px, py);
                    break;
                }
                case L_STAIR: {
                    drawSprite(kFixedSprites[c.id == 1 ? SK_STAIR_UP : SK_STAIR_DOWN], px, py);
                    break;
                }
                case L_PROP: {
                    if (c.id < 33) drawSprite(kPropSprite[c.id], px, py);
                    break;
                }
                case L_MONSTER: {
                    if (c.id >= 134) break;
                    if (c.flags & F_BIG) {
                        // 3x3 大型怪物：锚点在底行中点
                        int sid = animFrame_ ? kMonsterSprite1[c.id] : kMonsterSprite0[c.id];
                        drawSprite(sid, MAP_X + (x - 1) * TILE, MAP_Y + (y - 2) * TILE);
                    } else {
                        int sid = animFrame_ ? kMonsterSprite1[c.id] : kMonsterSprite0[c.id];
                        drawSprite(sid, px, py);
                        if (showDamage_) {
                            int dmg = core_.predictedDamageCell(c);
                            char nb[12];
                            if (dmg < 0) strcpy(nb, "X");
                            else snprintf(nb, sizeof(nb), "%d", dmg);
                            int len = (int)strlen(nb);
                            int tw = len * 6 - 1;
                            int bx = px + TILE - tw - 3;
                            int by = py + TILE - 9;
                            fillRect(bx - 1, by - 1, tw + 3, 9, rgb565(8, 10, 14));
                            drawTinyText(bx, by, nb, C_GOLD);
                        }
                    }
                    break;
                }
                case L_NPC: {
                    if (c.id >= 40) break;
                    int sid = animFrame_ ? kNpcSprite1[c.id] : kNpcSprite0[c.id];
                    drawSprite(sid, px, py);
                    break;
                }
                default:
                    break;
            }
        }
    }
    // 商店：三格宫殿最后绘制，左右装饰覆盖两侧的墙体格
    for (int i = 0; i < CELL_COUNT; ++i) {
        const Cell& c = st.cells[L_BUILDING][i];
        if (c.id == 0 || (c.flags & F_HIDDEN)) continue;
        int x = i % MAP_W, y = i / MAP_W;
        int px = MAP_X + x * TILE, py = MAP_Y + y * TILE;
        if (x > 0 && x < MAP_W - 1) {
            drawSprite(kFixedSprites[SK_PB_L], px - TILE, py);
            drawSprite(kFixedSprites[animFrame_ ? SK_PB_M1 : SK_PB_M0], px, py);
            drawSprite(kFixedSprites[SK_PB_R], px + TILE, py);
        } else {
            drawSprite(kFixedSprites[animFrame_ ? SK_PB_M1 : SK_PB_M0], px, py);
        }
    }

    // 主角
    int hi = core_.heroIndex();
    int hx = hi % MAP_W, hy = hi / MAP_W;
    int dir = core_.hero().direction;
    if (dir < 0 || dir > 3) dir = 2;
    int frame = 1 + animFrame_; // 1 或 2
    drawSprite(kPlayerSprites[dir][frame], MAP_X + hx * TILE, MAP_Y + hy * TILE);

    // 金色边框
    drawRect(MAP_X - 1, MAP_Y - 1, MAP_W * TILE + 2, MAP_H * TILE + 2, C_BORDER);
}

void App::drawBottomBar() {
    fillRect(0, 286, SW, SH - 286, C_PANEL);
    fillRect(0, 286, SW, 1, C_BORDER_DIM);
    if (noticeActive_ && !notice_.empty()) {
        std::vector<std::string> ls = wrapText(notice_, 232, 1);
        for (size_t i = 0; i < ls.size() && i < 2; ++i) {
            drawTextClipped(4, 288 + (int)i * 17, ls[i].c_str(), C_TEXT, 236, 1);
        }
    } else {
        drawText(4, 297, "方向键移动  B 菜单", C_DIM);
    }
}

void App::drawMapScreen() {
    fillRect(0, 0, SW, SH, C_BG);
    drawStatusBar();
    drawMap();
    drawBottomBar();
}

void App::drawDialogOverlay() {
    // 对话框覆盖在地图下半部
    int x0 = 4, y0 = 146, w = SW - 8, h = 170;
    fillRect(x0, y0, w, h, C_PANEL);
    drawRect(x0, y0, w, h, C_BORDER);
    drawRect(x0 + 2, y0 + 2, w - 4, h - 4, C_PANEL);
    fillRect(x0 + 1, y0 + 1, w - 2, 1, C_BORDER_DIM);
    if (dlgPage_ >= 0 && dlgPage_ < (int)dlgPages_.size()) {
        const auto& lines = dlgPages_[dlgPage_];
        for (size_t i = 0; i < lines.size(); ++i) {
            drawText(x0 + 8, y0 + 8 + (int)i * 17, lines[i].c_str(), C_TEXT);
        }
    }
    // 底部提示行
    char pageInfo[24];
    snprintf(pageInfo, sizeof(pageInfo), "%d/%d", dlgPage_ + 1, (int)dlgPages_.size());
    drawText(x0 + 8, y0 + h - 22, pageInfo, C_DIM);
    const char* hint = (dlgPage_ + 1 >= (int)dlgPages_.size()) ? "A 关闭" : "A 继续";
    int hw = textWidth(hint);
    drawText(x0 + w - 8 - hw, y0 + h - 22, hint, C_GOLD);
}

void App::drawChoiceOverlay() {
    std::vector<std::string> bodyLines = wrapText(choice_.body, 196, 1);
    int n = (int)choice_.options.size();
    int rows = choiceRows(n);
    int w = 224, x0 = (SW - w) / 2;
    int titleH = 22;
    int bodyH = (int)bodyLines.size() * 16;
    int optH = rows * 18;
    int h = 8 + titleH + bodyH + 4 + 3 + 4 + optH + 4 + 18 + 4;
    int y0 = (SH - h) / 2;
    if (y0 < 4) y0 = 4;
    fillRect(x0, y0, w, h, C_PANEL);
    drawRect(x0, y0, w, h, C_BORDER);
    drawRect(x0 + 2, y0 + 2, w - 4, h - 4, C_PANEL);
    // 标题
    drawTextClipped(x0 + 10, y0 + 6, choice_.title.c_str(), C_GOLD, x0 + w - 10, 1);
    // 正文
    int yb = y0 + 8 + titleH;
    for (size_t i = 0; i < bodyLines.size(); ++i) {
        drawTextClipped(x0 + 10, yb + (int)i * 16, bodyLines[i].c_str(), C_TEXT, x0 + w - 10, 1);
    }
    int ySep = yb + bodyH + 3;
    fillRect(x0 + 8, ySep, w - 16, 1, C_BORDER_DIM);
    // 选项
    int yOpt = ySep + 5;
    for (int r = 0; r < rows; ++r) {
        int idx = choiceScroll_ + r;
        if (idx >= n) break;
        int yy = yOpt + r * 18;
        if (idx == choiceSel_) {
            fillRect(x0 + 5, yy - 1, w - 10, 18, C_PANEL2);
            triRight(fb_, x0 + 11, yy + 4, C_GOLD);
        }
        drawTextClipped(x0 + 24, yy, choice_.options[idx].c_str(), idx == choiceSel_ ? C_GOLD : C_TEXT, x0 + w - 14, 1);
    }
    // 滚动指示
    if (choiceScroll_ > 0) triUp(fb_, x0 + w - 18, yOpt, C_DIM);
    if (choiceScroll_ + rows < n) triDown(fb_, x0 + w - 18, yOpt + optH - 8, C_DIM);
    // 底部提示
    int yHint = yOpt + optH + 4;
    drawText(x0 + 10, yHint, "A 确认", C_GOLD);
    const char* cancel = "B 取消";
    int cw = textWidth(cancel);
    drawText(x0 + w - 10 - cw, yHint, cancel, C_DIM);
}

void App::drawMenuOverlay() {
    static const char* kMenuNames[7] = {"道具", "怪物手册", "存档", "读档", "显示伤害", "调试", "返回"};
    int w = 168, x0 = (SW - w) / 2;
    int rowH = 24, rows = 7;
    int h = 34 + rows * rowH + 28;
    int y0 = (SH - h) / 2 + 12;
    fillRect(x0, y0, w, h, C_PANEL);
    drawRect(x0, y0, w, h, C_BORDER);
    drawRect(x0 + 2, y0 + 2, w - 4, h - 4, C_PANEL);
    drawCentered(y0 + 8, "菜  单", C_GOLD, 1);
    fillRect(x0 + 12, y0 + 28, w - 24, 1, C_BORDER_DIM);
    for (int i = 0; i < rows; ++i) {
        int yy = y0 + 34 + i * rowH;
        if (i == menuSel_) {
            fillRect(x0 + 6, yy - 2, w - 12, 22, C_PANEL2);
            triRight(fb_, x0 + 14, yy + 4, C_GOLD);
        }
        const char* label = kMenuNames[i];
        char buf[32];
        if (i == 4) {
            snprintf(buf, sizeof(buf), "显示伤害:%s", showDamage_ ? "开" : "关");
            label = buf;
        }
        drawText(x0 + 28, yy, label, i == menuSel_ ? C_GOLD : C_TEXT);
    }
    int yHint = y0 + h - 24;
    drawText(x0 + 12, yHint, "A 确认", C_GOLD);
    const char* back = "B 返回";
    drawText(x0 + w - 12 - textWidth(back), yHint, back, C_DIM);
}

void App::drawItemsScreen() {
    fillRect(0, 0, SW, SH, C_BG);
    drawText(8, 6, "道具列表", C_GOLD);
    fillRect(4, 26, SW - 8, 1, C_BORDER_DIM);

    int n = (int)itemIds_.size();
    if (n == 0) {
        drawCentered(110, "尚未获得任何道具", C_DIM, 1);
    } else {
        const int VISIBLE = 10;
        for (int r = 0; r < VISIBLE; ++r) {
            int idx = itemScroll_ + r;
            if (idx >= n) break;
            int id = itemIds_[idx];
            int yy = 32 + r * 20;
            if (idx == itemSel_) {
                fillRect(4, yy - 1, SW - 8, 19, C_PANEL2);
                triRight(fb_, 9, yy + 4, C_GOLD);
            }
            const char* name = (id >= 0 && id <= MAX_ITEM_ID) ? kProps[id].name : "?";
            drawText(20, yy, name, idx == itemSel_ ? C_GOLD : C_TEXT);
            char cnt[16];
            snprintf(cnt, sizeof(cnt), "x%d", core_.itemCount(id));
            int cw = textWidth(cnt);
            drawText(SW - 10 - cw, yy, cnt, C_DIM);
        }
        if (itemScroll_ > 0) triUp(fb_, SW - 16, 30, C_DIM);
        if (itemScroll_ + VISIBLE < n) triDown(fb_, SW - 16, 32 + VISIBLE * 20 - 10, C_DIM);
    }
    // 描述框
    fillRect(4, 252, SW - 8, 34, C_PANEL);
    drawRect(4, 252, SW - 8, 34, C_BORDER_DIM);
    if (n > 0 && itemSel_ < n) {
        int id = itemIds_[itemSel_];
        const char* desc = (id >= 0 && id <= MAX_ITEM_ID) ? kProps[id].desc : "";
        std::vector<std::string> ls = wrapText(desc, 222, 1);
        for (size_t i = 0; i < ls.size() && i < 2; ++i) {
            drawTextClipped(8, 255 + (int)i * 16, ls[i].c_str(), C_TEXT, 234, 1);
        }
    }
    // 底部提示
    drawText(6, 298, "A 使用", C_GOLD);
    const char* back = "B 返回";
    drawText(SW - 6 - textWidth(back), 298, back, C_GOLD);
}

void App::drawCheatScreen() {
    fillRect(0, 0, SW, SH, C_BG);
    drawText(8, 6, "调试菜单", C_GOLD);
    fillRect(4, 26, SW - 8, 1, C_BORDER_DIM);

    const Hero& h = core_.hero();
    char buf[64];
    snprintf(buf, sizeof(buf), "生命 %d  攻击 %d", (int)h.hp, (int)h.attack);
    drawText(6, 31, buf, C_TEXT);
    snprintf(buf, sizeof(buf), "防御 %d  金币 %d", (int)h.defence, (int)h.gold);
    drawText(6, 48, buf, C_TEXT);
    snprintf(buf, sizeof(buf), "黄 %d  蓝 %d  红 %d", (int)core_.itemCount(1),
             (int)core_.itemCount(2), (int)core_.itemCount(3));
    drawText(6, 65, buf, C_TEXT);
    fillRect(4, 83, SW - 8, 1, C_BORDER_DIM);

    static const char* kCheatNames[8] = {
        "黄钥匙 +5", "蓝钥匙 +5", "红钥匙 +5", "生命 +1000",
        "攻击 +10", "防御 +10", "金币 +100", "返回"
    };
    for (int i = 0; i < 8; ++i) {
        int yy = 90 + i * 24;
        if (i == cheatSel_) {
            fillRect(4, yy - 2, SW - 8, 22, C_PANEL2);
            triRight(fb_, 9, yy + 4, C_GOLD);
        }
        drawText(22, yy, kCheatNames[i], i == cheatSel_ ? C_GOLD : C_TEXT);
    }
    drawText(6, 298, "A 执行", C_GOLD);
    const char* back = "B 返回";
    drawText(SW - 6 - textWidth(back), 298, back, C_GOLD);
}

void App::drawVictoryScreen() {
    fillRect(0, 0, SW, SH, C_BG);
    drawRect(4, 4, SW - 8, SH - 8, C_BORDER);
    drawRect(8, 8, SW - 16, SH - 16, C_BORDER_DIM);
    drawCentered(20, "通关成功！", C_GOLD, 2);
    fillRect(36, 70, SW - 72, 1, C_BORDER_DIM);
    drawSpriteScaled(kPlayerSprites[2][0], 76, 78, 2);
    drawSpriteScaled(kMonsterSprite0[132], 124, 78, 2);

    char buf[64];
    int y = 126;
    snprintf(buf, sizeof(buf), "到达楼层  第 %d 层", victory_.floor);
    drawCentered(y, buf, C_TEXT); y += 21;
    snprintf(buf, sizeof(buf), "生命 %d", victory_.hp);
    drawCentered(y, buf, C_HP); y += 21;
    snprintf(buf, sizeof(buf), "攻击 %d    防御 %d", victory_.attack, victory_.defence);
    drawCentered(y, buf, C_ATK); y += 21;
    snprintf(buf, sizeof(buf), "金币 %d", victory_.gold);
    drawCentered(y, buf, C_GOLD); y += 21;
    snprintf(buf, sizeof(buf), "击败怪物 %d", victory_.defeated);
    drawCentered(y, buf, C_TEXT); y += 21;
    snprintf(buf, sizeof(buf), "步数 %d", victory_.steps);
    drawCentered(y, buf, C_TEXT); y += 21;
    snprintf(buf, sizeof(buf), "用时 %lld 秒", (long long)victory_.seconds);
    drawCentered(y, buf, C_DIM); y += 21;
    fillRect(36, 272, SW - 72, 1, C_BORDER_DIM);
    drawCentered(290, "A 重新开始", C_GOLD, 1);
}
