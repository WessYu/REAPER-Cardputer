#include <Arduino.h>
#include <U8g2lib.h>
#include <WiFi.h>
#include <RF24.h>
#include <ESP32Ping.h>
#include <AsyncUDP.h>
#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <esp_wifi.h>

#include "spectrograph.h"
#include "rf_heatmap.h"
#include "channel_advisor.h"
#include "coex_view.h"
#include "dual_nrf_scope.h"
#include "nrf_link.h"
#include "nrf_chat.h"
#include "jammer.h"
#include "wifiscan.h"
#include "total_jammer.h"
#include "btscan.h"
#include "bt_jammer.h"
#include "beacon_spam.h"
#include "hybrid_attack.h"
#include "ip_scanner.h"
#include "snake_game.h"
#include "packet_monitor.h"
#include "gui_helper.h"
#include "slave_control.h"
#include "web_dashboard.h"
#include "about_info.h"
#include "evil_portal.h"
#include "web_server.h"
#include "log_viewer.h"
#include "ble_spam.h"
#include "bt_remote.h"
#include "bt_analyzer.h"
#include "bt_spectrum.h"
#include "centinela.h"
#include "games_menu.h"
#include "ui_theme.h"
#include "wifi_radar.h"
#include "wifi_channel_scan.h"
#include "menu_catalog.h"
#include "Deauther.h"
#include "system_settings.h"
#include "nrf_diagnostic.h"
#include "app_help.h"
#include "reaper_modules.h"

// --- NUEVO: helpers de Phase 0 ---
#include "app_config.h"
#include "input_manager.h"
#include "app_lifecycle.h"
#include "audio_feedback.h"
#ifdef REAPER_CARDPUTER_ADV
#include "cardputer_compat.h"
#endif

// --- PROTOTIPOS ---
void wifiscanSetup(); void wifiscanLoop();
void jammerSetup(); void jammerLoop();
void spectrographSetup(); void spectrographLoop();
void totalJammerSetup(); void totalJammerLoop();
void btscanSetup(); void btscanLoop();
void btJammerSetup(); void btJammerLoop();
void beaconSpamLoop(); void bleSpamEnter(); void bleSpamLoop(); void bleSpamExit();
void hybridAttackLoop();
void evilPortalLoop(); void logViewerLoop();
void startWebServer();
void btRemoteLoop();
void btAnalyzerEnter(); void btAnalyzerLoop(); void btAnalyzerExit();
void centinelaLoop();
void wifiscanEnter(); 
void wifiscanExit();

// --- VARIABLES DE ESTADO (idénticas al original) ---
RTC_DATA_ATTR bool forceBleMode = false;
bool isTotalAttacking = false;
bool isHybridActive = false;
String target_ssid = "Ninguna";
int target_channel = 1;

// Constructores literales — NO los reorganizamos para no romper el wiring
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, 22, 21);
RF24 jam1(AppConfig::NRF1_CE, AppConfig::NRF1_CSN, AppConfig::NRF_SPI_HZ);
#ifdef REAPER_CARDPUTER_ADV
// Compatibility handle: RF tools scan both bands sequentially on one radio.
RF24 jam2(AppConfig::NRF1_CE, AppConfig::NRF1_CSN, AppConfig::NRF_SPI_HZ);
#else
RF24 jam2(AppConfig::NRF2_CE, AppConfig::NRF2_CSN, AppConfig::NRF_SPI_HZ);
#endif

AsyncWebServer asyncServer(AppConfig::WEB_PORT);

int   menu_index   = 0;
int   category_index = 0;
int   category_app_index = 0;
bool  browsingCategoryApps = false;
float currentPos   = 0;
bool  runningApp   = false;
int   TOTAL_OPTIONS = 55;
volatile int webLaunchRequest = -1;

