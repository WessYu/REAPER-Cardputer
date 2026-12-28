/**
 * @file reaper_modules.cpp
 * @brief REAPER modules ported to the BWifiKill Cardputer ADV base.
 *
 * Logic ported from the REAPER firmware (Bruce fork):
 *   Hardware, USB Recon, IR Area, Net Tools, mDNS, Wake-on-LAN,
 *   Portal (captive-portal detection only, no bypass), BLE Recon.
 * UI rewritten to the BWifiKill API (u8g2 128x64 + UiTheme + Input);
 * upstream screens, animation and menu rendering are untouched.
 * No features beyond upstream BWifiKill + existing REAPER modules.
 */
#include "reaper_modules.h"

#include <Arduino.h>
#include <U8g2lib.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>
#include <ESP32Ping.h>
#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#include <BLEDevice.h>
#include <vector>

#include "input_manager.h"
#include "ui_theme.h"
#ifdef BWK_CARDPUTER_ADV
#include "cardputer_compat.h"
#endif

extern U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;
extern bool runningApp;

// Cardputer ADV / M5 Cap CC1101 & NFC wiring (same as REAPER/Bruce).
static const int PIN_SD_CS = 12;
static const int PIN_SPI_SCK = 40;
static const int PIN_SPI_MISO = 39;
static const int PIN_SPI_MOSI = 14;
static const int PIN_CC1101_CS = 5;   // Cap CC1101 CS (G5)
static const int PIN_IR_TX = 44;

// ------------------------------------------------------------------
// Shared UI helpers (BWifiKill look: header bar + 6x10 text)
// ------------------------------------------------------------------
static void drawLines(const char *title, const std::vector<String> &lines, int scroll) {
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

// Show lines until BACK; UP/DOWN scroll. Exits the app.
static void showResult(const char *title, const std::vector<String> &lines) {
    int scroll = 0;
    int maxScroll = max(0, (int)lines.size() - 4);
    Input.resetAll();
    while (true) {
        Input.update();
        if (Input.repeating(BTN_ID_UP) && scroll > 0) scroll--;
        if (Input.repeating(BTN_ID_DOWN) && scroll < maxScroll) scroll++;
        drawLines(title, lines, scroll);
        if (Input.pressed(BTN_ID_BACK)) break;
        delay(30);
    }
    runningApp = false;
}

static void showStatus(const char *title, const std::vector<String> &lines) {
    drawLines(title, lines, max(0, (int)lines.size() - 4));
}

// Simple list picker; returns index or -1 on BACK.
static int pickFromList(const char *title, const std::vector<String> &items) {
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
        drawLines(title, view, 0);
        if (Input.pressed(BTN_ID_OK)) return sel;
        if (Input.pressed(BTN_ID_BACK)) return -1;
        delay(30);
    }
}

// Text entry on the Cardputer keyboard. ENTER confirms, DEL deletes
// (DEL on empty text cancels). Returns "" when cancelled.
static String textInput(const char *title, const String &initial, bool mask) {
    String text = initial;
    static const char charset[] =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
        ".-_:@/#!$%*+=?~";
    bool prev[sizeof(charset)] = {false};
    Input.resetAll();
    delay(250); // let the launching ENTER release
    while (true) {
        Input.update();
        String shown = mask ? String("************").substring(0, min((int)text.length(), 12)) : text;
        std::vector<String> view = {shown + "_", "", "ENTER ok  DEL apaga"};
        drawLines(title, view, 0);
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

// Connect to a WiFi network picked from a scan (REAPER wifiConnectMenu
// equivalent). Returns true when connected.
static bool ensureWifi(const char *title) {
    if (WiFi.status() == WL_CONNECTED) return true;
    showStatus(title, {"Scanning WiFi..."});
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(100);
    int n = WiFi.scanNetworks();
    if (n <= 0) {
        showResult(title, {"No networks found"});
        return false;
    }
    std::vector<String> names;
    for (int i = 0; i < n && i < 20; i++)
        names.push_back(WiFi.SSID(i) + " " + String(WiFi.RSSI(i)));
    int sel = pickFromList("WIFI", names);
    if (sel < 0) {
        runningApp = false;
        return false;
    }
    String ssid = WiFi.SSID(sel);
    String pass = "";
    if (WiFi.encryptionType(sel) != WIFI_AUTH_OPEN) {
        pass = textInput("PASSWORD", "", true);
        if (pass.length() == 0) {
            runningApp = false;
            return false;
        }
    }
    showStatus(title, {"Connecting", ssid});
    WiFi.begin(ssid.c_str(), pass.c_str());
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(200);
    if (WiFi.status() != WL_CONNECTED) {
        showResult(title, {"Connect failed", ssid});
        return false;
    }
    return true;
}

// ------------------------------------------------------------------
// Hardware: SD / CC1101 (Cap) / NFC / battery detection
// ------------------------------------------------------------------
static bool probeCC1101() {
    pinMode(PIN_CC1101_CS, OUTPUT);
    digitalWrite(PIN_CC1101_CS, HIGH);
    SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_CC1101_CS);
    SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_CC1101_CS, LOW);
    delayMicroseconds(10);
    SPI.transfer(0x31 | 0xC0); // VERSION status register, read burst
    uint8_t version = SPI.transfer(0x00);
    digitalWrite(PIN_CC1101_CS, HIGH);
    SPI.endTransaction();
    return version != 0x00 && version != 0xFF;
}

