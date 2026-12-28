/**
 * @file reaper_full.cpp
 * @brief REAPER full-build modules on the BWifiKill Cardputer ADV base.
 *
 * Recon / detection / decode / own-device tools only:
 *   CSI Radar, ISS Tracker, Bit Pirate Lite, OUI-SPY, Paxcounter,
 *   BLE Collector, GhostBLE Lite, RF Spectrum, RTL433 Lite,
 *   Logic Analyzer Lite, ChimeraBLE Lite, NFC Info.
 * Upstream screens, animation and menu rendering are untouched;
 * these apps only add entries to the REAPER category.
 */
#include "reaper_modules.h"

#include <Arduino.h>
#include <U8g2lib.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ESP32Ping.h>
#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#include <BLEDevice.h>
#include <BLEAdvertising.h>
#include <vector>
#include <set>
#include <math.h>

#include "input_manager.h"
#include "ui_theme.h"
#ifdef BWK_CARDPUTER_ADV
#include "cardputer_compat.h"
#endif

extern "C" {
#include "esp_wifi.h"
}

extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;
extern bool runningApp;

// Cardputer ADV + M5 Cap CC1101 & NFC wiring.
// Cap: CC1101 CS=G5 GDO0=G15, ST25R3916 NFC CS=G6 IRQ=G4,
// power enable G3, SPI SCK=G40 MISO=G39 MOSI=G14, SD CS=G12.
static const int PIN_SD_CS = 12;
static const int PIN_SPI_SCK = 40;
static const int PIN_SPI_MISO = 39;
static const int PIN_SPI_MOSI = 14;
static const int PIN_CC1101_CS = 5;
static const int PIN_CC1101_GDO0 = 15;
static const int PIN_NFC_CS = 6;
static const int PIN_NFC_IRQ = 4;
static const int PIN_CAP_PWR = 3;
static const int PIN_GROVE_A = 1;   // Grove port pin A (unverified orientation)
static const int PIN_GROVE_B = 2;   // Grove port pin B (unverified orientation)
static const int PIN_CAP_SW0 = 13;  // Cap SW0 / GPS TX line

// ------------------------------------------------------------------
// Shared UI helpers (same look as reaper_modules.cpp)
// ------------------------------------------------------------------
static void fDrawLines(const char *title, const std::vector<String> &lines, int scroll) {
    u8g2.clearBuffer();
    UiTheme::drawHeader(u8g2, title, "REAPER");
    u8g2.setFont(u8g2_font_6x10_tr);
    for (int i = 0; i < 4; i++) {
        int idx = scroll + i;
        if (idx < 0 || idx >= (int)lines.size()) break;
        String s = lines[idx];
        if (s.length() > 21) s = s.substring(0, 21);
        u8g2.drawStr(2, 27 + i * 11, s.c_str());
    }
    if ((int)lines.size() > 4) {
        int maxScroll = (int)lines.size() - 4;
        int markerY = 18 + (38 * scroll) / (maxScroll > 0 ? maxScroll : 1);
        u8g2.drawVLine(126, 18, 42);
        u8g2.drawBox(125, markerY, 3, 6);
    }
    u8g2.sendBuffer();
}

static void fShowResult(const char *title, const std::vector<String> &lines) {
    int scroll = 0;
    int maxScroll = max(0, (int)lines.size() - 4);
    Input.resetAll();
    while (true) {
        Input.update();
        if (Input.repeating(BTN_ID_UP) && scroll > 0) scroll--;
        if (Input.repeating(BTN_ID_DOWN) && scroll < maxScroll) scroll++;
        fDrawLines(title, lines, scroll);
        if (Input.pressed(BTN_ID_BACK)) break;
        delay(30);
    }
    runningApp = false;
}

static void fShowStatus(const char *title, const std::vector<String> &lines) {
    fDrawLines(title, lines, max(0, (int)lines.size() - 4));
}

static int fPickFromList(const char *title, const std::vector<String> &items) {
    if (items.empty()) return -1;
    int sel = 0;
    Input.resetAll();
    while (true) {
        Input.update();
        if (Input.repeating(BTN_ID_UP)) sel = (sel + (int)items.size() - 1) % items.size();
        if (Input.repeating(BTN_ID_DOWN)) sel = (sel + 1) % items.size();
        std::vector<String> view;
        int start = constrain(sel - 1, 0, max(0, (int)items.size() - 4));
        for (int i = start; i < min((int)items.size(), start + 4); i++)
            view.push_back(String(i == sel ? "> " : "  ") + items[i]);
        fDrawLines(title, view, 0);
        if (Input.pressed(BTN_ID_OK)) return sel;
        if (Input.pressed(BTN_ID_BACK)) return -1;
        delay(30);
    }
}

static String fTextInput(const char *title, bool mask) {
    String text = "";
    static const char charset[] =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
        ".-_:@/#!$%*+=?~";
    bool prev[sizeof(charset)] = {false};
    Input.resetAll();
    delay(250);
    while (true) {
        Input.update();
        String shown = mask ? String("************").substring(0, min((int)text.length(), 12)) : text;
        std::vector<String> view = {shown + "_", "", "ENTER ok  DEL apaga"};
        fDrawLines(title, view, 0);
        if (Input.pressed(BTN_ID_OK)) return text;
        if (Input.pressed(BTN_ID_BACK)) {
            if (text.length() == 0) return "";
            text.remove(text.length() - 1);
        }
        if (Input.pressed(BTN_ID_AUX) && text.length() < 48) text += ' ';
#ifdef BWK_CARDPUTER_ADV
        for (size_t i = 0; charset[i]; i++) {
            bool now = cardputerKeyPressed(charset[i]);
            if (now && !prev[i] && text.length() < 48) text += charset[i];
            prev[i] = now;
        }
#endif
        delay(30);
    }
}

