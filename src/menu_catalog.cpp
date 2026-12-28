#include "menu_catalog.h"

// REAPER v10: Flipper-style 3x3 category grid. Every one of the 55
// tools lives in exactly one category; nothing was removed.
// Counts match the approved mockup: 13+10+9+2+2+7+6+2+4 = 55.

static const uint8_t WIFI_APPS[] = {
    0,  // WIFI SCANNER
    1,  // WIFI RADAR
    2,  // CHANNEL SCAN
    5,  // PACKET MONITOR
    6,  // CENTINELA
    7,  // JAMMER CANAL
    10, // BEACON SPAM
    12, // MODO HIBRIDO
    13, // EVIL PORTAL
    29, // DEAUTHER
    38, // PORTAL
    40, // CSI RADAR
    43  // OUI-SPY
};

static const uint8_t RF_APPS[] = {
    48, // RTL433 LITE (first: 433 MHz, Cap CC1101)
    47, // RF SPECTRUM
    3,  // ANALISADOR RF
    23, // RF HEATMAP
    8,  // BARRIDO TOTAL
    31, // NRF DIAG
    25, // NRF LINK
    26, // NRF CHAT
    27, // BT/WIFI COEX
    28  // DUAL NRF SCOPE
};

static const uint8_t BLE_APPS[] = {
    4,  // BT SCANNER
    21, // BT ANALYZER
    22, // BT SPECTRUM
    17, // BT REMOTE
    39, // BLE RECON
    45, // BLE COLLECTOR
    46, // GHOSTBLE
    11, // BLE SPAM (POP)
    9   // BT JAMMER
};

static const uint8_t NFC_IR_APPS[] = {
    51, // NFC INFO
    34  // IR AREA
};

static const uint8_t USB_APPS[] = {
    54, // BADUSB
    33  // USB RECON
};

static const uint8_t REDE_APPS[] = {
    14, // IP SCANNER
    35, // NET TOOLS
    36, // MDNS
    37, // WAKE-ON-LAN
    16, // WEBUI
    15, // CONTROLE REMOTO
    44  // PAXCOUNTER
};

static const uint8_t FERRAMENTAS_APPS[] = {
    32, // HARDWARE
    42, // BIT PIRATE
    49, // LOGIC ANALYZER
    24, // CH ADVISOR
    50, // CHIMERABLE
    41  // ISS TRACKER
};

static const uint8_t JOGOS_APPS[] = {
    53, // GAMES GB/GBC
    19  // ARCADE
};

static const uint8_t SISTEMA_APPS[] = {
    30, // CONFIG
    52, // GALLERY
    18, // LOGS
    20  // SOBRE
};

static const MenuCategory CATEGORIES[] = {
    { "WI-FI",       "13", MENU_ICON_WIFI,      WIFI_APPS,        sizeof(WIFI_APPS) },
    { "RF / 433",    "10", MENU_ICON_RF,        RF_APPS,          sizeof(RF_APPS) },
    { "BLE / BT",    "9",  MENU_ICON_BLUETOOTH, BLE_APPS,         sizeof(BLE_APPS) },
    { "NFC / IR",    "2",  MENU_ICON_REAPER,    NFC_IR_APPS,      sizeof(NFC_IR_APPS) },
    { "USB",         "2",  MENU_ICON_SYSTEM,    USB_APPS,         sizeof(USB_APPS) },
    { "REDE",        "7",  MENU_ICON_WIFI,      REDE_APPS,        sizeof(REDE_APPS) },
    { "FERRAMENTAS", "6",  MENU_ICON_SYSTEM,    FERRAMENTAS_APPS, sizeof(FERRAMENTAS_APPS) },
    { "JOGOS",       "2",  MENU_ICON_GAMES,     JOGOS_APPS,       sizeof(JOGOS_APPS) },
    { "SISTEMA",     "4",  MENU_ICON_SYSTEM,    SISTEMA_APPS,     sizeof(SISTEMA_APPS) }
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

// Flat order kept for WebUI/status compatibility: all 55 tools.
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
