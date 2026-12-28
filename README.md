<p align="center"><img src="assets/floppy-hero.svg" width="520" alt="REAPER"></p>

<h1 align="center">// REAPER — Cardputer ADV</h1>

<p align="center">
Firmware para <b>M5Stack Cardputer ADV + Cap CC1101 &amp; NFC</b>.<br>
Identidade branco dot-matrix no preto, boot com caveira tremendo,<br>
menu em tela cheia e WebUI <code>REAPER_OS</code>.
</p>

<p align="center">
<img alt="Platform" src="https://img.shields.io/badge/platform-Cardputer%20ADV-black">
<img alt="Chip" src="https://img.shields.io/badge/chip-ESP32--S3-black">
<img alt="Version" src="https://img.shields.io/badge/version-v9-white">
<img alt="Modules" src="https://img.shields.io/badge/modules-23-black">
<img alt="License" src="https://img.shields.io/badge/license-MIT-white">
</p>

<p align="center"><b><a href="https://wessyu.github.io/REAPER-Cardputer/">⚡ Site e instalador pelo cabo USB</a></b> · <a href="CHANGELOG.md">Notas de versão</a></p>

<p align="center">
<img src="assets/reaper-boot.svg" width="360" alt="Boot REAPER">
<img src="assets/menu.svg" width="360" alt="Menu REAPER">
</p>

## Sumário