static bool fEnsureWifi(const char *title) {
    if (WiFi.status() == WL_CONNECTED) return true;
    fShowStatus(title, {"Scanning WiFi..."});
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(100);
    int n = WiFi.scanNetworks();
    if (n <= 0) {
        fShowResult(title, {"No networks found"});
        return false;
    }
    std::vector<String> names;
    for (int i = 0; i < n && i < 20; i++)
        names.push_back(WiFi.SSID(i) + " " + String(WiFi.RSSI(i)));
    int sel = fPickFromList("WIFI", names);
    if (sel < 0) { runningApp = false; return false; }
    String ssid = WiFi.SSID(sel);
    String pass = "";
    if (WiFi.encryptionType(sel) != WIFI_AUTH_OPEN) {
        pass = fTextInput("PASSWORD", true);
        if (pass.length() == 0) { runningApp = false; return false; }
    }
    fShowStatus(title, {"Connecting", ssid});
    WiFi.begin(ssid.c_str(), pass.c_str());
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(200);
    if (WiFi.status() != WL_CONNECTED) {
        fShowResult(title, {"Connect failed", ssid});
        return false;
    }
    return true;
}

static bool fBackPressed() {
    Input.update();
    return Input.pressed(BTN_ID_BACK);
}

// ------------------------------------------------------------------
// BLE scan helper
// ------------------------------------------------------------------
struct BleDev {
    String name;
    String addr;
    int rssi = 0;
    bool haveName = false;
    bool haveMfg = false;
    uint16_t company = 0xFFFF;
    String mfgHex;
    bool haveSvc = false;
    String svcUuid;
};

static std::vector<BleDev> fBleScan(int seconds) {
    std::vector<BleDev> out;
    BLEDevice::init("REAPER");
    BLEScan *scan = BLEDevice::getScan();
    scan->setActiveScan(true);
    BLEScanResults results = scan->start(seconds, false);
    int count = results.getCount();
    for (int i = 0; i < count; i++) {
        BLEAdvertisedDevice dev = results.getDevice(i);
        BleDev d;
        d.rssi = dev.getRSSI();
        d.addr = String(dev.getAddress().toString().c_str());
        d.haveName = dev.haveName();
        if (d.haveName) d.name = String(dev.getName().c_str());
        d.haveMfg = dev.haveManufacturerData();
        if (d.haveMfg) {
            std::string m = dev.getManufacturerData();
            if (m.size() >= 2) d.company = (uint8_t)m[0] | ((uint8_t)m[1] << 8);
            for (size_t k = 0; k < m.size() && k < 12; k++) {
                char b[4];
                snprintf(b, sizeof(b), "%02X", (uint8_t)m[k]);
                d.mfgHex += b;
            }
        }
        d.haveSvc = dev.haveServiceUUID();
        if (d.haveSvc) d.svcUuid = String(dev.getServiceUUID().toString().c_str());
        out.push_back(d);
    }
    scan->clearResults();
    BLEDevice::deinit(false);
    return out;
}

static String fCompanyName(uint16_t c) {
    switch (c) {
        case 0x004C: return "Apple";
        case 0x0075: return "Samsung";
        case 0x00E0: return "Google";
        case 0x0006: return "Microsoft";
        case 0x0087: return "Garmin";
        case 0x0157: return "Xiaomi/Huami";
        case 0x038F: return "Xiaomi";
        case 0x02E5: return "Espressif";
        case 0x0059: return "Nordic";
        case 0x000F: return "Broadcom";
        case 0x01AB: return "Meta/Facebook";
        case 0x058E: return "Meta";
        case 0x00D2: return "Tile?";
        default: return "";
    }
}

// ------------------------------------------------------------------
// OUI vendor table (partial, common prefixes; "possible" only)
// ------------------------------------------------------------------
struct OuiEntry { uint8_t b[3]; const char *vendor; };
static const OuiEntry OUI_TABLE[] = {
    {{0xF0,0x18,0x98},"Apple"}, {{0x3C,0x15,0xC2},"Apple"},
    {{0xA4,0x83,0xE7},"Apple"}, {{0xAC,0xBC,0x32},"Apple"},
    {{0x00,0x1A,0x11},"Google"}, {{0xF4,0xF5,0xD8},"Google"},
    {{0x54,0x60,0x09},"Google"}, {{0x8C,0x3B,0xAD},"Samsung"},
    {{0x5C,0x3C,0x27},"Samsung"}, {{0x50,0xC7,0xBF},"TP-Link"},
    {{0x54,0xC8,0x0F},"TP-Link"}, {{0x04,0xD9,0xF5},"ASUS"},
    {{0x00,0x14,0x6C},"Netgear"}, {{0x00,0x1E,0x58},"D-Link"},
    {{0x24,0xA4,0x3C},"Ubiquiti"}, {{0x80,0x2A,0xA8},"Ubiquiti"},
    {{0x4C,0x5E,0x0C},"MikroTik"}, {{0x64,0xD1,0x54},"MikroTik"},
    {{0x00,0xE0,0xFC},"Huawei"}, {{0x48,0xDB,0x50},"Huawei"},
    {{0x28,0x6C,0x07},"Xiaomi"}, {{0x64,0x09,0x80},"Xiaomi"},
    {{0x24,0x0A,0xC4},"Espressif"}, {{0x30,0xAE,0xA4},"Espressif"},
    {{0xA4,0xCF,0x12},"Espressif"}, {{0xB8,0x27,0xEB},"RaspberryPi"},
    {{0xDC,0xA6,0x32},"RaspberryPi"}, {{0x74,0xC2,0x46},"Amazon"},
    {{0xF0,0x27,0x2D},"Amazon"}, {{0x00,0x13,0xA9},"Sony"},
    {{0x00,0x15,0x5D},"Microsoft"}, {{0x00,0x0C,0x29},"VMware"},
};