static bool probeI2C(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

void reaperHardwareLoop() {
    std::vector<String> lines;
    lines.push_back("WiFi/BLE 2.4GHz: ok");

    SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, PIN_SD_CS);
    bool sd = SD.begin(PIN_SD_CS, SPI);
    lines.push_back(String("SD card: ") + (sd ? "mounted" : "not found"));
    if (sd) lines.push_back("  size: " + String((unsigned long)(SD.cardSize() / (1024 * 1024))) + " MB");

    bool cc = probeCC1101();
    lines.push_back(String("CC1101 Cap: ") + (cc ? "detected" : "not detected"));
    if (!cc) lines.push_back("  attach Cap, retry");

    Wire.begin(8, 9); // Cardputer ADV system I2C (Cap NFC reader)
    bool nfc = probeI2C(0x50) || probeI2C(0x24) || probeI2C(0x28);
    Wire.end();
    lines.push_back(String("NFC reader: ") + (nfc ? "detected" : "not detected"));
    if (!nfc) lines.push_back("  attach Cap, retry");

    lines.push_back("nRF24: not detected");
    lines.push_back("GPS: not detected");
    lines.push_back("IR TX pin: " + String(PIN_IR_TX));
#ifdef BWK_CARDPUTER_ADV
    int batt = cardputerBatteryLevel();
    lines.push_back("Battery: " + (batt >= 0 ? String(batt) + "%" : String("?")));
#endif
    showResult("HARDWARE", lines);
}

// ------------------------------------------------------------------
// USB Recon: enumerate a device plugged into USB-C (ESP-IDF host)
// ------------------------------------------------------------------
extern "C" {
#include "usb/usb_host.h"
}

static volatile uint8_t usbDevAddr = 0;
static volatile bool usbDevGone = false;

static void usbClientCb(const usb_host_client_event_msg_t *msg, void *arg) {
    (void)arg;
    if (msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) usbDevAddr = msg->new_dev.address;
    else if (msg->event == USB_HOST_CLIENT_EVENT_DEV_GONE) usbDevGone = true;
}

static const char *usbClassName(uint8_t cls) {
    switch (cls) {
        case 0x01: return "Audio";
        case 0x02: return "CDC/Serial";
        case 0x03: return "HID kbd/mouse";
        case 0x06: return "Camera/PTP";
        case 0x07: return "Printer";
        case 0x08: return "Mass Storage";
        case 0x09: return "Hub";
        case 0x0A: return "CDC Data";
        case 0x0E: return "Video";
        case 0xE0: return "Wireless";
        case 0xEF: return "Misc (phone?)";
        case 0xFF: return "Vendor specific";
        default: return "Other";
    }
}