// --- ETIQUETAS DEL MENÚ (idénticas) ---
const char* menu_labels[] = {
    "WIFI SCANNER",    // 0
    "WIFI RADAR",      // 1
    "CHANNEL SCAN",    // 2
    "ANALISADOR RF",      // 3
    "BT SCANNER",      // 4
    "PACKET MONITOR",  // 5
    "CENTINELA",  // 6
    "JAMMER CANAL",    // 7
    "BARRIDO TOTAL",   // 8
    "BT JAMMER",       // 9
    "BEACON SPAM",     // 10
    "BLE SPAM (POP)",  // 11
    "MODO HIBRIDO",    // 12
    "EVIL PORTAL",     // 13
    "IP SCANNER",      // 14
    "CONTROLE REMOTO", // 15
    "WEBUI",   // 16
    "BT REMOTE",       // 17
    "LOGS",       // 18
    "ARCADE",          // 19
    "SOBRE",           // 20
    "BT ANALYZER",     // 21
    "BT SPECTRUM",     // 22
    "RF HEATMAP",      // 23
    "CH ADVISOR",      // 24
    "NRF LINK",        // 25
    "NRF CHAT",        // 26
    "BT/WIFI COEX",    // 27
    "DUAL NRF SCOPE",  // 28
    "DEAUTHER",        // 29
    "CONFIG",   // 30
    "NRF DIAG",        // 31
    "HARDWARE",        // 32
    "USB RECON",       // 33
    "IR AREA",         // 34
    "NET TOOLS",       // 35
    "MDNS",            // 36
    "WAKE-ON-LAN",     // 37
    "PORTAL",          // 38
    "BLE RECON",       // 39
    "CSI RADAR",       // 40
    "ISS TRACKER",     // 41
    "BIT PIRATE",      // 42
    "OUI-SPY",         // 43
    "PAXCOUNTER",      // 44
    "BLE COLLECTOR",   // 45
    "GHOSTBLE",        // 46
    "RF SPECTRUM",     // 47
    "RTL433 LITE",     // 48
    "LOGIC ANALYZER",  // 49
    "CHIMERABLE",      // 50
    "NFC INFO",        // 51
    "GALLERY",         // 52
    "GAMES GB/GBC",    // 53
    "BADUSB"           // 54
};

static void deautherLoop() {
    runDeauther();
    runningApp = false;
}