static String fOuiVendor(const uint8_t *mac) {
    if (!mac) return "";
    if (mac[0] & 0x02) return "randomized MAC";
    for (auto &e : OUI_TABLE)
        if (e.b[0] == mac[0] && e.b[1] == mac[1] && e.b[2] == mac[2])
            return String(e.vendor);
    return "";
}

static bool fParseMacStr(const String &s, uint8_t mac[6]) {
    int vals[6];
    if (sscanf(s.c_str(), "%x:%x:%x:%x:%x:%x",
               &vals[0], &vals[1], &vals[2], &vals[3], &vals[4], &vals[5]) != 6)
        return false;
    for (int i = 0; i < 6; i++) mac[i] = (uint8_t)vals[i];
    return true;
}

// ------------------------------------------------------------------
// CC1101 minimal driver (Cap, CS=G5, GDO0=G15)
// ------------------------------------------------------------------
static void capPowerOn() {
    pinMode(PIN_CAP_PWR, OUTPUT);
    digitalWrite(PIN_CAP_PWR, HIGH);
    delay(5);
}

static void ccWriteReg(uint8_t addr, uint8_t val) {
    SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_CC1101_CS, LOW);
    delayMicroseconds(5);
    SPI.transfer(addr & 0x3F);
    SPI.transfer(val);
    digitalWrite(PIN_CC1101_CS, HIGH);
    SPI.endTransaction();
}

static uint8_t ccReadStatus(uint8_t addr) {
    SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_CC1101_CS, LOW);
    delayMicroseconds(5);
    SPI.transfer(addr | 0xC0);
    uint8_t v = SPI.transfer(0x00);
    digitalWrite(PIN_CC1101_CS, HIGH);
    SPI.endTransaction();
    return v;
}

static void ccStrobe(uint8_t cmd) {
    SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_CC1101_CS, LOW);
    delayMicroseconds(5);
    SPI.transfer(cmd);
    digitalWrite(PIN_CC1101_CS, HIGH);
    SPI.endTransaction();
}

static bool ccInit() {
    capPowerOn();
    pinMode(PIN_CC1101_CS, OUTPUT);
    digitalWrite(PIN_CC1101_CS, HIGH);
    SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_CC1101_CS);
    ccStrobe(0x30); // SRES
    delay(5);
    uint8_t version = ccReadStatus(0x31); // VERSION
    if (version == 0x00 || version == 0xFF) return false;
    // Classic SmartRF-style RX config (433 MHz oriented, retuned per use)
    ccWriteReg(0x00, 0x06); // IOCFG2
    ccWriteReg(0x01, 0x2E); // IOCFG1
    ccWriteReg(0x02, 0x06); // IOCFG0
    ccWriteReg(0x03, 0x47); // FIFOTHR
    ccWriteReg(0x04, 0xD3); // SYNC1
    ccWriteReg(0x05, 0x91); // SYNC0
    ccWriteReg(0x06, 0xFF); // PKTLEN
    ccWriteReg(0x07, 0x04); // PKTCTRL1
    ccWriteReg(0x08, 0x05); // PKTCTRL0
    ccWriteReg(0x0B, 0x06); // FSCTRL1
    ccWriteReg(0x0C, 0x00); // FSCTRL0
    ccWriteReg(0x10, 0xF6); // MDMCFG4
    ccWriteReg(0x11, 0x83); // MDMCFG3
    ccWriteReg(0x12, 0x13); // MDMCFG2
    ccWriteReg(0x13, 0x22); // MDMCFG1
    ccWriteReg(0x14, 0xF8); // MDMCFG0
    ccWriteReg(0x15, 0x47); // DEVIATN
    ccWriteReg(0x17, 0x30); // MCSM1
    ccWriteReg(0x18, 0x18); // MCSM0
    ccWriteReg(0x19, 0x1D); // FOCCFG
    ccWriteReg(0x1A, 0x1C); // BSCFG
    ccWriteReg(0x1B, 0xC7); // AGCCTRL2
    ccWriteReg(0x1C, 0x00); // AGCCTRL1
    ccWriteReg(0x1D, 0xB2); // AGCCTRL0
    ccWriteReg(0x21, 0x56); // FREND1
    ccWriteReg(0x22, 0x10); // FREND0
    ccWriteReg(0x23, 0xE9); // FSCAL3
    ccWriteReg(0x24, 0x2A); // FSCAL2
    ccWriteReg(0x25, 0x00); // FSCAL1
    ccWriteReg(0x26, 0x1F); // FSCAL0
    ccWriteReg(0x2C, 0x81); // TEST2
    ccWriteReg(0x2D, 0x35); // TEST1
    ccWriteReg(0x2E, 0x09); // TEST0
    return true;
}