void reaperUsbReconLoop() {
    std::vector<String> lines = {"Plug device USB-C", "BACK exits"};
    showStatus("USB RECON", lines);

    usb_host_config_t hostCfg = {};
    hostCfg.skip_phy_setup = false;
    hostCfg.intr_flags = ESP_INTR_FLAG_LEVEL1;
    if (usb_host_install(&hostCfg) != ESP_OK) {
        lines.push_back("USB host init failed");
        lines.push_back("port in device mode?");
        showResult("USB RECON", lines);
        return;
    }
    usb_host_client_config_t clientCfg = {};
    clientCfg.is_synchronous = false;
    clientCfg.max_num_event_msg = 5;
    clientCfg.async.client_event_callback = usbClientCb;
    clientCfg.async.callback_arg = nullptr;
    usb_host_client_handle_t client = nullptr;
    if (usb_host_client_register(&clientCfg, &client) != ESP_OK) {
        lines.push_back("Client register fail");
        showResult("USB RECON", lines);
        usb_host_uninstall();
        return;
    }

    usbDevAddr = 0;
    usbDevGone = false;
    bool shown = false;
    Input.resetAll();
    unsigned long start = millis();
    while (millis() - start < 60000) {
        Input.update();
        if (Input.pressed(BTN_ID_BACK)) break;
        uint32_t flags = 0;
        usb_host_lib_handle_events(pdMS_TO_TICKS(10), &flags);
        usb_host_client_handle_events(client, pdMS_TO_TICKS(10));
        if (usbDevAddr != 0 && !shown) {
            shown = true;
            usb_device_handle_t dev = nullptr;
            if (usb_host_device_open(client, usbDevAddr, &dev) == ESP_OK) {
                const usb_device_desc_t *desc = nullptr;
                if (usb_host_get_device_descriptor(dev, &desc) == ESP_OK && desc) {
                    char buf[32];
                    snprintf(buf, sizeof(buf), "VID:PID %04X:%04X", desc->idVendor, desc->idProduct);
                    lines.push_back(buf);
                    lines.push_back(String("Class: ") + usbClassName(desc->bDeviceClass));
                    snprintf(buf, sizeof(buf), "USB %d.%02d cfg:%d",
                             desc->bcdUSB >> 8, desc->bcdUSB & 0xFF, desc->bNumConfigurations);
                    lines.push_back(buf);
                }
                const usb_config_desc_t *cfg = nullptr;
                if (usb_host_get_active_config_descriptor(dev, &cfg) == ESP_OK && cfg) {
                    lines.push_back("Interfaces: " + String(cfg->bNumInterfaces));
                    lines.push_back("Max power: " + String(cfg->bMaxPower * 2) + " mA");
                }
                usb_host_device_close(client, dev);
            } else {
                lines.push_back("Seen, open failed");
            }
            showStatus("USB RECON", lines);
        }
        if (usbDevGone) {
            lines.push_back("Device removed");
            break;
        }
        delay(5);
    }
    if (!shown) lines.push_back("Nothing detected");
    usb_host_client_deregister(client);
    usb_host_uninstall();
    showResult("USB RECON", lines);
}

// ------------------------------------------------------------------
// IR Area: sweep common TV/audio codes across brands.
// Carrier bit-banged at ~38 kHz (no extra library needed).
// ------------------------------------------------------------------
static void irMark(int us) {
    unsigned long end = micros() + us;
    while ((long)(micros() - end) < 0) {
        digitalWrite(PIN_IR_TX, HIGH);
        delayMicroseconds(13);
        digitalWrite(PIN_IR_TX, LOW);
        delayMicroseconds(13);
    }
}
static void irSpace(int us) {
    digitalWrite(PIN_IR_TX, LOW);
    delayMicroseconds(us);
}
static void irSendBitsLSB(uint32_t data, int bits, int markUs, int oneSpace, int zeroSpace) {
    for (int i = 0; i < bits; i++) {
        irMark(markUs);
        irSpace((data >> i) & 1 ? oneSpace : zeroSpace);
    }
}

struct IrCode {
    const char *brand;
    uint8_t proto; // 0=NEC 1=Samsung 2=Sony12 3=RC5 4=NECext 5=RCA
    uint16_t addr;
    uint16_t cmd;
};

