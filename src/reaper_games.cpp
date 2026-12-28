// REAPER Games: Game Boy / Game Boy Color emulator module.
// Core: Walnut-CGB (MIT, Mr-PauI; single-header, based on Peanut-GB),
// vendored in include/walnut_cgb.h with license in
// include/WALNUT-CGB-LICENSE.txt. No ROM is included: user ROMs are
// loaded from SD /games/*.gb|*.gbc (or SD root), paged through a
// 3-bank LRU cache because the Cardputer ADV has no PSRAM.
// SRAM (.sav next to the ROM) loads on start, saves on exit and
// every 10 s when dirty. Fullscreen 160x144 scaled to 240x135 panel
// (centered 160 wide, 135 tall). No sound.
// Controls: WASD or ; . , / = D-pad, L = A, K = B, Enter/1 = Start,
// Space/2 = Select, DEL (BACK) = save + exit.
#include "reaper_modules.h"

#include <Arduino.h>
#include <U8g2lib.h>
#include <SD.h>
#include <SPI.h>
#include <vector>
#include <algorithm>

#include "input_manager.h"
#include "ui_theme.h"
#ifdef REAPER_CARDPUTER_ADV
#include "cardputer_compat.h"
#undef digitalRead
#undef pinMode
#include <M5Cardputer.h>
#endif

#define ENABLE_SOUND 0
#define ENABLE_LCD 1
#include "walnut_cgb.h"

extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;
extern bool runningApp;

static const int PIN_SD_CS = 12;
static const int FB_W = 160;
static const int FB_H = 135;
static const int BANK_SIZE = 0x4000;
static const int CACHE_BANKS = 3;

struct GbPriv {
    File rom;
    uint32_t romSize = 0;
    uint8_t* cache = nullptr;              // CACHE_BANKS * BANK_SIZE
    int32_t cacheBank[CACHE_BANKS];
    uint32_t cacheAge[CACHE_BANKS];
    uint32_t ageCounter = 0;
    uint8_t* cartRam = nullptr;
    uint32_t cartRamSize = 0;
    bool ramDirty = false;
    GbPriv() { for (int i = 0; i < CACHE_BANKS; i++) { cacheBank[i] = -1; cacheAge[i] = 0; } }
};

static uint8_t* bankPtr(GbPriv* p, uint32_t bank) {
    for (int i = 0; i < CACHE_BANKS; i++) {
        if (p->cacheBank[i] == (int32_t)bank) {
            p->cacheAge[i] = ++p->ageCounter;
            return p->cache + i * BANK_SIZE;
        }
    }
    int slot = 0;
    for (int i = 1; i < CACHE_BANKS; i++)
        if (p->cacheAge[i] < p->cacheAge[slot]) slot = i;
    uint8_t* dst = p->cache + slot * BANK_SIZE;
    memset(dst, 0xFF, BANK_SIZE);
    uint32_t off = bank * BANK_SIZE;
    if (off < p->romSize) {
        p->rom.seek(off);
        uint32_t want = min<uint32_t>(BANK_SIZE, p->romSize - off);
        p->rom.read(dst, want);
    }
    p->cacheBank[slot] = (int32_t)bank;
    p->cacheAge[slot] = ++p->ageCounter;
    return dst;
}

static uint8_t romRead(struct gb_s* gb, const uint_fast32_t addr) {
    GbPriv* p = (GbPriv*)gb->direct.priv;
    return bankPtr(p, addr >> 14)[addr & 0x3FFF];
}
static uint16_t romRead16(struct gb_s* gb, const uint_fast32_t addr) {
    return romRead(gb, addr) | (romRead(gb, addr + 1) << 8);
}
static uint32_t romRead32(struct gb_s* gb, const uint_fast32_t addr) {
    return romRead(gb, addr) | (romRead(gb, addr + 1) << 8) |
           (romRead(gb, addr + 2) << 16) | ((uint32_t)romRead(gb, addr + 3) << 24);
}
static uint8_t ramRead(struct gb_s* gb, const uint_fast32_t addr) {
    GbPriv* p = (GbPriv*)gb->direct.priv;
    return (p->cartRam && addr < p->cartRamSize) ? p->cartRam[addr] : 0xFF;
}
static void ramWrite(struct gb_s* gb, const uint_fast32_t addr, const uint8_t val) {
    GbPriv* p = (GbPriv*)gb->direct.priv;
    if (p->cartRam && addr < p->cartRamSize) {
        p->cartRam[addr] = val;
        p->ramDirty = true;
    }
}
static void gbError(struct gb_s*, const enum gb_error_e, const uint16_t) {}