static void ccSetFreqMHz(float mhz) {
    uint32_t f = (uint32_t)((mhz * 65536.0f) / 26.0f);
    ccStrobe(0x36); // SIDLE
    ccWriteReg(0x0D, (f >> 16) & 0xFF); // FREQ2
    ccWriteReg(0x0E, (f >> 8) & 0xFF);  // FREQ1
    ccWriteReg(0x0F, f & 0xFF);         // FREQ0
    ccStrobe(0x33); // SCAL
    delay(2);
    ccStrobe(0x34); // SRX
    delay(2);
}

static int ccRssiDbm() {
    uint8_t raw = ccReadStatus(0x34); // RSSI
    int v = (raw >= 128) ? ((int)raw - 256) : (int)raw;
    return v / 2 - 74;
}

// ------------------------------------------------------------------
// 1. CSI Radar: Wi-Fi channel-state variance as presence/motion hint
// ------------------------------------------------------------------
static volatile uint32_t csiPackets = 0;
static volatile float csiMean = 0;
static volatile float csiVar = 0;

static void csiCallback(void *ctx, wifi_csi_info_t *info) {
    (void)ctx;
    if (!info || !info->buf || info->len < 16) return;
    int n = info->len / 2;
    if (n > 64) n = 64;
    float sum = 0;
    for (int i = 0; i < n; i++) {
        int8_t re = info->buf[2 * i];
        int8_t im = info->buf[2 * i + 1];
        sum += sqrtf((float)re * re + (float)im * im);
    }
    float amp = sum / n;
    if (csiPackets == 0) {
        csiMean = amp;
        csiVar = 0;
    } else {
        float delta = amp - csiMean;
        csiMean += 0.05f * delta;
        csiVar = 0.95f * csiVar + 0.05f * delta * delta;
    }
    csiPackets++;
}

void reaperCsiRadarLoop() {
    if (!fEnsureWifi("CSI RADAR")) return;
    wifi_csi_config_t cfg = {};
    cfg.lltf_en = true;
    cfg.htltf_en = true;
    cfg.stbc_htltf2_en = true;
    cfg.ltf_merge_en = true;
    cfg.channel_filter_en = false;
    cfg.manu_scale = false;
    cfg.shift = 0;
    csiPackets = 0;
    csiMean = 0;
    csiVar = 0;
    esp_err_t e1 = esp_wifi_set_csi_config(&cfg);
    esp_err_t e2 = esp_wifi_set_csi_rx_cb(csiCallback, nullptr);
    esp_err_t e3 = esp_wifi_set_csi(true);
    if (e1 != ESP_OK || e2 != ESP_OK || e3 != ESP_OK) {
        fShowResult("CSI RADAR",
                    {"CSI unavailable",
                     "err " + String((int)e1) + "/" + String((int)e2) + "/" + String((int)e3),
                     "Needs associated AP"});
        return;
    }
    Input.resetAll();
    unsigned long lastPing = 0;
    while (true) {
        if (fBackPressed()) break;
        if (millis() - lastPing > 500) {
            lastPing = millis();
            Ping.ping(WiFi.gatewayIP(), 1); // traffic to elicit CSI
        }
        float score = sqrtf(csiVar);
        int bar = constrain((int)(score * 6), 0, 100);
        std::vector<String> lines = {
            "AP: " + WiFi.SSID(),
            "CSI pkts: " + String((unsigned long)csiPackets),
            String("Motion: ") + (csiPackets < 20 ? "calibrating"
                                  : score > 6 ? "MOVEMENT"
                                  : score > 2.5f ? "presence?"
                                                 : "still"),
            "Score: " + String(score, 1),
        };
        fShowStatus("CSI RADAR", lines);
        u8g2.drawFrame(2, 58, 104, 5);
        if (bar > 0) u8g2.drawBox(3, 59, bar, 3);
        u8g2.sendBuffer();
        delay(120);
    }
    esp_wifi_set_csi(false);
    esp_wifi_set_csi_rx_cb(nullptr, nullptr);
    runningApp = false;
}

// ------------------------------------------------------------------
// 2. ISS Tracker (Caxias do Sul reference)
// ------------------------------------------------------------------
static bool jsonFloat(const String &body, const char *key, float &out) {
    int idx = body.indexOf(key);
    if (idx < 0) return false;
    int colon = body.indexOf(':', idx);
    if (colon < 0) return false;
    out = body.substring(colon + 1).toFloat();
    return true;
}

