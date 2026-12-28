// REAPER BadUSB: single module, DuckyScript from SD /badusb/*.txt|*.ducky
// plus built-in safe control payloads. USB HID keyboard (TinyUSB composite).
// Confirm screen before every run; BACK cancels. Own devices / authorized only.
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
#include "USB.h"
#include "USBHIDKeyboard.h"
#include "USBHIDConsumerControl.h"
static USBHIDKeyboard Kb;
static USBHIDConsumerControl Cc;
#endif
extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;
extern bool runningApp;
static const int PIN_SD_CS = 12;

struct Item { String label; String path; int builtin; }; // builtin -1=file

static void drawMsg(const char* title, const String& a, const String& b="") {
    u8g2.clearBuffer();
    UiTheme::drawHeader(u8g2, title, "REAPER");
    u8g2.setFont(u8g2_font_6x10_tr);
    u8g2.drawStr(2, 30, a.substring(0,20).c_str());
    u8g2.setFont(u8g2_font_5x7_tr);
    if (b.length()) u8g2.drawStr(2, 44, b.substring(0,24).c_str());
    u8g2.sendBuffer();
}

#ifdef REAPER_CARDPUTER_ADV
static uint8_t keyFor(const String& t) {
    if (t=="ENTER"||t=="RETURN") return KEY_RETURN;
    if (t=="TAB") return KEY_TAB;
    if (t=="ESC"||t=="ESCAPE") return KEY_ESC;
    if (t=="SPACE") return ' ';
    if (t=="BACKSPACE") return KEY_BACKSPACE;
    if (t=="DELETE"||t=="DEL") return KEY_DELETE;
    if (t=="UP"||t=="UPARROW") return KEY_UP_ARROW;
    if (t=="DOWN"||t=="DOWNARROW") return KEY_DOWN_ARROW;
    if (t=="LEFT"||t=="LEFTARROW") return KEY_LEFT_ARROW;
    if (t=="RIGHT"||t=="RIGHTARROW") return KEY_RIGHT_ARROW;
    if (t=="HOME") return KEY_HOME;
    if (t=="END") return KEY_END;
    if (t=="PAGEUP") return KEY_PAGE_UP;
    if (t=="PAGEDOWN") return KEY_PAGE_DOWN;
    if (t=="INSERT") return KEY_INSERT;
    if (t.length()>=2 && t[0]=='F') { int n=t.substring(1).toInt(); if(n>=1&&n<=12) return KEY_F1+n-1; }
    if (t.length()==1) return (uint8_t)tolower(t[0]);
    return 0;
}
static bool isMod(const String& t, uint8_t& mod) {
    if (t=="CTRL"||t=="CONTROL") { mod=KEY_LEFT_CTRL; return true; }
    if (t=="ALT") { mod=KEY_LEFT_ALT; return true; }
    if (t=="SHIFT") { mod=KEY_LEFT_SHIFT; return true; }
    if (t=="GUI"||t=="WINDOWS"||t=="COMMAND"||t=="META") { mod=KEY_LEFT_GUI; return true; }
    return false;
}
// Returns false if user aborted with BACK during delay.
static bool waitMs(uint32_t ms) {
    uint32_t end = millis() + ms;
    while ((int32_t)(end - millis()) > 0) {
        Input.update();
        if (Input.pressed(BTN_ID_BACK)) return false;
        delay(5);
    }
    return true;
}
static bool runLine(String line, int& defaultDelay) {
    line.trim();
    if (!line.length()) return true;
    String up = line; up.toUpperCase();
    if (up.startsWith("REM ") || up=="REM") return true;
    if (up.startsWith("DELAY ")) return waitMs((uint32_t)line.substring(6).toInt());
    if (up.startsWith("DEFAULTDELAY ")||up.startsWith("DEFAULT_DELAY ")) {
        defaultDelay = line.substring(line.indexOf(' ')+1).toInt(); return true;
    }
    if (up.startsWith("STRING ")) { Kb.print(line.substring(7)); return true; }
    if (up.startsWith("STRINGLN ")) { Kb.println(line.substring(9)); return true; }
    // token combo: GUI r / CTRL ALT DELETE / ENTER / F5 ...
    std::vector<String> toks; int start=0;
    while (start < (int)up.length()) {
        int sp = up.indexOf(' ', start);
        if (sp<0) { toks.push_back(up.substring(start)); break; }
        if (sp>start) toks.push_back(up.substring(start,sp));
        start=sp+1;
    }
    bool any=false;
    for (auto& t: toks) {
        uint8_t mod; uint8_t k;
        if (isMod(t,mod)) { Kb.press(mod); any=true; }
        else if ((k=keyFor(t))) { Kb.press(k); any=true; }
    }
    if (any) { delay(30); Kb.releaseAll(); }
    return true;
}
static bool runScript(const String& path) {
    File f = SD.open(path);
    if (!f) return false;
    int defaultDelay = 0;
    while (f.available()) {
        String line = f.readStringUntil('\n');
        if (!runLine(line, defaultDelay)) { f.close(); Kb.releaseAll(); return false; }
        if (defaultDelay>0 && !waitMs(defaultDelay)) { f.close(); return false; }
    }
    f.close(); Kb.releaseAll(); return true;
}
static void runBuiltin(int id) {
    if (id==0) { // hello control test
        Kb.println("// REAPER BadUSB OK");
    } else if (id==1) { // lock screen (own PC)
        Kb.press(KEY_LEFT_GUI); Kb.press('l'); delay(50); Kb.releaseAll();
    } else if (id==2) { // media play/pause via space is app-dependent; use F8? keep safe: mute toggle key
        Cc.press(CONSUMER_CONTROL_MUTE); delay(50); Cc.release();
    }
}
#endif

