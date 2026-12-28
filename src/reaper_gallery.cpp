// REAPER Gallery: browse photos/GIFs from SD (/gallery or root).
// JPG/PNG/BMP via M5GFX, animated GIF via AnimatedGIF, full screen
// 240x135 on the Cardputer ADV panel. UP/DOWN prev/next, BACK exits.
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
#include <AnimatedGIF.h>
#endif

extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;
extern bool runningApp;

static const int PIN_SD_CS = 12;

static bool hasExt(const String& name, const char* ext) {
    String n = name; n.toLowerCase();
    return n.endsWith(ext);
}
static bool isImage(const String& n) {
    return hasExt(n, ".jpg") || hasExt(n, ".jpeg") || hasExt(n, ".png") ||
           hasExt(n, ".bmp") || hasExt(n, ".gif");
}

static void scanDir(const char* path, std::vector<String>& out) {
    File dir = SD.open(path);
    if (!dir || !dir.isDirectory()) return;
    File f = dir.openNextFile();
    while (f && out.size() < 128) {
        if (!f.isDirectory()) {
            String name = f.name();
            if (isImage(name)) {
                String full = String(path) + (String(path) == "/" ? "" : "/") + name;
                if (std::find(out.begin(), out.end(), full) == out.end())
                    out.push_back(full);
            }
        }
        f = dir.openNextFile();
    }
    dir.close();
}

static void drawList(const std::vector<String>& files, int sel) {
    u8g2.clearBuffer();
    UiTheme::drawHeader(u8g2, "// GALLERY", "REAPER");
    u8g2.setFont(u8g2_font_6x10_tr);
    if (files.empty()) {
        u8g2.drawStr(2, 30, "Sem imagens no SD");
        u8g2.setFont(u8g2_font_5x7_tr);
        u8g2.drawStr(2, 42, "Ponha JPG/PNG/BMP/GIF");
        u8g2.drawStr(2, 52, "em /gallery ou na raiz");
    } else {
        int start = constrain(sel - 2, 0, max(0, (int)files.size() - 4));
        for (int i = 0; i < 4 && start + i < (int)files.size(); i++) {
            int idx = start + i;
            String name = files[idx];
            int slash = name.lastIndexOf('/');
            if (slash >= 0) name = name.substring(slash + 1);
            if (name.length() > 19) name = name.substring(0, 19);
            int y = 18 + i * 11;
            if (idx == sel) {
                u8g2.drawRBox(1, y, 126, 10, 2);
                u8g2.setDrawColor(0);
            }
            u8g2.drawStr(4, y + 8, (String(idx == sel ? "> " : "  ") + name).c_str());
            u8g2.setDrawColor(1);
        }
        u8g2.setFont(u8g2_font_5x7_tr);
        char pos[16];
        snprintf(pos, sizeof(pos), "%d/%d", sel + 1, (int)files.size());
        u8g2.drawStr(104, 63, pos);
    }
    u8g2.sendBuffer();
}

#ifdef REAPER_CARDPUTER_ADV
static AnimatedGIF gif;
static void* gifOpen(const char* fname, int32_t* pSize) {
    File* f = new File(SD.open(fname));
    if (f && *f) { *pSize = (int32_t)f->size(); return f; }
    delete f;
    return nullptr;
}
static void gifClose(void* handle) {
    File* f = (File*)handle;
    if (f) { f->close(); delete f; }
}
static int32_t gifRead(GIFFILE* pFile, uint8_t* pBuf, int32_t len) {
    File* f = (File*)pFile->fHandle;
    int32_t avail = pFile->iSize - pFile->iPos;
    if (len > avail) len = avail;
    if (len <= 0) return 0;
    int32_t got = f->read(pBuf, len);
    pFile->iPos += got;
    return got;
}
static int32_t gifSeek(GIFFILE* pFile, int32_t pos) {
    File* f = (File*)pFile->fHandle;
    f->seek(pos);
    pFile->iPos = pos;
    return pos;
}
static void gifDraw(GIFDRAW* pDraw) {
    static uint16_t line[240];
    int w = min(pDraw->iWidth, 240);
    int x0 = max(0, (240 - pDraw->iWidth) / 2);
    int y = pDraw->iY + pDraw->y;
    if (y < 0 || y >= 135) return;
    uint16_t* pal = pDraw->pPalette;
    for (int x = 0; x < w; x++) {
        uint8_t idx = pDraw->pPixels[x];
        line[x] = (pDraw->ucHasTransparency && idx == pDraw->ucTransparent)
                      ? 0x0000 : pal[idx];
    }
    M5Cardputer.Display.pushImage(x0, y, w, 1, line);
}

// Returns: 0 back to list, -1 prev, +1 next
static int viewImage(const String& path) {
    auto& d = M5Cardputer.Display;
    d.fillScreen(0x0000);
    bool ok = false;
    if (hasExt(path, ".gif")) {
        gif.begin(GIF_PALETTE_RGB565_LE);
        Input.resetAll();
        while (true) {
            if (!gif.open(path.c_str(), gifOpen, gifClose, gifRead, gifSeek, gifDraw))
                break;
            ok = true;
            while (gif.playFrame(true, nullptr)) {
                Input.update();
                if (Input.pressed(BTN_ID_BACK)) { gif.close(); return 0; }
                if (Input.pressed(BTN_ID_UP))   { gif.close(); return -1; }
                if (Input.pressed(BTN_ID_DOWN)) { gif.close(); return 1; }
            }
            gif.close();
            d.fillScreen(0x0000);
        }
    } else if (hasExt(path, ".png")) {
        ok = d.drawPngFile(SD, path.c_str(), 0, 0, 240, 135);
    } else if (hasExt(path, ".bmp")) {
        ok = d.drawBmpFile(SD, path.c_str(), 0, 0, 240, 135);
    } else {
        ok = d.drawJpgFile(SD, path.c_str(), 0, 0, 240, 135);
    }
    if (!ok) {
        d.setTextColor(0xFFFF, 0x0000);
        d.setTextSize(1);
        d.setCursor(8, 60);
        d.print("Nao abriu: ");
        d.print(path);
    }
    Input.resetAll();
    while (true) {
        Input.update();
        if (Input.pressed(BTN_ID_BACK)) return 0;
        if (Input.pressed(BTN_ID_UP)) return -1;
        if (Input.pressed(BTN_ID_DOWN)) return 1;
        delay(30);
    }
}
#endif

void reaperGalleryLoop() {
    SPI.begin(40, 39, 14, PIN_SD_CS);
    std::vector<String> files;
    if (SD.begin(PIN_SD_CS, SPI)) {
        scanDir("/gallery", files);
        scanDir("/", files);
        std::sort(files.begin(), files.end());
    }
    int sel = 0;
    Input.resetAll();
    while (true) {
        Input.update();
        if (!files.empty()) {
            if (Input.repeating(BTN_ID_UP))
                sel = (sel + (int)files.size() - 1) % files.size();
            if (Input.repeating(BTN_ID_DOWN))
                sel = (sel + 1) % files.size();
        }
        drawList(files, sel);
        if (Input.pressed(BTN_ID_BACK)) break;
#ifdef REAPER_CARDPUTER_ADV
        if (Input.pressed(BTN_ID_OK) && !files.empty()) {
            int nav = viewImage(files[sel]);
            while (nav != 0) {
                sel = (sel + nav + (int)files.size()) % files.size();
                nav = viewImage(files[sel]);
            }
            Input.resetAll();
        }
#endif
        delay(30);
    }
    runningApp = false;
}