void reaperIssLoop() {
    if (!fEnsureWifi("ISS TRACKER")) return;
    fShowStatus("ISS TRACKER", {"Fetching ISS..."});
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(8000);
    std::vector<String> lines;
    if (!http.begin(client, "https://api.wheretheiss.at/v1/satellites/25544")) {
        fShowResult("ISS TRACKER", {"HTTPS init failed"});
        return;
    }
    int code = http.GET();
    if (code != 200) {
        lines.push_back("HTTP " + String(code));
        lines.push_back("API unreachable");
        http.end();
        fShowResult("ISS TRACKER", lines);
        return;
    }
    String body = http.getString();
    http.end();
    float lat = 0, lon = 0, alt = 0, vel = 0;
    if (!jsonFloat(body, "\"latitude\"", lat) || !jsonFloat(body, "\"longitude\"", lon)) {
        fShowResult("ISS TRACKER", {"Parse failed", body.substring(0, 60)});
        return;
    }
    jsonFloat(body, "\"altitude\"", alt);
    jsonFloat(body, "\"velocity\"", vel);
    const float homeLat = -29.1634f, homeLon = -51.1797f;
    const float R = 6371.0f;
    float dLat = (lat - homeLat) * DEG_TO_RAD;
    float dLon = (lon - homeLon) * DEG_TO_RAD;
    float a = sinf(dLat / 2) * sinf(dLat / 2) +
              cosf(homeLat * DEG_TO_RAD) * cosf(lat * DEG_TO_RAD) *
                  sinf(dLon / 2) * sinf(dLon / 2);
    float dist = 2 * R * atan2f(sqrtf(a), sqrtf(1 - a));
    float y = sinf(dLon) * cosf(lat * DEG_TO_RAD);
    float x = cosf(homeLat * DEG_TO_RAD) * sinf(lat * DEG_TO_RAD) -
              sinf(homeLat * DEG_TO_RAD) * cosf(lat * DEG_TO_RAD) * cosf(dLon);
    float bearing = atan2f(y, x) * RAD_TO_DEG;
    if (bearing < 0) bearing += 360;
    const char *dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const char *dir = dirs[((int)((bearing + 22.5f) / 45)) % 8];
    lines.push_back("Lat " + String(lat, 2) + " Lon " + String(lon, 2));
    lines.push_back("Alt " + String((int)alt) + " km");
    lines.push_back("Vel " + String((int)vel) + " km/h");
    lines.push_back("From Caxias:");
    lines.push_back(" " + String((int)dist) + " km " + dir +
                    " (" + String((int)bearing) + " deg)");
    lines.push_back(dist < 2000 ? "Near pass window!" : "Far right now");
    lines.push_back("Reopen to refresh");
    fShowResult("ISS TRACKER", lines);
}

// ------------------------------------------------------------------
// 3. Bit Pirate Lite: I2C scan + GPIO viewer
// ------------------------------------------------------------------
static void i2cScanBus(int sda, int scl, const char *label, std::vector<String> &lines) {
    Wire.begin(sda, scl);
    Wire.setClock(100000);
    int found = 0;
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            char b[24];
            snprintf(b, sizeof(b), "%s 0x%02X", label, addr);
            lines.push_back(b);
            found++;
        }
    }
    if (found == 0) lines.push_back(String(label) + ": none");
    Wire.end();
}

void reaperBitPirateLoop() {
    int sel = fPickFromList("BIT PIRATE", {"I2C Scan", "GPIO Viewer"});
    if (sel < 0) { runningApp = false; return; }
    if (sel == 0) {
        std::vector<String> lines = {"Scanning I2C..."};
        fShowStatus("BIT PIRATE", lines);
        lines.clear();
        i2cScanBus(8, 9, "int SDA8", lines);          // internal bus (keyboard etc.)
        i2cScanBus(PIN_GROVE_A, PIN_GROVE_B, "grove A/B", lines);
        i2cScanBus(PIN_GROVE_B, PIN_GROVE_A, "grove B/A", lines);
        lines.push_back("0x34 = keyboard ctl");
        fShowResult("BIT PIRATE I2C", lines);
        return;
    }
    const int pins[] = {PIN_GROVE_A, PIN_GROVE_B, PIN_CAP_SW0, PIN_CC1101_GDO0};
    const char *names[] = {"G1 grove", "G2 grove", "G13 capSW0", "G15 GDO0"};
    for (int i = 0; i < 4; i++) pinMode(pins[i], INPUT_PULLUP);
    Input.resetAll();
    unsigned long start = millis();
    while (millis() - start < 30000) {
        if (fBackPressed()) break;
        std::vector<String> lines;
        for (int i = 0; i < 4; i++)
            lines.push_back(String(names[i]) + ": " +
                            (digitalRead(pins[i]) ? "HIGH" : "LOW"));
        fShowStatus("GPIO VIEWER", lines);
        delay(100);
    }
    runningApp = false;
}

// ------------------------------------------------------------------
// 4. OUI-SPY: Wi-Fi + BLE vendor inventory
// ------------------------------------------------------------------
void reaperOuiSpyLoop() {
    std::vector<String> lines = {"Scanning WiFi..."};
    fShowStatus("OUI-SPY", lines);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(100);
    int n = WiFi.scanNetworks();
    lines.clear();
    lines.push_back("WiFi APs: " + String(max(n, 0)));
    for (int i = 0; i < n && i < 25; i++) {
        uint8_t *bssid = WiFi.BSSID(i);
        String vendor = fOuiVendor(bssid);
        lines.push_back(WiFi.SSID(i) + " " + String(WiFi.RSSI(i)));
        if (vendor.length()) lines.push_back("  ~" + vendor);
    }
    WiFi.scanDelete();
    fShowStatus("OUI-SPY", lines);
    lines.push_back("Scanning BLE 6s...");
    fShowStatus("OUI-SPY", lines);
    lines.pop_back();
    std::vector<BleDev> devs = fBleScan(6);
    lines.push_back("BLE devices: " + String((int)devs.size()));
    for (auto &d : devs) {
        String label = d.haveName ? d.name : d.addr;
        lines.push_back(label + " " + String(d.rssi));
        String vendor = "";
        uint8_t mac[6];
        if (fParseMacStr(d.addr, mac)) vendor = fOuiVendor(mac);
        if (vendor.length() == 0 && d.haveMfg) vendor = fCompanyName(d.company);
        if (vendor.length()) lines.push_back("  ~" + vendor);
        if (lines.size() > 70) break;
    }
    lines.push_back("~ = possible vendor");
    fShowResult("OUI-SPY", lines);
}