static const uint16_t DMG_PALETTE[12] = {
    0xFFFF, 0xAD55, 0x528A, 0x0000,
    0xFFFF, 0xAD55, 0x528A, 0x0000,
    0xFFFF, 0xAD55, 0x528A, 0x0000,
};

static void lcdDrawLine(struct gb_s* gb, const uint8_t* pixels, const uint_fast8_t line) {
#ifdef REAPER_CARDPUTER_ADV
    if (line >= LCD_HEIGHT) return;
    static uint16_t row[FB_W];
    int y = (int)line * FB_H / LCD_HEIGHT;
    if (gb->cgb.cgbMode) {
        for (int x = 0; x < FB_W; x++) row[x] = gb->cgb.fixPalette[pixels[x] & 0x3F];
    } else {
        for (int x = 0; x < FB_W; x++)
            row[x] = DMG_PALETTE[((pixels[x] & 0x18) >> 1) | (pixels[x] & 0x03)];
    }
    M5Cardputer.Display.pushImage((240 - FB_W) / 2, y, FB_W, 1, row);
#else
    (void)gb; (void)pixels; (void)line;
#endif
}

static bool hasRomExt(const String& name) {
    String n = name; n.toLowerCase();
    return n.endsWith(".gb") || n.endsWith(".gbc");
}
static void scanRoms(const char* path, std::vector<String>& out) {
    File dir = SD.open(path);
    if (!dir || !dir.isDirectory()) return;
    File f = dir.openNextFile();
    while (f && out.size() < 128) {
        if (!f.isDirectory() && hasRomExt(f.name())) {
            String full = String(path) + (String(path) == "/" ? "" : "/") + f.name();
            if (std::find(out.begin(), out.end(), full) == out.end())
                out.push_back(full);
        }
        f = dir.openNextFile();
    }
    dir.close();
}

static void drawList(const std::vector<String>& files, int sel) {
    u8g2.clearBuffer();
    UiTheme::drawHeader(u8g2, "// GAMES GB/GBC", "REAPER");
    u8g2.setFont(u8g2_font_6x10_tr);
    if (files.empty()) {
        u8g2.drawStr(2, 30, "Sem ROMs no SD");
        u8g2.setFont(u8g2_font_5x7_tr);
        u8g2.drawStr(2, 42, "Ponha .gb/.gbc teus");
        u8g2.drawStr(2, 52, "em /games ou na raiz");
    } else {
        int start = constrain(sel - 2, 0, max(0, (int)files.size() - 4));
        for (int i = 0; i < 4 && start + i < (int)files.size(); i++) {
            int idx = start + i;
            String name = files[idx];
            int slash = name.lastIndexOf('/');
            if (slash >= 0) name = name.substring(slash + 1);
            if (name.length() > 19) name = name.substring(0, 19);
            int y = 18 + i * 11;
            if (idx == sel) { u8g2.drawRBox(1, y, 126, 10, 2); u8g2.setDrawColor(0); }
            u8g2.drawStr(4, y + 8, (String(idx == sel ? "> " : "  ") + name).c_str());
            u8g2.setDrawColor(1);
        }
        u8g2.setFont(u8g2_font_5x7_tr);
        u8g2.drawStr(2, 63, "WASD L=A K=B Enter=Start");
    }
    u8g2.sendBuffer();
}

static String savPathFor(const String& romPath) {
    int dot = romPath.lastIndexOf('.');
    return (dot > 0 ? romPath.substring(0, dot) : romPath) + ".sav";
}
static void saveSram(GbPriv& p, const String& savPath) {
    if (!p.cartRam || p.cartRamSize == 0 || !p.ramDirty) return;
    File f = SD.open(savPath, FILE_WRITE);
    if (f) { f.write(p.cartRam, p.cartRamSize); f.close(); p.ramDirty = false; }
}