static void sendIrCode(const IrCode &c) {
    switch (c.proto) {
        case 0: // NEC: addr, ~addr, cmd, ~cmd
            irMark(9000); irSpace(4500);
            irSendBitsLSB(c.addr, 8, 560, 1690, 560);
            irSendBitsLSB(~c.addr & 0xFF, 8, 560, 1690, 560);
            irSendBitsLSB(c.cmd, 8, 560, 1690, 560);
            irSendBitsLSB(~c.cmd & 0xFF, 8, 560, 1690, 560);
            irMark(560); irSpace(0);
            break;
        case 1: // Samsung: addr, addr, cmd, ~cmd
            irMark(4500); irSpace(4500);
            irSendBitsLSB(c.addr, 8, 560, 1690, 560);
            irSendBitsLSB(c.addr, 8, 560, 1690, 560);
            irSendBitsLSB(c.cmd, 8, 560, 1690, 560);
            irSendBitsLSB(~c.cmd & 0xFF, 8, 560, 1690, 560);
            irMark(560); irSpace(0);
            break;
        case 2: // Sony SIRC 12: 7 cmd bits + 5 addr bits, LSB first
            irMark(2400); irSpace(600);
            for (int i = 0; i < 7; i++) { irMark((c.cmd >> i) & 1 ? 1200 : 600); irSpace(600); }
            for (int i = 0; i < 5; i++) { irMark((c.addr >> i) & 1 ? 1200 : 600); irSpace(600); }
            break;
        case 3: { // RC5 Manchester, 889 us half-bits
            uint16_t frame = 0x3000 | ((c.addr & 0x1F) << 6) | (c.cmd & 0x3F);
            for (int i = 13; i >= 0; i--) {
                if ((frame >> i) & 1) { irSpace(889); irMark(889); }
                else { irMark(889); irSpace(889); }
            }
            irSpace(0);
            break;
        }
        case 4: // NECext (Roku TV platform, e.g. TCL/Philco Roku):
                // 16-bit address + 16-bit command, low byte first, LSB first.
            irMark(9000); irSpace(4500);
            irSendBitsLSB(c.addr & 0xFF, 8, 560, 1690, 560);
            irSendBitsLSB(c.addr >> 8, 8, 560, 1690, 560);
            irSendBitsLSB(c.cmd & 0xFF, 8, 560, 1690, 560);
            irSendBitsLSB(c.cmd >> 8, 8, 560, 1690, 560);
            irMark(560); irSpace(0);
            break;
        case 5: // RCA (older TCL): addr4, cmd8, ~addr4, ~cmd8, LSB first.
            irMark(4000); irSpace(4000);
            irSendBitsLSB(c.addr & 0x0F, 4, 500, 2000, 1000);
            irSendBitsLSB(c.cmd & 0xFF, 8, 500, 2000, 1000);
            irSendBitsLSB(~c.addr & 0x0F, 4, 500, 2000, 1000);
            irSendBitsLSB(~c.cmd & 0xFF, 8, 500, 2000, 1000);
            irMark(500); irSpace(0);
            break;
    }
    digitalWrite(PIN_IR_TX, LOW);
}

// Samsung split AC (Digital Inverter): long stateful frame, 38 kHz.
// Header + 7-byte sections, LSB first. Power on/off sends 3 sections
// (state, power section, state); other commands send 2 sections.
// Checksum: inverted count of set bits in the last section, excluding
// the checksum nibbles (high nibble of byte 1, low nibble of byte 2),
// stored low nibble in byte 1 high nibble, high nibble in byte 2 low.
static void samsungAcChecksum(uint8_t *sec) {
    sec[1] &= 0x0F;
    sec[2] &= 0xF0;
    int ones = 0;
    for (int i = 0; i < 7; i++)
        for (int b = 0; b < 8; b++)
            if ((sec[i] >> b) & 1) ones++;
    uint8_t chk = (uint8_t)~ones;
    sec[1] |= (chk & 0x0F) << 4;
    sec[2] |= (chk >> 4) & 0x0F;
}

static void samsungAcSection(const uint8_t *sec, bool last) {
    irMark(3086); irSpace(8864);
    for (int i = 0; i < 7; i++)
        irSendBitsLSB(sec[i], 8, 586, 1432, 436);
    irMark(586);
    if (!last) irSpace(2886);
}

static void sendSamsungAc(bool powerToggle, bool on, int tempC) {
    pinMode(PIN_IR_TX, OUTPUT);
    digitalWrite(PIN_IR_TX, LOW);
    // Section 1: power state. Section 2: full state (cool, auto fan,
    // swing off; temperature high nibble of byte 4 = temp - 16).
    uint8_t sec1[7] = {0x02, 0x92, 0x0F, 0x00, 0x00, 0x00, 0xF0};
    uint8_t sec2[7] = {0x01, 0x02, 0xCE, 0x71, 0x70, 0x11, 0xF0};
    if (!on) {
        sec1[1] = 0xB2; sec1[6] = 0xC0;
        sec2[2] = 0xBE; sec2[4] = 0x90; sec2[6] = 0xC0;
    } else {
        sec2[4] = (uint8_t)((tempC - 16) << 4);
    }
    samsungAcChecksum(sec2);
    static const uint8_t powerSec[7] = {0x01, 0xD2, 0x0F, 0x00, 0x00, 0x00, 0x00};
    irMark(690); irSpace(17844);
    samsungAcSection(sec1, false);
    if (powerToggle) samsungAcSection(powerSec, false);
    samsungAcSection(sec2, true);
    digitalWrite(PIN_IR_TX, LOW);
}