// ------------------------------------------------------------------
// 5. Paxcounter: unique device count, counts only
// ------------------------------------------------------------------
static uint32_t macHash(const uint8_t *mac) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < 6; i++) { h ^= mac[i]; h *= 16777619u; }
    return h;
}

void reaperPaxcounterLoop() {
    std::set<uint32_t> wifiSeen, bleSeen;
    Input.resetAll();
    for (int round = 1; round <= 3; round++) {
        std::vector<String> lines = {
            "Round " + String(round) + "/3",
            "WiFi unique: " + String((int)wifiSeen.size()),
            "BLE unique: " + String((int)bleSeen.size()),
            "BACK stops",
        };
        fShowStatus("PAXCOUNTER", lines);
        WiFi.mode(WIFI_STA);
        WiFi.disconnect();
        delay(80);
        int n = WiFi.scanNetworks();
        for (int i = 0; i < n; i++) {
            uint8_t *b = WiFi.BSSID(i);
            if (b) wifiSeen.insert(macHash(b));
        }
        WiFi.scanDelete();
        if (fBackPressed()) break;
        std::vector<BleDev> devs = fBleScan(5);
        for (auto &d : devs) {
            uint8_t mac[6];
            if (fParseMacStr(d.addr, mac)) bleSeen.insert(macHash(mac));
        }
        if (fBackPressed()) break;
    }
    int total = (int)wifiSeen.size() + (int)bleSeen.size();
    fShowResult("PAXCOUNTER",
                {"WiFi unique: " + String((int)wifiSeen.size()),
                 "BLE unique: " + String((int)bleSeen.size()),
                 "Total devices: " + String(total),
                 "People estimate is",
                 "rough: 1-2 dev/person",
                 "Counts only, no MACs",
                 "stored"});
}

// ------------------------------------------------------------------
// 6. BLE Collector: scan + optional SD CSV (no MAC addresses)
// ------------------------------------------------------------------
void reaperBleCollectorLoop() {
    fShowStatus("BLE COLLECTOR", {"Scanning 8s..."});
    std::vector<BleDev> devs = fBleScan(8);
    std::vector<String> lines;
    lines.push_back(String((int)devs.size()) + " devices");
    for (auto &d : devs) {
        String label = d.haveName ? d.name : "(no name)";
        String comp = d.haveMfg ? fCompanyName(d.company) : "";
        lines.push_back(label + " " + String(d.rssi));
        if (comp.length()) lines.push_back("  " + comp);
        if (lines.size() > 60) break;
    }
    int sel = fPickFromList("BLE COLLECTOR", {"Save CSV to SD", "Just view"});
    if (sel == 0) {
        SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_SD_CS);
        if (!SD.begin(PIN_SD_CS, SPI)) {
            lines.push_back("SD not mounted");
        } else {
            bool exists = SD.exists("/reaper_ble.csv");
            File f = SD.open("/reaper_ble.csv", FILE_APPEND);
            if (!f) {
                lines.push_back("Open CSV failed");
            } else {
                if (!exists) f.println("uptime_ms,name,rssi,company");
                for (auto &d : devs) {
                    String name = d.haveName ? d.name : "";
                    name.replace(",", " ");
                    f.printf("%lu,%s,%d,%s\n", (unsigned long)millis(),
                             name.c_str(), d.rssi,
                             d.haveMfg ? fCompanyName(d.company).c_str() : "");
                }
                f.close();
                lines.push_back("Saved /reaper_ble.csv");
                lines.push_back("(no MAC addresses)");
            }
        }
    }
    if (sel < 0) { runningApp = false; return; }
    fShowResult("BLE COLLECTOR", lines);
}

// ------------------------------------------------------------------
// 7. GhostBLE Lite: BLE privacy posture + tracker signatures
// ------------------------------------------------------------------
void reaperGhostBleLoop() {
    fShowStatus("GHOSTBLE", {"Scanning 8s..."});
    std::vector<BleDev> devs = fBleScan(8);
    int named = 0, mfg = 0, randomized = 0;
    std::vector<String> flags;
    for (auto &d : devs) {
        if (d.haveName) named++;
        if (d.haveMfg) mfg++;
        uint8_t mac[6];
        if (fParseMacStr(d.addr, mac) && (mac[0] & 0x02)) randomized++;
        String low = d.name;
        low.toLowerCase();
        String svc = d.svcUuid;
        svc.toLowerCase();
        if (low.indexOf("flipper") >= 0)
            flags.push_back("?Flipper " + String(d.rssi));
        if (low.indexOf("ray-ban") >= 0 || low.indexOf("rayban") >= 0 ||
            low.indexOf("meta") >= 0)
            flags.push_back("?Meta glasses " + String(d.rssi));
        if (d.company == 0x004C && d.mfgHex.indexOf("4C0012") >= 0)
            flags.push_back("?AirTag/FindMy " + String(d.rssi));
        if (svc.indexOf("feed") >= 0 || svc.indexOf("feec") >= 0)
            flags.push_back("?Tile " + String(d.rssi));
        if (svc.indexOf("fd5a") >= 0 ||
            (d.company == 0x0075 && low.indexOf("tag") >= 0))
            flags.push_back("?SmartTag " + String(d.rssi));
    }
    std::vector<String> lines;
    lines.push_back("BLE total: " + String((int)devs.size()));
    lines.push_back("Broadcast name: " + String(named));
    lines.push_back("Manufacturer data: " + String(mfg));
    lines.push_back("Randomized MAC: " + String(randomized));
    if (flags.empty()) {
        lines.push_back("No tracker-like");
        lines.push_back("signatures seen");
    } else {
        lines.push_back("Possible trackers:");
        for (auto &f : flags) lines.push_back(" " + f);
    }
    lines.push_back("? = possible, verify");
    fShowResult("GHOSTBLE", lines);
}