// =============================================================
// Tabla de apps: { name, enter(), loop(), exit() }
// - enter()  = lo que era xxxSetup() en el cascade original
// - loop()   = lo que era xxxLoop() en el cascade original
// - exit()   = nullptr por ahora; los .cpp de cada módulo NO se modifican
//
// El comportamiento interno de cada módulo queda intacto. Esta tabla
// solo cambia el DESPACHO desde main.cpp, no la lógica de los módulos.
// =============================================================
static const App apps[] = {
    /*  0 */ { "WIFI SCANNER",    wifiscanEnter,      wifiscanLoop,      wifiscanExit },
    /*  1 */ { "WIFI RADAR",      wifiRadarEnter,     wifiRadarLoop,     wifiRadarExit },
    /*  2 */ { "CHANNEL SCAN",    wifiChannelScanEnter, wifiChannelScanLoop, wifiChannelScanExit },
    /*  3 */ { "ANALISADOR RF",      spectrographEnter,  spectrographLoop,  spectrographExit },
    /*  4 */ { "BT SCANNER",      btscanSetup,        btscanLoop,        btscanExit },
    /*  5 */ { "PACKET MONITOR",  monitorEnter,       monitorLoop,       monitorExit      },
    /*  6 */ { "CENTINELA",  centinelaEnter,     centinelaLoop,     centinelaExit    },
    /*  7 */ { "JAMMER CANAL",    jammerSetup,        jammerLoop,        nullptr },
    /*  8 */ { "BARRIDO TOTAL",   totalJammerSetup,   totalJammerLoop,   nullptr },
    /*  9 */ { "BT JAMMER",       btJammerSetup,      btJammerLoop,      nullptr },
    /* 10 */ { "BEACON SPAM",     nullptr,            beaconSpamLoop,    nullptr },
    /* 11 */ { "BLE SPAM (POP)",  bleSpamEnter,       bleSpamLoop,       bleSpamExit },
    /* 12 */ { "MODO HIBRIDO",    nullptr,            hybridAttackLoop,  nullptr },
    /* 13 */ { "EVIL PORTAL",     nullptr,            evilPortalLoop,    nullptr },
    /* 14 */ { "IP SCANNER",      ipScannerEnter,     ipScannerLoop,     ipScannerExit    },
    /* 15 */ { "CONTROLE REMOTO", slaveControlEnter,  slaveControlLoop,  slaveControlExit },
    /* 16 */ { "WEBUI",   startWebServer,     webDashboardLoop,  nullptr },
    /* 17 */ { "BT REMOTE",       btRemoteEnter,      btRemoteLoop,      btRemoteExit },
    /* 18 */ { "LOGS",       nullptr,            logViewerLoop,     nullptr },
    /* 19 */ { "ARCADE",          gamesEnter,         gamesLoop,         gamesExit },
    /* 20 */ { "SOBRE",           aboutEnter,         aboutLoop,         aboutExit },
    /* 21 */ { "BT ANALYZER",     btAnalyzerEnter,    btAnalyzerLoop,    btAnalyzerExit },
    /* 22 */ { "BT SPECTRUM",     btSpectrumEnter,    btSpectrumLoop,    btSpectrumExit },
    /* 23 */ { "RF HEATMAP",      rfHeatmapEnter,     rfHeatmapLoop,     rfHeatmapExit },
    /* 24 */ { "CH ADVISOR",      channelAdvisorEnter, channelAdvisorLoop, channelAdvisorExit },
    /* 25 */ { "NRF LINK",        nrfLinkEnter,       nrfLinkLoop,       nrfLinkExit },
    /* 26 */ { "NRF CHAT",        nrfChatEnter,       nrfChatLoop,       nrfChatExit },
    /* 27 */ { "BT/WIFI COEX",    coexViewEnter,      coexViewLoop,      coexViewExit },
    /* 28 */ { "DUAL NRF SCOPE",  dualNrfScopeEnter,  dualNrfScopeLoop,  dualNrfScopeExit },
    /* 29 */ { "DEAUTHER",        nullptr,            deautherLoop,      nullptr },
    /* 30 */ { "CONFIG",   systemSettingsEnter, systemSettingsLoop, systemSettingsExit },
    /* 31 */ { "NRF DIAG",        nrfDiagnosticEnter, nrfDiagnosticLoop, nrfDiagnosticExit },
    /* 32 */ { "HARDWARE",        nullptr,            reaperHardwareLoop,  nullptr },
    /* 33 */ { "USB RECON",       nullptr,            reaperUsbReconLoop,  nullptr },
    /* 34 */ { "IR AREA",         nullptr,            reaperIrAreaLoop,    nullptr },
    /* 35 */ { "NET TOOLS",       nullptr,            reaperNetToolsLoop,  nullptr },
    /* 36 */ { "MDNS",            nullptr,            reaperMdnsLoop,      nullptr },
    /* 37 */ { "WAKE-ON-LAN",     nullptr,            reaperWakeOnLanLoop, nullptr },
    /* 38 */ { "PORTAL",          nullptr,            reaperPortalLoop,    nullptr },
    /* 39 */ { "BLE RECON",       nullptr,            reaperBleReconLoop,  nullptr },
    /* 40 */ { "CSI RADAR",       nullptr,            reaperCsiRadarLoop,  nullptr },
    /* 41 */ { "ISS TRACKER",     nullptr,            reaperIssLoop,       nullptr },
    /* 42 */ { "BIT PIRATE",      nullptr,            reaperBitPirateLoop, nullptr },
    /* 43 */ { "OUI-SPY",         nullptr,            reaperOuiSpyLoop,    nullptr },
    /* 44 */ { "PAXCOUNTER",      nullptr,            reaperPaxcounterLoop,nullptr },
    /* 45 */ { "BLE COLLECTOR",   nullptr,            reaperBleCollectorLoop,nullptr },
    /* 46 */ { "GHOSTBLE",        nullptr,            reaperGhostBleLoop,  nullptr },
    /* 47 */ { "RF SPECTRUM",     nullptr,            reaperRfSpectrumLoop,nullptr },
    /* 48 */ { "RTL433 LITE",     nullptr,            reaperRtl433Loop,    nullptr },
    /* 49 */ { "LOGIC ANALYZER",  nullptr,            reaperLogicAnalyzerLoop,nullptr },
    /* 50 */ { "CHIMERABLE",      nullptr,            reaperChimeraBleLoop,nullptr },
    /* 51 */ { "NFC INFO",        nullptr,            reaperNfcInfoLoop,   nullptr },
    /* 52 */ { "GALLERY",         nullptr,            reaperGalleryLoop,   nullptr },
    /* 53 */ { "GAMES GB/GBC",    nullptr,            reaperGamesLoop,     nullptr },
    /* 54 */ { "BADUSB",          nullptr,            reaperBadUsbLoop,    nullptr },
};
static const uint8_t APPS_COUNT = sizeof(apps) / sizeof(App);