- [Destaques](#destaques)
- [Módulos](#módulos)
- [Instalação](#instalação)
- [Controles](#controles)
- [Games GB/GBC](#games-gbgbc)
- [Gallery](#gallery)
- [WebUI](#webui)
- [Build](#build)
- [Hardware](#hardware)
- [Uso responsável](#uso-responsável)
- [Créditos e licenças](#créditos-e-licenças)
- [English](#english)

## Destaques

| Recurso | Descrição |
|---|---|
| Boot animado | Caveira dot-matrix tremendo com glitch |
| Menu | Tela cheia, estilo lista, branco no preto |
| 23 módulos | Rede, BLE, RF, IR, NFC, mídia e games |
| WebUI | `REAPER_OS` (senha `reaper123`), menu completo: módulos, sistema, arquivos SD, logs e configurações |
| Gallery | JPG, PNG, BMP e GIF animado do cartão SD |
| Games | Emulador Game Boy / Game Boy Color |
| IR Area | Philco Roku, TCL e ar-condicionado Samsung |

## Módulos

### Sistema e hardware
Hardware · USB Recon · Bit Pirate Lite · Logic Analyzer Lite · NFC Info (somente leitura)

### Rede
Net Tools · mDNS · Wake-on-LAN · Portal (detecção) · OUI-SPY

### Wireless e RF
BLE Recon · BLE Collector · GhostBLE Lite · ChimeraBLE Lite · Paxcounter · CSI Radar · RF Spectrum · RTL433 Lite

### Infravermelho
IR Area — Philco Roku, TCL, Samsung AC

### Extras
ISS Tracker · Gallery · Games GB/GBC

Além dos módulos REAPER, o firmware mantém as ferramentas da base
BWifiKill Cardputer ADV.

## Instalação

1. Baixe `REAPER-full-app-v9.bin` da release mais recente.
2. Copie o arquivo para o cartão SD.
3. No M5Launcher, instale o `.bin` a partir do SD.
4. Para voltar, reinstale o firmware anterior pelo Launcher.

**SHA-256 v9:** `2320322c5212722fc8b4e34874213e9bdc9f9c4a24c2952e8bd847e528ac7e9f` (2.202.320 bytes)

> Faça backup do SD antes de trocar de firmware.

## Controles

| Ação | Tecla |
|---|---|
| Navegar | `;` `.` `,` `/` ou WASD nos games |
| Confirmar | Enter |
| Voltar | DEL / BACK |
| Games: A / B | `L` / `K` |
| Games: Start / Select | Enter ou `1` / Espaço ou `2` |

## BadUSB

Módulo único: scripts DuckyScript (`.txt`/`.ducky`) em `/badusb` no SD + payloads de controle embutidos (hello, lock, mute). Tela de confirmação antes de executar; BACK aborta. Use só nos seus dispositivos ou com autorização.

## Games GB/GBC

Emulador Game Boy / Game Boy Color (core Walnut-CGB, MIT).

**Nenhuma ROM incluída.** Coloque suas ROMs em `/games/*.gb` ou
`/games/*.gbc` no cartão SD. Save SRAM em `.sav` ao lado da ROM,
salvo ao sair e periodicamente durante o jogo. Sem som nesta versão.

## Gallery

Coloque imagens em `/gallery` no SD: JPG, PNG, BMP e GIF animado,
em tela cheia. Navegue com cima/baixo, volte com BACK.

## WebUI

Abra **WEBUI** no aparelho e conecte no ponto de acesso `REAPER_OS`
(senha `reaper123`), depois acesse `192.168.4.1`. A WebUI tem menu
completo no visual branco/preto do firmware, caveira tremendo no topo:

- **Início** — status rápido e atalhos
- **Módulos** — lista com busca; abrir um módulo encerra a WebUI e o
  abre no aparelho (ferramentas de ataque de rádio só no aparelho)
- **Sistema** — bateria, heap, uptime, SD, clientes e reiniciar
- **Arquivos** — navegar no SD, baixar e apagar arquivos
- **Logs** — ver, baixar e apagar
- **Configurações** — brilho, volume, mudo e sons

## Build

Requer [PlatformIO](https://platformio.org/).

```bash
pio run -e cardputer_adv
```

O binário sai em `.pio/build/cardputer_adv/firmware.bin`.

## Hardware

- M5Stack Cardputer ADV (ESP32-S3, tela 240×135, teclado 56 teclas)
- Cap CC1101 & NFC (CC1101 sub-GHz + ST25R3916)
- Cartão microSD FAT32 para Gallery, Games e instalação

## Uso responsável

Ferramenta de estudo e teste em redes e dispositivos próprios ou com
autorização explícita e por escrito. Você é responsável pelo uso e por
respeitar a legislação aplicável. Sem garantia de qualquer tipo.

## Créditos e licenças

- Base: [BWifiKill-CARDPUTER-ADV](https://github.com/pepeangell5/BWifiKill-CARDPUTER-ADV) por PepeAngell — MIT (ver `LICENSE`)
- Emulador GB/GBC: Walnut-CGB por Mr-PauI, baseado em Peanut-GB — MIT (ver `include/WALNUT-CGB-LICENSE.txt`)
- Bibliotecas: M5Cardputer/M5GFX, AnimatedGIF, RF24, U8g2, ESP32Ping, ESPAsyncWebServer, AsyncTCP, ESP32 BLE Keyboard — licenças dos respectivos projetos

---

## English

Firmware for the **M5Stack Cardputer ADV + Cap CC1101 & NFC** with a
white dot-matrix on black identity: shaking-skull boot animation,
full-screen menu, and the `REAPER_OS` WebUI with the skull pinned on top.

23 modules covering hardware info, USB recon, IR (Philco Roku, TCL,
Samsung AC), net tools, mDNS, Wake-on-LAN, portal detection, BLE recon
and collection, CSI radar, ISS tracker, I2C/GPIO explorer, OUI
inventory, paxcounter, tracker-signature scan, CC1101 RF spectrum,
433 MHz pulse monitor, logic analyzer, own-beacon BLE, read-only NFC
info, SD gallery (JPG/PNG/BMP/GIF) and a GB/GBC emulator
(Walnut-CGB core, no ROMs included — put yours in `/games` on the SD card).

Install via M5Launcher from the SD card, or build with
`pio run -e cardputer_adv`. For study and testing on your own devices
or with explicit written authorization only. No warranty.