// ------------------------------------------------------------------
// 8. RF Spectrum: CC1101 RSSI sweep across its three bands
// ------------------------------------------------------------------
void reaperRfSpectrumLoop() {
    if (!ccInit()) {
        fShowResult("RF SPECTRUM",
                    {"CC1101 not detected", "Attach the Cap", "CS=G5 GDO0=G15"});
        return;
    }
    // 39 sweep points: 300-348, 387-464, 779-928 MHz
    float freqs[39];
    int idx = 0;
    for (int i = 0; i < 13; i++) freqs[idx++] = 300.0f + i * 4.0f;
    for (int i = 0; i < 13; i++) freqs[idx++] = 387.0f + i * 6.4f;
    for (int i = 0; i < 13; i++) freqs[idx++] = 779.0f + i * 12.4f;
    int peak[39];
    for (int i = 0; i < 39; i++) peak[i] = -120;
    Input.resetAll();
    while (true) {
        if (fBackPressed()) break;
        int bestIdx = 0;
        for (int i = 0; i < 39; i++) {
            ccSetFreqMHz(freqs[i]);
            delay(3);
            int r = ccRssiDbm();
            if (r > peak[i]) peak[i] = r;
            if (peak[i] > peak[bestIdx]) bestIdx = i;
        }
        u8g2.clearBuffer();
        UiTheme::drawHeader(u8g2, "RF SPECTRUM", "REAPER");
        u8g2.setFont(u8g2_font_5x7_tr);
        u8g2.drawStr(2, 24, "315");
        u8g2.drawStr(42, 24, "433");
        u8g2.drawStr(82, 24, "868/915");
        for (int i = 0; i < 39; i++) {
            int h = constrain((peak[i] + 110) * 30 / 70, 1, 30);
            u8g2.drawBox(2 + i * 3, 58 - h, 2, h);
        }
        u8g2.drawHLine(0, 59, 128);
        char buf[32];
        snprintf(buf, sizeof(buf), "peak %dMHz %ddBm",
                 (int)freqs[bestIdx], peak[bestIdx]);
        u8g2.setFont(u8g2_font_6x10_tr);
        // peak text goes in header area below band labels is crowded;
        // draw it over the graph top-left instead
        u8g2.drawStr(2, 34, buf);
        u8g2.sendBuffer();
    }
    ccStrobe(0x36); // SIDLE
    runningApp = false;
}

// ------------------------------------------------------------------
// 9. RTL433 Lite: 433.92 MHz OOK activity/pulse monitor (no decode)
// ------------------------------------------------------------------
void reaperRtl433Loop() {
    if (!ccInit()) {
        fShowResult("RTL433 LITE",
                    {"CC1101 not detected", "Attach the Cap", "CS=G5 GDO0=G15"});
        return;
    }
    // Async serial OOK: demodulated data out on GDO0
    ccWriteReg(0x12, 0x30); // MDMCFG2: ASK/OOK, no sync
    ccWriteReg(0x08, 0x30); // PKTCTRL0: async serial format
    ccWriteReg(0x02, 0x0D); // IOCFG0: serial data output
    ccWriteReg(0x10, 0xF6); // MDMCFG4
    ccWriteReg(0x11, 0x83); // MDMCFG3
    ccSetFreqMHz(433.92f);
    pinMode(PIN_CC1101_GDO0, INPUT);
    Input.resetAll();
    unsigned long start = millis();
    unsigned long pulses = 0;
    unsigned long widthSum = 0;
    unsigned long lastWidth = 0;
    int prev = digitalRead(PIN_CC1101_GDO0);
    unsigned long riseAt = micros();
    unsigned long lastDraw = 0;
    while (millis() - start < 60000) {
        if (fBackPressed()) break;
        int now = digitalRead(PIN_CC1101_GDO0);
        if (now && !prev) {
            riseAt = micros();
        } else if (!now && prev) {
            lastWidth = micros() - riseAt;
            if (lastWidth > 40 && lastWidth < 20000) {
                pulses++;
                widthSum += lastWidth;
            }
        }
        prev = now;
        if (millis() - lastDraw > 250) {
            lastDraw = millis();
            unsigned long secs = (millis() - start) / 1000;
            std::vector<String> lines = {
                "433.92 MHz OOK",
                "RSSI: " + String(ccRssiDbm()) + " dBm",
                "Pulses: " + String(pulses),
                "Rate: " + String(secs ? pulses / secs : 0) + "/s",
                "Avg width: " +
                    String(pulses ? (int)(widthSum / pulses) : 0) + " us",
                "Activity monitor only",
                "BACK exits",
            };
            fShowStatus("RTL433 LITE", lines);
        }
    }
    ccStrobe(0x36); // SIDLE
    runningApp = false;
}