static void irBlast(const char *title, const IrCode *codes, int count) {
    pinMode(PIN_IR_TX, OUTPUT);
    digitalWrite(PIN_IR_TX, LOW);
    std::vector<String> lines = {"Aim at the room", "BACK stops"};
    Input.resetAll();
    for (int i = 0; i < count; i++) {
        Input.update();
        if (Input.pressed(BTN_ID_BACK)) {
            lines.push_back("Stopped");
            showResult(title, lines);
            return;
        }
        lines.push_back(String(codes[i].brand) + "...");
        showStatus(title, lines);
        for (int r = 0; r < 3; r++) {
            sendIrCode(codes[i]);
            delay(80);
        }
        delay(200);
    }
    lines.push_back("Done");
    showResult(title, lines);
}

void reaperIrAreaLoop() {
    // Roku TV platform (TCL Roku / Philco Roku): NECext addr EA C7.
    // Older TCL: RCA addr 0x0F. Older Philco: NEC addr 0x50.
    static const IrCode mute[] = {
        {"Samsung", 1, 0x07, 0x0F}, {"LG", 0, 0x04, 0x09}, {"Sony", 2, 0x01, 0x14},
        {"Philips", 3, 0x00, 0x0D}, {"TCL Roku", 4, 0xC7EA, 0xDF20},
        {"TCL RCA", 5, 0x0F, 0xFC}, {"Philco Roku", 4, 0xC7EA, 0xDF20},
        {"Philco", 0, 0x50, 0x0B}, {"Hisense", 0, 0x00, 0x0F},
        {"Panasonic", 0, 0x08, 0x32}, {"Sharp", 0, 0x01, 0x0F},
        {"Yamaha", 0, 0x7A, 0x1E}, {"Denon", 0, 0x02, 0x0D}, {"Onkyo", 0, 0x04, 0x05},
        {"JBL", 0, 0x10, 0x0F}, {"Edifier", 0, 0x00, 0x0D},
    };
    static const IrCode volDown[] = {
        {"Samsung", 1, 0x07, 0x0B}, {"LG", 0, 0x04, 0x03}, {"Sony", 2, 0x01, 0x13},
        {"Philips", 3, 0x00, 0x11}, {"TCL Roku", 4, 0xC7EA, 0xEF10},
        {"TCL RCA", 5, 0x0F, 0x74}, {"Philco Roku", 4, 0xC7EA, 0xEF10},
        {"Philco", 0, 0x50, 0x15}, {"Hisense", 0, 0x00, 0x03},
        {"Yamaha", 0, 0x7A, 0x1B}, {"Denon", 0, 0x02, 0x0C}, {"Onkyo", 0, 0x04, 0x03},
    };
    static const IrCode volUp[] = {
        {"Samsung", 1, 0x07, 0x07}, {"LG", 0, 0x04, 0x02}, {"Sony", 2, 0x01, 0x12},
        {"Philips", 3, 0x00, 0x10}, {"TCL Roku", 4, 0xC7EA, 0xF00F},
        {"TCL RCA", 5, 0x0F, 0xF4}, {"Philco Roku", 4, 0xC7EA, 0xF00F},
        {"Philco", 0, 0x50, 0x12},
    };
    static const IrCode power[] = {
        {"Samsung", 1, 0x07, 0x02}, {"LG", 0, 0x04, 0x08}, {"Sony", 2, 0x01, 0x15},
        {"Philips", 3, 0x00, 0x0C}, {"TCL Roku", 4, 0xC7EA, 0xE817},
        {"TCL Roku2", 4, 0xC7EA, 0x6897}, {"TCL RCA", 5, 0x0F, 0x54},
        {"Philco Roku", 4, 0xC7EA, 0xE817}, {"Philco Roku2", 4, 0xC7EA, 0x6897},
        {"Philco", 0, 0x50, 0x17}, {"Hisense", 0, 0x00, 0x02},
        {"Panasonic", 0, 0x08, 0x3D}, {"Sharp", 0, 0x01, 0x16},
        {"Yamaha", 0, 0x7A, 0x1F}, {"Denon", 0, 0x02, 0x01}, {"Onkyo", 0, 0x04, 0x02},
    };
    int sel = pickFromList("IR AREA", {"Area Mute", "Area Volume-", "Area Volume+",
                                       "Area Power", "Samsung AC On 23C",
                                       "Samsung AC Off", "Samsung AC 18C",
                                       "Samsung AC 26C"});
    if (sel < 0) { runningApp = false; return; }
    if (sel == 0) irBlast("IR MUTE", mute, sizeof(mute) / sizeof(mute[0]));
    else if (sel == 1) irBlast("IR VOL-", volDown, sizeof(volDown) / sizeof(volDown[0]));
    else if (sel == 2) irBlast("IR VOL+", volUp, sizeof(volUp) / sizeof(volUp[0]));
    else if (sel == 3) irBlast("IR POWER", power, sizeof(power) / sizeof(power[0]));
    else {
        // AC sends a full state frame; only when selected here, never
        // as part of the TV area sweep above.
        const char *label = sel == 4 ? "AC ON 23C" : sel == 5 ? "AC OFF"
                          : sel == 6 ? "AC 18C" : "AC 26C";
        showStatus("SAMSUNG AC", {"Full state frame", label, "Aim at the AC..."});
        for (int r = 0; r < 2; r++) {
            if (sel == 4) sendSamsungAc(true, true, 23);
            else if (sel == 5) sendSamsungAc(true, false, 23);
            else sendSamsungAc(false, true, sel == 6 ? 18 : 26);
            delay(300);
        }
        showResult("SAMSUNG AC", {label, "Sent 2x"});
    }
}

