#include "menu_catalog.h"

static const uint8_t WIFI_APPS[] = {
    0,  // WIFI SCANNER
    1,  // WIFI RADAR
    2,  // CHANNEL SCAN
    5,  // PACKET MONITOR
    6,  // MODO CENTINELA
    14, // IP SCANNER
    16  // WEB DASHBOARD
};

static const uint8_t RF_APPS[] = {
    3,  // ANALIZADOR
    23, // RF HEATMAP
    24, // CH ADVISOR
    31, // NRF DIAG
    25, // NRF LINK
    26, // NRF CHAT
    27, // BT/WIFI COEX
    28  // DUAL NRF SCOPE
};

static const uint8_t BLUETOOTH_APPS[] = {
    4,  // BT SCANNER
    21, // BT ANALYZER
    22, // BT SPECTRUM
    17  // BT REMOTE
};

static const uint8_t ILLEGAL_APPS[] = {
    7,  // JAMMER CANAL
    8,  // BARRIDO TOTAL
    9,  // BT JAMMER
    10, // BEACON SPAM
    11, // BLE SPAM (POP)
    12, // MODO HIBRIDO
    13, // EVIL PORTAL
    29  // DEAUTHER
};

static const uint8_t GAMES_APPS[] = {
    19  // ARCADE
};

static const uint8_t SYSTEM_APPS[] = {
    30, // CONFIGURACION
    15, // CONTROL ESCLAVO
    18, // LEER LOGS
    20  // ABOUT
};

static const uint8_t REAPER_APPS[] = {
    32, // HARDWARE
    33, // USB RECON
    34, // IR AREA
    35, // NET TOOLS
    36, // MDNS
    37, // WAKE-ON-LAN
    38, // PORTAL
    39, // BLE RECON
    40, // CSI RADAR
    41, // ISS TRACKER
    42, // BIT PIRATE
    43, // OUI-SPY
    44, // PAXCOUNTER
    45, // BLE COLLECTOR
    46, // GHOSTBLE
    47, // RF SPECTRUM
    48, // RTL433 LITE
    49, // LOGIC ANALYZER
    50, // CHIMERABLE
    51, // NFC INFO
    52, // GALLERY
    53, // GAMES GB/GBC
    54  // BADUSB
};

static const MenuCategory CATEGORIES[] = {
    { "WIFI",      "scanner/radar/red", MENU_ICON_WIFI,      WIFI_APPS,      sizeof(WIFI_APPS) },
    { "RF TOOLS",  "nRF24 spectrum",    MENU_ICON_RF,        RF_APPS,        sizeof(RF_APPS) },
    { "BLUETOOTH", "scan/remoto",       MENU_ICON_BLUETOOTH, BLUETOOTH_APPS, sizeof(BLUETOOTH_APPS) },
    { "ILEGAL",    "zona de alerta",    MENU_ICON_WARNING,   ILLEGAL_APPS,   sizeof(ILLEGAL_APPS) },
    { "GAMES",     "arcade",            MENU_ICON_GAMES,     GAMES_APPS,     sizeof(GAMES_APPS) },
    { "SISTEMA",   "tools/info",        MENU_ICON_SYSTEM,    SYSTEM_APPS,    sizeof(SYSTEM_APPS) },
    { "REAPER",    "23 modulos",        MENU_ICON_REAPER,    REAPER_APPS,    sizeof(REAPER_APPS) }
};

uint8_t menuCategoryCount() {
    return sizeof(CATEGORIES) / sizeof(CATEGORIES[0]);
}

const MenuCategory& menuCategoryAt(uint8_t index) {
    if (index >= menuCategoryCount()) index = 0;
    return CATEGORIES[index];
}

uint8_t menuCategoryAppIndex(uint8_t category, uint8_t position) {
    const MenuCategory& cat = menuCategoryAt(category);
    if (position >= cat.count) position = 0;
    return cat.apps[position];
}

// v8 flat order: REAPER tools first (loose), then base tools.
static const uint8_t FLAT_APPS[] = {
    32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,54,52,53,
    0,1,2,5,6,14,16, 3,23,24,31,25,26,27,28, 4,21,22,17,
    7,8,9,10,11,12,13,29, 19, 30,15,18,20
};
uint8_t menuFlatCount(){ return sizeof(FLAT_APPS); }
uint8_t menuFlatAppIndex(uint8_t position){
    if(position>=menuFlatCount()) position=0;
    return FLAT_APPS[position];
}