static bool helpKeyPressed() {
#ifdef REAPER_CARDPUTER_ADV
    static bool wasHeld = false;
    bool held = cardputerKeyPressed('h');
    bool pressed = held && !wasHeld;
    wasHeld = held;
    return pressed;
#else
    return false;
#endif
}


static void performBackCleanup() {
    esp_wifi_set_promiscuous(false);
    jam1.stopConstCarrier();
#ifndef REAPER_CARDPUTER_ADV
    jam2.stopConstCarrier();
#endif
    if (menu_index == 16) asyncServer.end();

    bool keepWifiConnection = (menu_index == 0 && WiFi.status() == WL_CONNECTED);
    if (!keepWifiConnection) {
        WiFi.mode(WIFI_OFF);
    }
}


static bool needsRestartAfterExit(int idx) {
        return false;
}

void setup() {
    Serial.begin(115200);
    u8g2.begin();
    AudioFeedback::begin();

    Input.begin();
    Host.registerApps(apps, APPS_COUNT);
    browsingCategoryApps = false;
    category_index = 0;
    category_app_index = 0;
    menu_index = menuCategoryAppIndex(0, 0);

    
    for (int i = 0; i <= 100; i += 5) {
        AudioFeedback::startupStep(i);
        UiTheme::drawSplashFrame(u8g2, i, i / 5);
        u8g2.sendBuffer();
        delay(55);
    }

    // The Cardputer port waits for the external nRF24 wiring to be selected.
#ifndef REAPER_CARDPUTER_ADV
    jam1.begin();
    jam2.begin();
#else
    Serial.println("[REAPER] Cardputer input: UP/DOWN, ENTER, BACKSPACE, SPACE");
    Serial.println("[REAPER] nRF24 disabled until external pin mapping is configured");
#endif
}

