# // REAPER — Cardputer ADV

<p align="center"><img src="assets/floppy-hero.svg" width="420" alt="REAPER"></p>

Firmware para **M5Stack Cardputer ADV + Cap CC1101 & NFC**, identidade
branco dot-matrix no preto. Boot com caveira tremendo, menu tela cheia,
WebUI `REAPER_OS` com a caveira fixa no topo.

<p align="center">
<img src="assets/reaper-boot.svg" width="360" alt="Boot screen">
<img src="assets/menu.svg" width="360" alt="Menu screen">
</p>

## Módulos REAPER (22)

Hardware · USB Recon · IR Area (Philco Roku, TCL, ar Samsung) ·
Net Tools · mDNS · Wake-on-LAN · Portal (detecção) · BLE Recon ·
CSI Radar · ISS Tracker · Bit Pirate Lite · OUI-SPY · Paxcounter ·
BLE Collector · GhostBLE Lite · RF Spectrum · RTL433 Lite ·
Logic Analyzer Lite · ChimeraBLE Lite · NFC Info (somente leitura) ·
Gallery (JPG/PNG/BMP/GIF do SD) · Games GB/GBC

Além dos módulos REAPER, o firmware mantém as ferramentas da base
BWifiKill Cardputer ADV.

## Games GB/GBC

Emulador Game Boy / Game Boy Color (core Walnut-CGB, MIT).
**Nenhuma ROM incluída** — coloque suas ROMs em `/games/*.gb|*.gbc`
no cartão SD. Controles: WASD ou `; . , /` = D-pad, `L` = A,
`K` = B, Enter/`1` = Start, Espaço/`2` = Select, DEL salva e sai.
Save SRAM em `.sav` ao lado da ROM. Sem som.

## Instalação

1. Baixe `REAPER-full-app-v7.bin` da release mais recente.
2. Copie para o cartão SD.
3. No M5Launcher, instale o `.bin` a partir do SD.
4. Para voltar, reinstale o firmware anterior pelo Launcher.

SHA-256 v7: `340a63aaaec846b8c0cd0e71afa4231a325dbd84dc930391cf6eea34a6e288c4`
(2.150.112 bytes)

## Build

Requer [PlatformIO](https://platformio.org/).

```bash
pio run -e cardputer_adv
```

O binário sai em `.pio/build/cardputer_adv/firmware.bin`.

## Uso responsável

Ferramenta de estudo e teste em redes/dispositivos próprios ou com
autorização explícita. Você é responsável pelo uso.

## Créditos e licenças

- Base: [BWifiKill-CARDPUTER-ADV](https://github.com/pepeangell5/BWifiKill-CARDPUTER-ADV)
  por PepeAngell — MIT (ver `LICENSE`).
- Emulador GB/GBC: Walnut-CGB por Mr-PauI (baseado em Peanut-GB) —
  MIT (ver `include/WALNUT-CGB-LICENSE.txt`).
- Bibliotecas: M5Cardputer/M5GFX, AnimatedGIF, RF24, U8g2,
  ESP32Ping, ESPAsyncWebServer, AsyncTCP, ESP32 BLE Keyboard —
  licenças dos respectivos projetos.

---

# // REAPER — Cardputer ADV (EN)

Firmware for the **M5Stack Cardputer ADV + Cap CC1101 & NFC** with a
white dot-matrix on black identity. Shaking-skull boot animation,
full-screen menu, and the `REAPER_OS` WebUI with the skull pinned on top.

22 REAPER modules: hardware info, USB recon, IR (Philco Roku, TCL,
Samsung AC), net tools, mDNS, Wake-on-LAN, portal detection, BLE recon,
CSI radar, ISS tracker, I2C/GPIO explorer, OUI inventory, paxcounter,
BLE collector, tracker-signature scan, CC1101 RF spectrum, 433 MHz
pulse monitor, logic analyzer, own-beacon BLE, read-only NFC info,
SD gallery (JPG/PNG/BMP/GIF) and a GB/GBC emulator (Walnut-CGB core,
no ROMs included — put yours in `/games` on the SD card).

Install via M5Launcher from the SD card, or build with
`pio run -e cardputer_adv`. For study and testing on your own devices
or with explicit authorization only.