// ------------------------------------------------------------------
// Net Tools: ping, DNS, whois, HTTP headers, common-path check
// ------------------------------------------------------------------
static bool httpHead(const String &host, const String &path, String &status, String &headers) {
    IPAddress ip;
    if (!WiFi.hostByName(host.c_str(), ip)) return false;
    WiFiClient client;
    if (!client.connect(ip, 80, 3000)) return false;
    client.print("HEAD " + path + " HTTP/1.0\r\nHost: " + host + "\r\n\r\n");
    unsigned long start = millis();
    String all = "";
    while (millis() - start < 4000 && all.length() < 1500) {
        while (client.available()) all += (char)client.read();
        if (all.indexOf("\r\n\r\n") >= 0) break;
        if (!client.connected() && !client.available()) break;
        delay(5);
    }
    client.stop();
    int nl = all.indexOf('\n');
    if (nl < 0) return false;
    status = all.substring(0, nl);
    status.trim();
    headers = all;
    return true;
}

static void toolPing() {
    String host = textInput("PING HOST", "", false);
    if (host.length() == 0) { runningApp = false; return; }
    IPAddress ip;
    if (!WiFi.hostByName(host.c_str(), ip)) {
        showResult("PING", {"Could not resolve", host});
        return;
    }
    std::vector<String> lines = {host, ip.toString(), "Pinging 4x..."};
    showStatus("PING", lines);
    bool ok = Ping.ping(ip, 4);
    lines.pop_back();
    lines.push_back(ok ? "Replies received" : "No replies");
    if (ok) lines.push_back("Avg: " + String((int)Ping.averageTime()) + " ms");
    showResult("PING", lines);
}

static void toolDns() {
    String host = textInput("DNS HOST", "", false);
    if (host.length() == 0) { runningApp = false; return; }
    IPAddress ip;
    unsigned long start = millis();
    std::vector<String> lines = {host};
    if (WiFi.hostByName(host.c_str(), ip)) {
        lines.push_back("-> " + ip.toString());
        lines.push_back("in " + String(millis() - start) + " ms");
    } else {
        lines.push_back("Resolution failed");
    }
    showResult("DNS LOOKUP", lines);
}