#ifdef REAPER_CARDPUTER_ADV
static void playRom(const String& path) {
    GbPriv priv;
    priv.cache = (uint8_t*)malloc(CACHE_BANKS * BANK_SIZE);
    static struct gb_s gb;
    priv.rom = SD.open(path);
    if (!priv.cache || !priv.rom) {
        if (priv.rom) priv.rom.close();
        free(priv.cache);
        return;
    }
    priv.romSize = priv.rom.size();

    if (gb_init(&gb, romRead, romRead16, romRead32, ramRead, ramWrite,
                gbError, &priv) != GB_INIT_NO_ERROR) {
        priv.rom.close(); free(priv.cache);
        return;
    }
    gb_init_lcd(&gb, lcdDrawLine);
    gb.direct.interlace = 0;

    priv.cartRamSize = gb_get_save_size(&gb);
    String sav = savPathFor(path);
    if (priv.cartRamSize > 0) {
        priv.cartRam = (uint8_t*)calloc(1, priv.cartRamSize);
        if (priv.cartRam && SD.exists(sav)) {
            File f = SD.open(sav);
            if (f) { f.read(priv.cartRam, priv.cartRamSize); f.close(); }
        }
    }

    auto& d = M5Cardputer.Display;
    d.fillScreen(0x0000);
    Input.resetAll();
    uint32_t lastSave = millis();
    const uint32_t frameUs = 1000000UL / 60;
    while (true) {
        uint32_t t0 = micros();
        M5Cardputer.update();
        Input.update();
        if (Input.pressed(BTN_ID_BACK)) break;

        gb.direct.joypad = 0xFF;
        if (cardputerKeyPressed('w') || cardputerKeyPressed(';')) gb.direct.joypad_bits.up = 0;
        if (cardputerKeyPressed('s') || cardputerKeyPressed('.')) gb.direct.joypad_bits.down = 0;
        if (cardputerKeyPressed('a') || cardputerKeyPressed(',')) gb.direct.joypad_bits.left = 0;
        if (cardputerKeyPressed('d') || cardputerKeyPressed('/')) gb.direct.joypad_bits.right = 0;
        if (cardputerKeyPressed('l')) gb.direct.joypad_bits.a = 0;
        if (cardputerKeyPressed('k')) gb.direct.joypad_bits.b = 0;
        if (cardputerKeyPressed('1') || Input.held(BTN_ID_OK)) gb.direct.joypad_bits.start = 0;
        if (cardputerKeyPressed('2') || Input.held(BTN_ID_AUX)) gb.direct.joypad_bits.select = 0;

        gb_run_frame_dualfetch(&gb);

        if (millis() - lastSave > 10000) { saveSram(priv, sav); lastSave = millis(); }
        uint32_t dt = micros() - t0;
        if (dt < frameUs) delayMicroseconds(frameUs - dt);
    }
    saveSram(priv, sav);
    priv.rom.close();
    free(priv.cartRam);
    free(priv.cache);
    Input.resetAll();
}
#endif

void reaperGamesLoop() {
    SPI.begin(40, 39, 14, PIN_SD_CS);
    std::vector<String> files;
    if (SD.begin(PIN_SD_CS, SPI)) {
        scanRoms("/games", files);
        scanRoms("/", files);
        std::sort(files.begin(), files.end());
    }
    int sel = 0;
    Input.resetAll();
    while (true) {
        Input.update();
        if (!files.empty()) {
            if (Input.repeating(BTN_ID_UP)) sel = (sel + (int)files.size() - 1) % files.size();
            if (Input.repeating(BTN_ID_DOWN)) sel = (sel + 1) % files.size();
        }
        drawList(files, sel);
        if (Input.pressed(BTN_ID_BACK)) break;
#ifdef REAPER_CARDPUTER_ADV
        if (Input.pressed(BTN_ID_OK) && !files.empty()) {
            playRom(files[sel]);
            Input.resetAll();
        }
#endif
        delay(30);
    }
    runningApp = false;
}