void loop() {
    Input.update();

    if (!runningApp) {
        // --- NAVEGACAO DO MENU (v10 grade 3x3) ---
        // Setas do Cardputer (; . , /) e WASD. Esquerda/direita anda
        // 1, cima/baixo pula uma linha (3). ENTER abre, BACK volta.
        {
            static bool prevL = false, prevR = false;
            static bool prevW = false, prevS = false;
            bool keyL = false, keyR = false, keyW = false, keyS = false;
#ifdef REAPER_CARDPUTER_ADV
            keyL = cardputerKeyPressed(',') || cardputerKeyPressed('a');
            keyR = cardputerKeyPressed('/') || cardputerKeyPressed('d');
            keyW = cardputerKeyPressed('w');
            keyS = cardputerKeyPressed('s');
#endif
            int total = browsingCategoryApps
                ? menuCategoryAt(category_index).count
                : menuCategoryCount();
            int& sel = browsingCategoryApps ? category_app_index
                                            : category_index;
            int delta = 0;
            if (Input.repeating(BTN_ID_UP) || (keyW && !prevW)) delta = -3;
            if (Input.repeating(BTN_ID_DOWN) || (keyS && !prevS)) delta = 3;
            if (keyL && !prevL) delta = -1;
            if (keyR && !prevR) delta = 1;
            prevL = keyL; prevR = keyR; prevW = keyW; prevS = keyS;
            if (delta != 0 && total > 0) {
                AudioFeedback::menuMove();
                sel = (sel + delta) % total;
                if (sel < 0) sel += total;
                if (browsingCategoryApps)
                    menu_index = menuCategoryAppIndex(
                        category_index, category_app_index);
            }
            if (Input.pressed(BTN_ID_BACK) && browsingCategoryApps) {
                AudioFeedback::exitApp();
                browsingCategoryApps = false;
                delay(120);
            }
        }

        drawReaperMenu();

        if (browsingCategoryApps &&
            (helpKeyPressed() || Input.pressed(BTN_ID_AUX))) {
            AudioFeedback::select();
            menu_index = menuCategoryAppIndex(category_index,
                                              category_app_index);
            showAppHelp(menu_index);
            Input.consume(BTN_ID_AUX);
            delay(120);
            return;
        }

        if (Input.pressed(BTN_ID_OK) && !browsingCategoryApps) {
            AudioFeedback::select();
            browsingCategoryApps = true;
            category_app_index = 0;
            menu_index = menuCategoryAppIndex(category_index, 0);
            delay(150);
        } else if (Input.pressed(BTN_ID_OK)) {
            AudioFeedback::launch();
            menu_index = menuCategoryAppIndex(category_index,
                                              category_app_index);
            runningApp = true;
            Host.launch(menu_index);
#ifdef REAPER_CARDPUTER_ADV
            cardputerWaitForKeysReleased();
#endif
            delay(300);
        }
    } else {
        // WebUI pediu para abrir outro modulo: encerra a WebUI
        // (AP/servidor) e abre o modulo no aparelho.
        if (webLaunchRequest >= 0 && menu_index == 16) {
            int target = webLaunchRequest;
            webLaunchRequest = -1;
            Host.shutdown();
            performBackCleanup();
            menu_index = target;
            runningApp = true;
            Host.launch(menu_index);
            delay(300);
            return;
        }
        // --- EJECUCIÓN ---
        if (helpKeyPressed() || Input.pressed(BTN_ID_AUX)) {
            AudioFeedback::select();
            showAppHelp(menu_index);
            Input.consume(BTN_ID_AUX);
            delay(120);
            return;
        }

        Host.tick();   // llama loop() del módulo actual

        // CASO A: el módulo se salió desde adentro (puso runningApp = false).
        // Algunos módulos (about, ble_spam en menu, bt_remote, slave_control...)
        // lo hacen vía su propio digitalRead(25). Aquí sincronizamos el Host
        // y hacemos la misma limpieza que el handler de BACK.
        if (!runningApp && Host.isRunning()) {
            AudioFeedback::exitApp();
            Host.shutdown();
            performBackCleanup();
            if (needsRestartAfterExit(menu_index)) {
                ESP.restart();
            }
            return;
        }

        // CASO B: BACK manejado desde main.cpp (fallback).
        // Misma excepción de siempre: IP Scanner (14) maneja su propio BACK.
        if (Input.pressed(BTN_ID_BACK) && menu_index != 14) {
            AudioFeedback::exitApp();
            runningApp = false;
            Host.shutdown();
            performBackCleanup();
            delay(300);
            if (needsRestartAfterExit(menu_index)) {
                ESP.restart();
            }
        }
    }
}