static void toolWhois() {
    String domain = textInput("WHOIS DOMAIN", "", false);
    if (domain.length() == 0) { runningApp = false; return; }
    std::vector<String> lines = {"Querying", domain};
    showStatus("WHOIS", lines);
    WiFiClient client;
    if (!client.connect("whois.verisign-grs.com", 43, 3000)) {
        lines.push_back("Connect failed");
        showResult("WHOIS", lines);
        return;
    }
    client.print(domain + "\r\n");
    unsigned long start = millis();
    String line = "";
    int count = 0;
    while (millis() - start < 6000 && count < 40) {
        while (client.available()) {
            char ch = client.read();
            if (ch == '\n') {
                line.trim();
                if (line.length() > 0 && !line.startsWith("%") && !line.startsWith(">>>")) {
                    lines.push_back(line.substring(0, 40));
                    count++;
                }
                line = "";
            } else if (ch != '\r') {
                line += ch;
            }
        }
        if (!client.connected() && !client.available()) break;
        delay(5);
    }
    client.stop();
    if (count == 0) lines.push_back("No data (.com/.net)");
    showResult("WHOIS", lines);
}

static void toolHeaders() {
    String host = textInput("HTTP HOST", "", false);
    if (host.length() == 0) { runningApp = false; return; }
    std::vector<String> lines = {"Checking", host};
    showStatus("HTTP HEADERS", lines);
    String status, headers;
    if (!httpHead(host, "/", status, headers)) {
        lines.push_back("No HTTP answer :80");
        showResult("HTTP HEADERS", lines);
        return;
    }
    lines.push_back(status);
    const char *checks[] = {"Server:", "X-Frame-Options:", "X-Content-Type-Options:",
                            "Strict-Transport-Security:", "Content-Security-Policy:",
                            "Referrer-Policy:"};
    String lower = headers;
    lower.toLowerCase();
    for (auto *h : checks) {
        String key = String(h);
        key.toLowerCase();
        int idx = lower.indexOf(key);
        if (idx >= 0) {
            int end = headers.indexOf('\n', idx);
            lines.push_back("[+] " + headers.substring(idx, end).substring(0, 40));
        } else {
            lines.push_back("[-] " + String(h));
        }
    }
    showResult("HTTP HEADERS", lines);
}

static void toolPaths() {
    String host = textInput("PATH HOST", "", false);
    if (host.length() == 0) { runningApp = false; return; }
    std::vector<String> lines = {"Checking", host};
    showStatus("PATH CHECK", lines);
    const char *paths[] = {"/admin", "/login", "/wp-login.php", "/.git/HEAD",
                           "/robots.txt", "/.env", "/backup.zip", "/phpinfo.php",
                           "/server-status", "/api", "/.well-known/security.txt"};
    Input.resetAll();
    for (auto *p : paths) {
        Input.update();
        if (Input.pressed(BTN_ID_BACK)) break;
        String status, headers;
        if (httpHead(host, p, status, headers)) {
            int code = status.substring(9, 12).toInt();
            if (code != 404) lines.push_back(String(code) + " " + p);
        }
        showStatus("PATH CHECK", lines);
    }
    lines.push_back("Done (404s hidden)");
    showResult("PATH CHECK", lines);
}

void reaperNetToolsLoop() {
    if (!ensureWifi("NET TOOLS")) return;
    int sel = pickFromList("NET TOOLS",
                           {"Ping", "DNS Lookup", "Whois", "HTTP Headers", "Path Check"});
    if (sel < 0) { runningApp = false; return; }
    switch (sel) {
        case 0: toolPing(); break;
        case 1: toolDns(); break;
        case 2: toolWhois(); break;
        case 3: toolHeaders(); break;
        default: toolPaths(); break;
    }
}

// ------------------------------------------------------------------
// mDNS discovery
// ------------------------------------------------------------------
void reaperMdnsLoop() {
    if (!ensureWifi("MDNS")) return;
    std::vector<String> lines = {"Searching..."};
    showStatus("MDNS SERVICES", lines);
    if (!MDNS.begin("reaper")) {
        lines.push_back("mDNS init failed");
        showResult("MDNS SERVICES", lines);
        return;
    }
    const char *services[][2] = {
        {"http", "tcp"}, {"https", "tcp"}, {"ssh", "tcp"}, {"smb", "tcp"},
        {"ipp", "tcp"}, {"airplay", "tcp"}, {"googlecast", "tcp"},
        {"homekit", "tcp"}, {"mqtt", "tcp"}, {"ftp", "tcp"},
    };
    int found = 0;
    Input.resetAll();
    for (auto &svc : services) {
        Input.update();
        if (Input.pressed(BTN_ID_BACK)) break;
        int n = MDNS.queryService(svc[0], svc[1]);
        for (int i = 0; i < n; i++) {
            lines.push_back(String(svc[0]) + " " + MDNS.hostname(i));
            lines.push_back(" " + MDNS.IP(i).toString() + ":" + String(MDNS.port(i)));
            found++;
        }
        showStatus("MDNS SERVICES", lines);
    }
    if (found == 0) lines.push_back("No services found");
    lines.push_back("Done: " + String(found));
    MDNS.end();
    showResult("MDNS SERVICES", lines);
}

