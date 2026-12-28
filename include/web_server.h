#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <WiFi.h>
#include <SD.h>
#include <SPI.h>
#include "app_config.h"
#include "audio_feedback.h"
#ifdef REAPER_CARDPUTER_ADV
#include "cardputer_compat.h"
#endif
#include "SPIFFS.h"

extern AsyncWebServer asyncServer;
extern volatile int webLaunchRequest;
extern int menu_index;
extern const char* menu_labels[];

// REAPER OS WebUI: full menu (status, modules, system, SD files,
// logs, settings). Launching a module ends the AP; the device
// menu is the way back in.
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE HTML><html lang="pt-BR">
<head>
<meta charset="UTF-8">
<title>// REAPER OS</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
*{box-sizing:border-box}
body{font-family:ui-monospace,'Courier New',monospace;background:#000;color:#fff;margin:0;padding:0 14px 28px;
 background-image:radial-gradient(#222 1px,transparent 1px);background-size:18px 18px}
.wrap{max-width:680px;margin:0 auto}
nav{position:sticky;top:0;background:rgba(0,0,0,.92);backdrop-filter:blur(6px);z-index:5;
 display:flex;gap:6px;overflow-x:auto;padding:12px 0;border-bottom:1px solid #2a2a2a}
nav button{flex:0 0 auto;background:#111;color:#bbb;border:1px solid #333;border-radius:999px;
 padding:9px 15px;font:inherit;font-size:.85em;letter-spacing:.08em;cursor:pointer}
nav button.on{background:#fff;color:#000;border-color:#fff;font-weight:700}
.card{background:#0d0d0d;border:1px solid #333;border-radius:14px;padding:18px;margin:14px 0}
.hero{text-align:center;padding:24px 18px 16px}
.skull{width:120px;height:100px;object-fit:contain;image-rendering:pixelated;animation:shake .45s steps(2) infinite}
@keyframes shake{0%{transform:translate(-2px,0)}25%{transform:translate(2px,-1px)}
 50%{transform:translate(-1px,1px)}75%{transform:translate(1px,0)}100%{transform:translate(-2px,0)}}
h1{letter-spacing:.35em;font-size:1.6em;margin:10px 0 4px}
h1 .line{display:inline-block;width:52px;height:3px;background:#fff;vertical-align:middle;margin:0 10px}
.ver{display:inline-block;background:#1c1c1c;border:1px solid #333;border-radius:8px;padding:4px 12px;color:#bbb}
.ver b{color:#fff}
h2{letter-spacing:.18em;font-size:.85em;color:#999;margin:0 0 12px;border-bottom:1px solid #2a2a2a;padding-bottom:8px}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.stat{background:#141414;border:1px solid #2c2c2c;border-radius:10px;padding:12px}
.stat small{display:block;color:#888;letter-spacing:.12em;font-size:.72em;margin-bottom:5px}
.stat b{font-size:1.05em}
.pill{display:block;width:100%;text-align:left;background:#141414;color:#fff;border:1px solid #333;
 border-radius:10px;padding:13px 15px;margin:8px 0;font:inherit;cursor:pointer;text-decoration:none}
.pill:hover,.pill:active{background:#fff;color:#000}
.pill small{color:#888;float:right}
.pill:hover small{color:#333}
.pill:disabled{opacity:.38;cursor:default}
.pill:disabled:hover{background:#141414;color:#fff}
input[type=search],input[type=text]{width:100%;background:#000;color:#fff;border:1px solid #333;
 border-radius:10px;padding:12px 14px;font:inherit;margin:4px 0 10px}
input[type=range]{width:100%;accent-color:#fff}
.row{display:flex;justify-content:space-between;align-items:center;gap:12px;padding:10px 0;border-bottom:1px solid #222}
.row:last-child{border-bottom:0}
.tgl{width:58px;height:30px;border-radius:999px;border:1px solid #444;background:#161616;position:relative;cursor:pointer;flex:0 0 auto}
.tgl:after{content:"";position:absolute;top:3px;left:3px;width:22px;height:22px;border-radius:50%;background:#777;transition:.15s}
.tgl.on{background:#fff}
.tgl.on:after{left:31px;background:#000}
#log-container{height:300px;overflow-y:auto;background:#000;border:1px solid #2a2a2a;border-radius:10px;
 padding:14px;font-size:.85em;line-height:1.45;white-space:pre-wrap}
.file{display:flex;justify-content:space-between;gap:10px;padding:11px 2px;border-bottom:1px solid #222;align-items:center}
.file a{color:#fff}
.file small{color:#888}
.mini{background:#1a1a1a;color:#fff;border:1px solid #3a3a3a;border-radius:8px;padding:7px 11px;font:inherit;font-size:.82em;cursor:pointer}
.mini:hover{background:#fff;color:#000}
.note{color:#999;font-size:.85em;line-height:1.5}
footer{color:#555;font-size:.75em;text-align:center;margin:18px 0}
section{display:none}
section.on{display:block}
</style>
</head>
<body>
<div class="wrap">
<nav id="tabs">
 <button data-t="inicio" class="on">INICIO</button>
 <button data-t="modulos">MODULOS</button>
 <button data-t="sistema">SISTEMA</button>
 <button data-t="arquivos">ARQUIVOS</button>
 <button data-t="logs">LOGS</button>
 <button data-t="config">CONFIG</button>
</nav>

<section id="inicio" class="on">
 <div class="card hero">
  <img class="skull" alt="REAPER" src="data:image/png;base64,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">
  <h1><span class="line"></span>REAPER<span class="line"></span></h1>
  <p><span class="ver">v <b>10.0</b></span></p>
  <p class="note" id="hero-status">Carregando status...</p>
 </div>
 <div class="card"><h2>ATALHOS</h2>
  <button class="pill" onclick="go('modulos')">Modulos <small>abrir</small></button>
  <button class="pill" onclick="go('arquivos')">Arquivos do SD <small>ver</small></button>
  <button class="pill" onclick="go('sistema')">Sistema <small>status</small></button>
  <button class="pill" onclick="go('config')">Configuracoes <small>ajustar</small></button>
 </div>
</section>

<section id="modulos">
 <div class="card"><h2>MODULOS</h2>
  <input type="search" id="q" placeholder="Buscar modulo..." oninput="renderModules()">
  <p class="note">Abrir um modulo encerra a WebUI e a rede REAPER_OS. Para voltar, abra WEBUI no aparelho.</p>
  <div id="module-list"></div>
 </div>
</section>

<section id="sistema">
 <div class="card"><h2>SISTEMA</h2><div class="grid" id="stats"></div></div>
 <div class="card"><h2>APARELHO</h2>
  <button class="pill" onclick="reboot()">Reiniciar <small>agora</small></button>
 </div>
</section>

<section id="arquivos">
 <div class="card"><h2>ARQUIVOS SD</h2>
  <p class="note" id="cwd">/</p>
  <div id="files">Carregando...</div>
 </div>
</section>

<section id="logs">
 <div class="card"><h2>LOGS</h2>
  <div id="log-container">Carregando...</div>
  <button class="pill" onclick="fetchLogs()">Atualizar <small>agora</small></button>
  <a class="pill" href="/download-logs">Baixar logs <small>.txt</small></a>
  <button class="pill" onclick="clearLogs()">Apagar logs <small>permanente</small></button>
 </div>
</section>

<section id="config">
 <div class="card"><h2>CONFIGURACOES</h2>
  <div class="row"><span>Brilho <b id="bright-v"></b></span></div>
  <input type="range" id="bright" min="5" max="100" onchange="saveSettings()">
  <div class="row"><span>Volume <b id="vol-v"></b></span></div>
  <input type="range" id="vol" min="0" max="100" onchange="saveSettings()">
  <div class="row"><span>Mudo</span><button class="tgl" id="mute" onclick="flip(this)"></button></div>
  <div class="row"><span>Sons do menu</span><button class="tgl" id="menu-snd" onclick="flip(this)"></button></div>
  <div class="row"><span>Sons de monitoramento</span><button class="tgl" id="mon-snd" onclick="flip(this)"></button></div>
  <p class="note" id="cfg-note"></p>
 </div>
 <div class="card"><h2>REDE</h2>
  <div class="row"><span>SSID</span><b>REAPER_OS</b></div>
  <div class="row"><span>Endereco</span><b>192.168.4.1</b></div>
 </div>
</section>
<footer>// REAPER OS &middot; Cardputer ADV</footer>
</div>
<script>
let MODULES=[];
function go(id){document.querySelectorAll('section').forEach(s=>s.classList.toggle('on',s.id===id));
 document.querySelectorAll('#tabs button').forEach(b=>b.classList.toggle('on',b.dataset.t===id));
 window.scrollTo(0,0);
 if(id==='arquivos')loadFiles(curPath);
 if(id==='logs')fetchLogs();
 if(id==='sistema'||id==='inicio')loadStatus();
 if(id==='config')loadSettings();}
document.querySelectorAll('#tabs button').forEach(b=>b.onclick=()=>go(b.dataset.t));
function esc(s){return s.replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
async function loadStatus(){try{let d=await(await fetch('/api/status')).json();
 document.getElementById('hero-status').textContent=
  'Bateria '+d.battery+'%'+(d.charging?' (carregando)':'')+' · SD '+(d.sd?'ok':'ausente')+' · '+d.clients+' cliente(s)';
 let rows=[['Versao','v'+d.version],['Bateria',d.battery+'%'+(d.charging?' +':'')],
  ['Heap livre',Math.round(d.heap/1024)+' KB'],['Uptime',Math.floor(d.uptime/60)+' min'],
  ['SD',d.sd?(d.sd_mb+' MB'):'ausente'],['Clientes AP',d.clients],
  ['IP',d.ip],['Chip',d.chip],['Flash',Math.round(d.flash/1048576)+' MB'],
  ['Modulo atual',d.module]];
 document.getElementById('stats').innerHTML=rows.map(r=>
  '<div class="stat"><small>'+r[0]+'</small><b>'+esc(String(r[1]))+'</b></div>').join('');
}catch(e){document.getElementById('hero-status').textContent='Sem resposta do aparelho.'}}
async function loadModules(){MODULES=await(await fetch('/api/modules')).json();renderModules()}
function renderModules(){let q=document.getElementById('q').value.toLowerCase();
 document.getElementById('module-list').innerHTML=MODULES
  .filter(m=>m.name.toLowerCase().includes(q))
  .map(m=>'<button class="pill" '+(m.launch?'':'disabled')+' onclick="launch('+m.id+',\''+esc(m.name)+'\')">'
   +esc(m.name)+'<small>'+(m.launch?esc(m.group):'no aparelho')+'</small></button>').join('')
  ||'<p class="note">Nada encontrado.</p>'}
async function launch(id,name){if(!confirm('Abrir '+name+' no aparelho? A WebUI vai encerrar.'))return;
 await fetch('/api/launch?id='+id,{method:'POST'});
 document.body.innerHTML='<div class="wrap"><div class="card hero"><h1>REAPER</h1>'+
 '<p class="note">'+esc(name)+' aberto no aparelho.<br>Reconecte em REAPER_OS e abra WEBUI para voltar.</p></div></div>'}
let curPath='/';
async function loadFiles(p){curPath=p;document.getElementById('cwd').textContent=p;
 let box=document.getElementById('files');box.textContent='Carregando...';
 try{let d=await(await fetch('/api/files?path='+encodeURIComponent(p))).json();
  if(!d.sd){box.innerHTML='<p class="note">SD nao detectado.</p>';return}
  let h='';
  if(p!=='/'){let up=p.replace(/\/[^\/]+\/?$/,'')||'/';
   h+='<div class="file"><a href="#" onclick="loadFiles(\''+up+'\');return false">.. voltar</a></div>'}
  h+=d.entries.map(e=>{
   let full=(p==='/'?'':p)+'/'+e.name;
   if(e.dir)return '<div class="file"><a href="#" onclick="loadFiles(\''+full+'\');return false">'
     +esc(e.name)+'/</a><small>pasta</small></div>';
   return '<div class="file"><span>'+esc(e.name)+' <small>'+e.size+' B</small></span><span>'
     +'<a class="mini" href="/api/download?path='+encodeURIComponent(full)+'">baixar</a> '
     +'<button class="mini" onclick="delFile(\''+full+'\')">apagar</button></span></div>'}).join('');
  box.innerHTML=h||'<p class="note">Pasta vazia.</p>';
 }catch(e){box.innerHTML='<p class="note">Erro ao ler o SD.</p>'}}
async function delFile(p){if(!confirm('Apagar '+p+'?'))return;
 await fetch('/api/delete?path='+encodeURIComponent(p),{method:'POST'});loadFiles(curPath)}
function fetchLogs(){fetch('/get-logs').then(r=>r.text()).then(d=>{
 const c=document.getElementById('log-container');
 c.innerText=d.trim()===""?"Sem registros ainda...":d;c.scrollTop=c.scrollHeight;});}
function clearLogs(){if(confirm("Apagar todos os logs?")){
 fetch('/clear-logs').then(r=>r.text()).then(d=>{alert(d);fetchLogs();});}}
function flip(el){el.classList.toggle('on');saveSettings()}
async function loadSettings(){let d=await(await fetch('/api/settings')).json();
 document.getElementById('bright').value=d.brightness;
 document.getElementById('vol').value=d.volume;
 document.getElementById('bright-v').textContent=d.brightness+'%';
 document.getElementById('vol-v').textContent=d.volume+'%';
 document.getElementById('mute').classList.toggle('on',d.muted);
 document.getElementById('menu-snd').classList.toggle('on',d.menu_sounds);
 document.getElementById('mon-snd').classList.toggle('on',d.monitor_sounds);}
async function saveSettings(){
 let b=document.getElementById('bright').value,v=document.getElementById('vol').value;
 document.getElementById('bright-v').textContent=b+'%';
 document.getElementById('vol-v').textContent=v+'%';
 let q='brightness='+b+'&volume='+v
  +'&muted='+(document.getElementById('mute').classList.contains('on')?1:0)
  +'&menu_sounds='+(document.getElementById('menu-snd').classList.contains('on')?1:0)
  +'&monitor_sounds='+(document.getElementById('mon-snd').classList.contains('on')?1:0);
 await fetch('/api/settings?'+q,{method:'POST'});
 document.getElementById('cfg-note').textContent='Salvo.';}
async function reboot(){if(!confirm('Reiniciar o aparelho?'))return;
 await fetch('/api/reboot',{method:'POST'});alert('Reiniciando...')}
loadStatus();loadModules();setInterval(loadStatus,8000);
</script>
</body>
</html>
)rawliteral";

namespace {

bool webSdReady() {
    static bool tried = false;
    static bool ok = false;
    if (!tried) {
        tried = true;
        SPI.begin(40, 39, 14, 12);
        ok = SD.begin(12, SPI);
    }
    return ok;
}

String jsonEscape(const String& s) {
    String out;
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if ((uint8_t)c < 0x20) out += ' ';
        else out += c;
    }
    return out;
}

bool launchable(int id) {
    // Radio-attack tools stay on-device only; the WebUI never
    // starts them remotely.
    switch (id) {
        case 7: case 8: case 9: case 10: case 11:
        case 12: case 13: case 15: case 16: case 29:
            return false;
        default:
            return id >= 0 && id < 55;
    }
}

const char* moduleGroup(int id) {
    if (id >= 32) return "REAPER";
    if (id == 19 || id == 52 || id == 53) return "Games";
    if (id == 18 || id == 20 || id == 30) return "Sistema";
    if (id == 4 || id == 17 || id == 21 || id == 22) return "Bluetooth";
    if (id == 3 || id >= 23) return "RF";
    return "WiFi";
}

int brightnessPercent() {
#ifdef REAPER_CARDPUTER_ADV
    uint8_t raw = cardputerBrightness();
    if (raw <= 20) return 0;
    return (uint16_t)(raw - 20) * 100 / 235;
#else
    return 0;
#endif
}

} // namespace

void startWebServer() {
    if (!SPIFFS.begin(true)) Serial.println("[REAPER] SPIFFS erro");

    WiFi.softAPdisconnect(true);
    delay(100);
    WiFi.mode(WIFI_OFF);
    delay(100);
    WiFi.mode(WIFI_AP);
    bool apStarted = WiFi.softAP(AppConfig::WEB_AP_SSID, AppConfig::WEB_AP_PASSWORD, 6);
    if (!apStarted) Serial.println("[REAPER] AP WebUI nao iniciou");

    asyncServer.reset();

    asyncServer.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(200, "text/html", index_html);
    });

    asyncServer.on("/api/status", HTTP_GET, [](AsyncWebServerRequest* request) {
        bool sd = webSdReady();
        int batt = -1;
        bool charging = false;
#ifdef REAPER_CARDPUTER_ADV
        batt = cardputerBatteryLevel();
        charging = cardputerIsCharging();
#endif
        char buf[512];
        snprintf(buf, sizeof(buf),
            "{\"version\":\"10.0\",\"battery\":%d,\"charging\":%s,"
            "\"heap\":%u,\"uptime\":%lu,\"sd\":%s,\"sd_mb\":%lu,"
            "\"clients\":%u,\"ip\":\"%s\",\"chip\":\"%s\","
            "\"flash\":%u,\"module\":\"%s\"}",
            batt, charging ? "true" : "false",
            (unsigned)ESP.getFreeHeap(), (unsigned long)(millis() / 1000),
            sd ? "true" : "false",
            sd ? (unsigned long)(SD.cardSize() / (1024 * 1024)) : 0UL,
            WiFi.softAPgetStationNum(),
            WiFi.softAPIP().toString().c_str(),
            ESP.getChipModel(), (unsigned)ESP.getFlashChipSize(),
            (menu_index >= 0 && menu_index < 55) ? menu_labels[menu_index] : "-");
        request->send(200, "application/json", buf);
    });

    asyncServer.on("/api/modules", HTTP_GET, [](AsyncWebServerRequest* request) {
        String out = "[";
        for (int i = 0; i < 55; i++) {
            if (i) out += ",";
            out += "{\"id\":" + String(i) + ",\"name\":\"" + jsonEscape(menu_labels[i]) +
                   "\",\"group\":\"" + moduleGroup(i) + "\",\"launch\":" +
                   (launchable(i) ? "true" : "false") + "}";
        }
        out += "]";
        request->send(200, "application/json", out);
    });

    asyncServer.on("/api/launch", HTTP_POST, [](AsyncWebServerRequest* request) {
        int id = request->hasParam("id") ? request->getParam("id")->value().toInt() : -1;
        if (!launchable(id)) {
            request->send(403, "text/plain", "Modulo somente no aparelho.");
            return;
        }
        webLaunchRequest = id;
        request->send(200, "text/plain", "Abrindo no aparelho...");
    });

    asyncServer.on("/api/files", HTTP_GET, [](AsyncWebServerRequest* request) {
        String path = request->hasParam("path") ? request->getParam("path")->value() : "/";
        if (!webSdReady()) {
            request->send(200, "application/json", "{\"sd\":false,\"entries\":[]}");
            return;
        }
        File dir = SD.open(path);
        if (!dir || !dir.isDirectory()) {
            request->send(200, "application/json", "{\"sd\":true,\"entries\":[]}");
            return;
        }
        String out = "{\"sd\":true,\"entries\":[";
        bool first = true;
        File entry = dir.openNextFile();
        int count = 0;
        while (entry && count < 200) {
            if (!first) out += ",";
            first = false;
            out += "{\"name\":\"" + jsonEscape(String(entry.name())) +
                   "\",\"dir\":" + (entry.isDirectory() ? "true" : "false") +
                   ",\"size\":" + String((unsigned long)entry.size()) + "}";
            entry = dir.openNextFile();
            count++;
        }
        out += "]}";
        request->send(200, "application/json", out);
    });

    asyncServer.on("/api/download", HTTP_GET, [](AsyncWebServerRequest* request) {
        String path = request->hasParam("path") ? request->getParam("path")->value() : "";
        if (!webSdReady() || path.isEmpty() || !SD.exists(path)) {
            request->send(404, "text/plain", "Arquivo nao encontrado.");
            return;
        }
        request->send(SD, path, "application/octet-stream", true);
    });

    asyncServer.on("/api/delete", HTTP_POST, [](AsyncWebServerRequest* request) {
        String path = request->hasParam("path") ? request->getParam("path")->value() : "";
        if (!webSdReady() || path.isEmpty() || path == "/") {
            request->send(400, "text/plain", "Caminho invalido.");
            return;
        }
        bool ok = SD.remove(path);
        request->send(ok ? 200 : 500, "text/plain", ok ? "Apagado." : "Nao apagou.");
    });

    asyncServer.on("/api/settings", HTTP_GET, [](AsyncWebServerRequest* request) {
        char buf[256];
        snprintf(buf, sizeof(buf),
            "{\"brightness\":%d,\"volume\":%u,\"muted\":%s,"
            "\"menu_sounds\":%s,\"monitor_sounds\":%s}",
            brightnessPercent(), AudioFeedback::volume(),
            AudioFeedback::muted() ? "true" : "false",
            AudioFeedback::menuSounds() ? "true" : "false",
            AudioFeedback::monitorSounds() ? "true" : "false");
        request->send(200, "application/json", buf);
    });

    asyncServer.on("/api/settings", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (request->hasParam("brightness")) {
            int p = constrain(request->getParam("brightness")->value().toInt(), 0, 100);
#ifdef REAPER_CARDPUTER_ADV
            cardputerSetBrightness((uint8_t)(20 + (p * 235 / 100)));
#endif
        }
        if (request->hasParam("volume"))
            AudioFeedback::setVolume((uint8_t)constrain(
                request->getParam("volume")->value().toInt(), 0, 100));
        if (request->hasParam("muted"))
            AudioFeedback::setMuted(request->getParam("muted")->value() == "1");
        if (request->hasParam("menu_sounds"))
            AudioFeedback::setMenuSounds(request->getParam("menu_sounds")->value() == "1");
        if (request->hasParam("monitor_sounds"))
            AudioFeedback::setMonitorSounds(request->getParam("monitor_sounds")->value() == "1");
        AudioFeedback::saveSettings();
        request->send(200, "text/plain", "Salvo.");
    });

    asyncServer.on("/api/reboot", HTTP_POST, [](AsyncWebServerRequest* request) {
        request->send(200, "text/plain", "Reiniciando...");
        delay(300);
        ESP.restart();
    });

    asyncServer.on("/get-logs", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (SPIFFS.exists(AppConfig::LOG_FILE_PATH)) {
            request->send(SPIFFS, AppConfig::LOG_FILE_PATH, "text/plain");
        } else {
            request->send(200, "text/plain", "");
        }
    });

    asyncServer.on("/download-logs", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (SPIFFS.exists(AppConfig::LOG_FILE_PATH)) {
            request->send(SPIFFS, AppConfig::LOG_FILE_PATH, "text/plain", true);
        } else {
            request->send(200, "text/plain", "Sem logs ainda.");
        }
    });

    asyncServer.on("/clear-logs", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (SPIFFS.remove(AppConfig::LOG_FILE_PATH)) {
            request->send(200, "text/plain", "Logs apagados.");
        } else {
            request->send(200, "text/plain", "Nada para apagar.");
        }
    });

    asyncServer.begin();
}
#endif