// ------------------------------------------------------------------
// 10. Logic Analyzer Lite: Grove/Cap digital waveform history
// ------------------------------------------------------------------
void reaperLogicAnalyzerLoop() {
    const int pins[] = {PIN_GROVE_A, PIN_GROVE_B, PIN_CAP_SW0, PIN_CC1101_GDO0};
    const char *names[] = {"G1", "G2", "G13", "G15"};
    for (int i = 0; i < 4; i++) pinMode(pins[i], INPUT_PULLUP);
    static uint8_t hist[4][100];
    memset(hist, 0, sizeof(hist));
    Input.resetAll();
    unsigned long start = millis();
    while (millis() - start < 60000) {
        if (fBackPressed()) break;
        for (int ch = 0; ch < 4; ch++) {
            memmove(&hist[ch][0], &hist[ch][1], 99);
            hist[ch][99] = digitalRead(pins[ch]) ? 1 : 0;
        }
        u8g2.clearBuffer();
        UiTheme::drawHeader(u8g2, "LOGIC ANALYZER", "REAPER");
        u8g2.setFont(u8g2_font_5x7_tr);
        for (int ch = 0; ch < 4; ch++) {
            int yBase = 26 + ch * 10;
            u8g2.drawStr(0, yBase, names[ch]);
            for (int x = 0; x < 100; x++) {
                int y = yBase - (hist[ch][x] ? 6 : 0);
                u8g2.drawPixel(24 + x, y);
                if (x > 0 && hist[ch][x] != hist[ch][x - 1])
                    u8g2.drawVLine(24 + x, yBase - 6, 7);
            }
        }
        u8g2.sendBuffer();
        delay(20);
    }
    runningApp = false;
}

// ------------------------------------------------------------------
// 11. ChimeraBLE Lite: BLE scan + own single REAPER beacon
// ------------------------------------------------------------------
void reaperChimeraBleLoop() {
    fShowStatus("CHIMERABLE", {"Scanning 6s..."});
    std::vector<BleDev> devs = fBleScan(6);
    int sel = fPickFromList("CHIMERABLE",
                            {"Advertise REAPER", "Just view scan"});
    std::vector<String> lines;
    lines.push_back("BLE seen: " + String((int)devs.size()));
    for (auto &d : devs) {
        lines.push_back((d.haveName ? d.name : d.addr) + " " + String(d.rssi));
        if (lines.size() > 30) break;
    }
    if (sel < 0) { runningApp = false; return; }
    if (sel == 1) {
        fShowResult("CHIMERABLE", lines);
        return;
    }
    BLEDevice::init("REAPER");
    BLEAdvertising *adv = BLEDevice::getAdvertising();
    BLEAdvertisementData data;
    data.setName("REAPER");
    data.setFlags(0x06); // LE general discoverable, no BR/EDR
    adv->setAdvertisementData(data);
    adv->setScanResponse(true);
    adv->start();
    Input.resetAll();
    unsigned long start = millis();
    while (millis() - start < 60000) {
        if (fBackPressed()) break;
        std::vector<String> view = {
            "Advertising: REAPER",
            "Single own beacon",
            "Elapsed: " + String((millis() - start) / 1000) + "s",
            "BACK stops",
        };
        fShowStatus("CHIMERABLE", view);
        delay(200);
    }
    adv->stop();
    BLEDevice::deinit(false);
    runningApp = false;
}

// ------------------------------------------------------------------
// 12. NFC Info: Cap ST25R3916 detection (SPI), read-only status.
// The Cap NFC chip is an ST25R3916 on SPI (CS=G6, IRQ=G4), not a
// PN532 on I2C, so UID reading needs the full ISO14443A stack;
// this module reports chip identity/status honestly.
// ------------------------------------------------------------------
static uint8_t st25ReadReg(uint8_t addr) {
    SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE1));
    digitalWrite(PIN_NFC_CS, LOW);
    delayMicroseconds(5);
    SPI.transfer(0x40 | (addr & 0x3F)); // read mode
    uint8_t v = SPI.transfer(0x00);
    digitalWrite(PIN_NFC_CS, HIGH);
    SPI.endTransaction();
    return v;
}

void reaperNfcInfoLoop() {
    capPowerOn();
    pinMode(PIN_NFC_CS, OUTPUT);
    digitalWrite(PIN_NFC_CS, HIGH);
    pinMode(PIN_NFC_IRQ, INPUT);
    SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_NFC_CS);
    uint8_t icId = st25ReadReg(0x3F); // IC identity register
    uint8_t ioCfg = st25ReadReg(0x00);
    bool st25 = (icId & 0xF8) == 0x28; // ic_type 00101 = ST25R3916 family
    std::vector<String> lines;
    char buf[32];
    snprintf(buf, sizeof(buf), "ST25 ID reg: 0x%02X", icId);
    lines.push_back(buf);
    snprintf(buf, sizeof(buf), "IO cfg reg: 0x%02X", ioCfg);
    lines.push_back(buf);
    lines.push_back(String("IRQ G4: ") +
                    (digitalRead(PIN_NFC_IRQ) ? "HIGH" : "LOW"));
    if (st25) {
        lines.push_back("ST25R3916 detected");
        lines.push_back("Cap NFC present");
    } else {
        lines.push_back("ST25 not confirmed");
        lines.push_back("Attach the Cap");
    }
    // PN532-on-I2C check for external Grove readers
    Wire.begin(8, 9);
    Wire.beginTransmission(0x24);
    bool pn532 = Wire.endTransmission() == 0;
    Wire.end();
    lines.push_back(String("PN532 I2C: ") + (pn532 ? "found 0x24" : "not found"));
    lines.push_back("Read-only status");
    lines.push_back("No write/emulation");
    fShowResult("NFC INFO", lines);
}