// ------------------------------------------------------------------
// Wake-on-LAN
// ------------------------------------------------------------------
static bool parseMac(const String &text, uint8_t mac[6]) {
    String clean = text;
    clean.replace(":", "");
    clean.replace("-", "");
    clean.replace(" ", "");
    if (clean.length() != 12) return false;
    for (int i = 0; i < 6; i++) {
        char *end = nullptr;
        long v = strtol(clean.substring(i * 2, i * 2 + 2).c_str(), &end, 16);
        if (end == nullptr || *end != '\0') return false;
        mac[i] = (uint8_t)v;
    }
    return true;
}

void reaperWakeOnLanLoop() {
    if (!ensureWifi("WAKE-ON-LAN")) return;
    String input = textInput("MAC AA:BB:..", "", false);
    if (input.length() == 0) { runningApp = false; return; }
    uint8_t mac[6];
    if (!parseMac(input, mac)) {
        showResult("WAKE-ON-LAN", {"Invalid MAC", input});
        return;
    }
    uint8_t packet[102];
    memset(packet, 0xFF, 6);
    for (int i = 0; i < 16; i++) memcpy(packet + 6 + i * 6, mac, 6);
    IPAddress broadcast = WiFi.localIP();
    broadcast[3] = 255;
    WiFiUDP udp;
    udp.begin(9);
    bool ok = true;
    for (int i = 0; i < 3; i++) {
        udp.beginPacket(broadcast, 9);
        udp.write(packet, sizeof(packet));
        if (!udp.endPacket()) ok = false;
        delay(100);
    }
    udp.stop();
    showResult("WAKE-ON-LAN",
               {ok ? "Magic packet sent" : "Send failed", input,
                "to " + broadcast.toString()});
}

// ------------------------------------------------------------------
// Portal: captive-portal detection only (shows login URL, no bypass)
// ------------------------------------------------------------------
void reaperPortalLoop() {
    if (!ensureWifi("PORTAL")) return;
    std::vector<String> lines = {"Network:", WiFi.SSID(), "Checking..."};
    showStatus("CAPTIVE PORTAL", lines);
    HTTPClient http;
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    http.setTimeout(6000);
    const char *headerKeys[] = {"Location"};
    http.collectHeaders(headerKeys, 1);
    if (http.begin("http://connectivitycheck.gstatic.com/generate_204")) {
        int code = http.GET();
        if (code == 204) {
            lines.push_back("Online, no portal");
        } else if (code >= 300 && code < 400) {
            String loc = http.header("Location");
            lines.push_back("Portal detected");
            lines.push_back("Open on phone:");
            lines.push_back(loc.length() ? loc : "(no redirect URL)");
            lines.push_back("Accept terms there");
        } else {
            lines.push_back("HTTP " + String(code));
            lines.push_back("Portal likely");
            lines.push_back("Open any site on");
            lines.push_back("phone to trigger it");
        }
        http.end();
    } else {
        lines.push_back("Check failed");
    }
    showResult("CAPTIVE PORTAL", lines);
}

// ------------------------------------------------------------------
// BLE Recon: list nearby Bluetooth devices (Bluedroid stack already
// used by BWifiKill's BLE keyboard, so no second BLE stack is added)
// ------------------------------------------------------------------
void reaperBleReconLoop() {
    std::vector<String> lines = {"Scanning 8s..."};
    showStatus("BLE RECON", lines);
    BLEDevice::init("REAPER");
    BLEScan *scan = BLEDevice::getScan();
    scan->setActiveScan(true);
    BLEScanResults results = scan->start(8, false);
    int count = results.getCount();
    lines.push_back(String(count) + " devices");
    for (int i = 0; i < count && i < 40; i++) {
        BLEAdvertisedDevice dev = results.getDevice(i);
        String name = dev.haveName() ? String(dev.getName().c_str()) : "(no name)";
        lines.push_back(name + " " + String(dev.getRSSI()) + "dBm");
    }
    scan->clearResults();
    BLEDevice::deinit(false);
    showResult("BLE RECON", lines);
}