void reaperBadUsbLoop() {
    SPI.begin(40, 39, 14, PIN_SD_CS);
    std::vector<Item> items;
    items.push_back({"[builtin] hello", "", 0});
    items.push_back({"[builtin] lock pc", "", 1});
    items.push_back({"[builtin] mute", "", 2});
    if (SD.begin(PIN_SD_CS, SPI)) {
        File dir = SD.open("/badusb");
        if (dir && dir.isDirectory()) {
            File f = dir.openNextFile();
            while (f && items.size() < 64) {
                if (!f.isDirectory()) {
                    String name = f.name(); String low=name; low.toLowerCase();
                    if (low.endsWith(".txt")||low.endsWith(".ducky"))
                        items.push_back({name, "/badusb/"+name, -1});
                }
                f = dir.openNextFile();
            }
            dir.close();
        }
    }
    int sel = 0;
    Input.resetAll();
    while (true) {
        Input.update();
        if (Input.repeating(BTN_ID_UP)) sel=(sel+(int)items.size()-1)%items.size();
        if (Input.repeating(BTN_ID_DOWN)) sel=(sel+1)%items.size();
        // list
        u8g2.clearBuffer();
        UiTheme::drawHeader(u8g2, "// BADUSB", "REAPER");
        u8g2.setFont(u8g2_font_6x10_tr);
        int start = constrain(sel-2, 0, max(0,(int)items.size()-4));
        for (int i=0;i<4 && start+i<(int)items.size();i++) {
            int idx=start+i; int y=18+i*11;
            String name=items[idx].label; if(name.length()>19) name=name.substring(0,19);
            if (idx==sel) { u8g2.drawRBox(1,y,126,10,2); u8g2.setDrawColor(0); }
            u8g2.drawStr(4,y+8,(String(idx==sel?"> ":"  ")+name).c_str());
            u8g2.setDrawColor(1);
        }
        u8g2.setFont(u8g2_font_5x7_tr);
        u8g2.drawStr(2,63,"scripts em /badusb");
        u8g2.sendBuffer();
        if (Input.pressed(BTN_ID_BACK)) break;
        if (Input.pressed(BTN_ID_OK)) {
            Item it = items[sel];
            drawMsg("// BADUSB", it.label, "OK roda  BACK cancela");
            Input.resetAll();
            bool go=false;
            while (true) {
                Input.update();
                if (Input.pressed(BTN_ID_OK)) { go=true; break; }
                if (Input.pressed(BTN_ID_BACK)) break;
                delay(20);
            }
            if (go) {
#ifdef REAPER_CARDPUTER_ADV
                Kb.begin(); Cc.begin(); USB.begin();
                drawMsg("// BADUSB", "rodando...", "BACK aborta");
                delay(600); // host enumeration
                bool ok = (it.builtin>=0) ? (runBuiltin(it.builtin), true) : runScript(it.path);
                drawMsg("// BADUSB", ok?"feito":"abortado/erro", "OK volta");
#else
                drawMsg("// BADUSB", "so Cardputer ADV", "OK volta");
#endif
                Input.resetAll();
                while (true) { Input.update(); if (Input.pressed(BTN_ID_OK)||Input.pressed(BTN_ID_BACK)) break; delay(20); }
            }
            Input.resetAll();
        }
        delay(30);
    }
    runningApp = false;
}
