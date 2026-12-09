#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <RadioLib.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <ArduinoJson.h>
#include "protocol.h"

// ============================================================================
// INSTANCIAS HARDWARE ESTACIÓN BASE (HELTEC WIRELESS TRACKER V1.1)
// ============================================================================
SPIClass loraSPI(FSPI);
SX1262 radio = new Module(HELTEC_LORA_NSS, HELTEC_LORA_DIO1, HELTEC_LORA_RST, HELTEC_LORA_BUSY, loraSPI);

SPIClass tftSPI(HSPI);
Adafruit_ST7735 tft = Adafruit_ST7735(&tftSPI, HELTEC_TFT_CS, HELTEC_TFT_DC, HELTEC_TFT_RST);

DNSServer dnsServer;
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

// Cola dun comando pendente para enviar na xanela RX inmediata tras recibir un paquete do colar
volatile bool hasPendingCmd = false;
BaseCommandPacket pendingCmdPkt;

// Interrupción DIO1 do SX1262 ao recibir paquete
volatile bool loraRxFlag = false;
#if defined(ESP8266) || defined(ESP32)
IRAM_ATTR
#endif
void onLoRaDio1Isr() {
    loraRxFlag = true;
}

// Estado decodificado do último paquete de 12 Bytes recibido
struct DecodedTelemetry {
    uint32_t packetCount = 0;
    bool     wifiFallback = false;
    bool     modTrainOk   = false;
    bool     modHealthOk  = false;
    double   lat          = 0.0;
    double   lon          = 0.0;
    char     bssidStr[18] = "00:00:00:00:00:00";
    int8_t   wifiRssi     = 0;
    uint8_t  apCount      = 0;
    int16_t  altitudeM    = 0;
    float    heatTempC    = 0.0f;
    uint8_t  respRpm      = 0;
    uint8_t  barksMod4    = 0;
    uint8_t  batPct       = 0;
    float    batVolt      = 0.0f;
    uint8_t  dogState     = 0;
    float    loraRssi     = 0.0f;
    float    loraSnr      = 0.0f;
    char     rawHex[37]   = "--";
} latest;

// ============================================================================
// INTERFAZ WEB MÓBIL EMBEBIDA EN GALEGO (BUSCA + CONFIGURACIÓN MODULAR)
// ============================================================================
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="gl">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
  <title>K9 Guardian — Estación Base Heltec</title>
  <link rel="stylesheet" href="https://unpkg.com/leaflet@1.9.4/dist/leaflet.css"/>
  <script src="https://unpkg.com/leaflet@1.9.4/dist/leaflet.js"></script>
  <style>
    :root {
      --bg:#0d1117; --card:#161b22; --border:#30363d; --text:#f0f6fc;
      --sub:#8b949e; --green:#3fb950; --blue:#58a6ff; --warn:#e3b341;
      --red:#ff7b72; --purple:#bc8cff;
    }
    *{box-sizing:border-box;margin:0;padding:0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;}
    body{background:var(--bg);color:var(--text);padding-bottom:66px;}
    header{background:var(--card);border-bottom:1px solid var(--border);padding:12px 14px;display:flex;justify-content:space-between;align-items:center;position:sticky;top:0;z-index:900;}
    h1{font-size:1.02rem;font-weight:700;}
    .sub-hdr{font-size:0.68rem;color:var(--sub);}
    .badge{font-size:0.68rem;padding:4px 9px;border-radius:99px;font-weight:700;background:#1f6feb26;color:var(--blue);border:1px solid #1f6feb;}
    .mod-bar{background:#11161d;border-bottom:1px solid #21262d;padding:6px 14px;display:flex;gap:6px;align-items:center;font-size:0.66rem;flex-wrap:wrap;}
    .chip{padding:2px 7px;border-radius:6px;background:var(--card);border:1px solid var(--border);color:var(--sub);font-weight:700;}
    .chip.on{background:#23863626;border-color:#2ea04388;color:var(--green);}
    .wrap{max-width:560px;margin:0 auto;padding:10px;display:flex;flex-direction:column;gap:10px;}
    .card{background:var(--card);border:1px solid var(--border);border-radius:12px;padding:11px;}
    .title{font-size:0.7rem;font-weight:700;color:var(--sub);text-transform:uppercase;margin-bottom:7px;display:flex;justify-content:space-between;}
    #map-box{height:230px;border-radius:10px;overflow:hidden;position:relative;border:1px solid var(--border);}
    #map{width:100%;height:100%;background:#121921;}
    .compass{display:none;position:absolute;inset:0;background:#161b22f2;z-index:500;flex-direction:column;align-items:center;justify-content:center;}
    .needle{width:0;height:0;border-left:12px solid transparent;border-right:12px solid transparent;border-bottom:46px solid var(--red);transform-origin:50% 80%;margin:12px 0;transition:transform .25s;}
    .bssid{display:none;margin-top:7px;padding:6px 9px;border-radius:8px;background:#9e6a0326;border:1px solid var(--warn);font-size:0.72rem;color:var(--warn);}
    .grid3{display:grid;grid-template-columns:repeat(3,1fr);gap:7px;}
    .grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px;}
    .stat{background:#0d111799;border:1px solid #21262d;border-radius:9px;padding:7px 5px;text-align:center;}
    .stat .l{font-size:0.62rem;color:var(--sub);text-transform:uppercase;}
    .stat .v{font-size:1rem;font-weight:700;margin-top:2px;}
    button{padding:11px 9px;border-radius:9px;border:1px solid var(--border);background:#21262d;color:var(--text);font-weight:700;font-size:0.82rem;cursor:pointer;}
    button:active{transform:scale(0.98);}
    .btn-us{border-color:#8957e5;background:#8957e522;color:#e2c5ff;}
    .btn-lost{width:100%;margin-top:8px;background:#b62324;border:none;color:#fff;}
    .btn-save{width:100%;background:#238636;border:none;color:#fff;padding:12px;}
    .hex{font-family:monospace;font-size:0.72rem;background:#090c10;padding:7px;border-radius:7px;color:#79c0ff;border:1px solid #21262d;}
    input,select{width:100%;padding:8px;border-radius:8px;border:1px solid var(--border);background:#0d1117;color:var(--text);font-size:0.82rem;}
    .tab-view{display:none;}
    .tab-view.active{display:flex;flex-direction:column;gap:10px;}
    nav{position:fixed;bottom:0;left:0;right:0;background:var(--card);border-top:1px solid var(--border);display:grid;grid-template-columns:1fr 1fr;padding:8px 12px;gap:8px;z-index:950;}
    .nav-btn{background:transparent;border:1px solid transparent;color:var(--sub);padding:8px;}
    .nav-btn.active{background:#21262d;color:var(--blue);border-color:var(--border);}
  </style>
</head>
<body>
  <header>
    <div>
      <h1>🐕 K9 Guardian Heltec</h1>
      <div class="sub-hdr">SX1262 868.1 MHz • Trama Binaria 12 Bytes</div>
    </div>
    <span id="hdr-mode" class="badge">AGARDANDO RX</span>
  </header>

  <div class="mod-bar">
    <span>MÓDULOS:</span>
    <span class="chip on">CORE GNSS+WiFi</span>
    <span id="c-train" class="chip">DRV8833 25kHz</span>
    <span id="c-health" class="chip">SAÚDE NIVEL 1</span>
  </div>

  <div class="wrap">
    <!-- PESTAÑA 1: RASTREXO E SAÚDE -->
    <div id="view-search" class="tab-view active">
      <div class="card" style="padding:6px;">
        <div id="map-box">
          <div id="map"></div>
          <div id="compass" class="compass">
            <div style="font-size:0.72rem;color:var(--sub);">MODO BRÚXULA SEN INTERNET</div>
            <div id="needle" class="needle"></div>
            <div id="dist-lbl" style="font-size:1.3rem;font-weight:800;color:var(--blue);">0 m</div>
          </div>
        </div>
        <div id="bssid-box" class="bssid">🏠 Interior Wi-Fi BSSID: <strong id="bssid-val">--</strong> (<span id="bssid-rssi">0</span> dBm)</div>
      </div>

      <div class="grid3">
        <div class="stat"><div class="l">Estado</div><div id="st-val" class="v" style="color:var(--green);">--</div></div>
        <div class="stat"><div class="l">Batería</div><div id="bat-val" class="v">--%</div></div>
        <div class="stat"><div class="l">Sinal LoRa</div><div id="rssi-val" class="v">-- dBm</div></div>
      </div>

      <div class="card" id="health-card">
        <div class="title"><span>🩺 Saúde Nivel 1 (I2C/I2S)</span><span id="h-status">Auto-Discovery</span></div>
        <div class="grid3">
          <div class="stat"><div class="l">Índice Térmico</div><div id="temp-val" class="v">-- °C</div></div>
          <div class="stat"><div class="l">Respiración</div><div id="resp-val" class="v">-- rpm</div></div>
          <div class="stat"><div class="l">Altitude/Ladr.</div><div id="alt-val" class="v">--</div></div>
        </div>
      </div>

      <div class="card">
        <div class="title"><span>🦮 Adestramento (25 kHz) e Busca</span><span>Downlink Clase A</span></div>
        <div class="grid2" id="train-btns">
          <button class="btn-us" onclick="sendCmd(1, 450, 50)">〰️ Ultrasón 25 kHz</button>
          <button onclick="sendCmd(2, 400, 80)">📳 Vibración Háptica</button>
        </div>
        <button id="btn-lost" class="btn-lost" onclick="toggleLost()">🚨 ACTIVAR MODO CAN PERDIDO (1 Hz)</button>
      </div>

      <div class="card">
        <div class="title"><span>📦 Payload 12 Bytes + CRC6</span><span id="snr-val">SNR: -- dB</span></div>
        <div id="hex-val" class="hex">-- -- -- -- -- -- -- -- -- -- -- --</div>
      </div>
    </div>

    <!-- PESTAÑA 2: CONFIGURACIÓN -->
    <div id="view-cfg" class="tab-view">
      <div class="card">
        <div class="title"><span>🔋 Ciclo Deep Sleep e Radio SX1262</span><span>Vext GPIO 3</span></div>
        <div class="grid2">
          <div>
            <label style="font-size:0.72rem;color:var(--sub);">Intervalo Deep Sleep (s)</label>
            <select id="cfg-sleep">
              <option value="15">15 segundos</option>
              <option value="30" selected>30 segundos</option>
              <option value="120">120 segundos (Eco)</option>
            </select>
          </div>
          <div>
            <label style="font-size:0.72rem;color:var(--sub);">Spreading Factor</label>
            <select id="cfg-sf">
              <option value="7" selected>SF7 (41 ms)</option>
              <option value="9">SF9 (144 ms)</option>
              <option value="10">SF10 (288 ms)</option>
            </select>
          </div>
        </div>
      </div>

      <div class="card">
        <div class="title"><span>〰️ Frecuencia Ultrasónica Canina</span><span>Inaudible &gt;20kHz</span></div>
        <label style="font-size:0.75rem;">Frecuencia: <strong id="f-txt" style="color:var(--purple);">25.0 kHz</strong></label>
        <input type="range" id="cfg-freq" min="22.0" max="27.5" step="0.5" value="25.0"
               oninput="document.getElementById('f-txt').innerText=parseFloat(this.value).toFixed(1)+' kHz'">
      </div>

      <button class="btn-save" onclick="applyCfg()">💾 ENVIAR CONFIGURACIÓN NA PRÓXIMA XANELA RX</button>
    </div>
  </div>

  <nav>
    <button id="tab-b1" class="nav-btn active" onclick="switchTab('search')">📍 Rastrexo e Saúde</button>
    <button id="tab-b2" class="nav-btn" onclick="switchTab('cfg')">⚙️ Configuración</button>
  </nav>

  <script>
    const ws = new WebSocket(`ws://${location.host}/ws`);
    let map=null, dogM=null, meM=null, meLat=null, meLon=null, dogLat=0, dogLon=0, lostOn=false;

    function switchTab(t){
      document.getElementById('view-search').classList.toggle('active', t==='search');
      document.getElementById('view-cfg').classList.toggle('active', t==='cfg');
      document.getElementById('tab-b1').classList.toggle('active', t==='search');
      document.getElementById('tab-b2').classList.toggle('active', t==='cfg');
      if(t==='search' && map) setTimeout(()=>map.invalidateSize(), 100);
    }

    try {
      map = L.map('map',{zoomControl:false}).setView([43.0104, -7.5561], 16);
      L.tileLayer('https://{s}.basemaps.cartocdn.com/dark_all/{z}/{x}/{y}{r}.png',{maxZoom:19}).addTo(map);
      dogM = L.circleMarker([43.0104,-7.5561],{radius:8,fillColor:'#58a6ff',color:'#fff',weight:2,fillOpacity:1}).addTo(map);
      meM  = L.circleMarker([43.0099,-7.5567],{radius:6,fillColor:'#3fb950',color:'#fff',weight:2,fillOpacity:1}).addTo(map);
    } catch(e) {
      document.getElementById('compass').style.display='flex';
    }

    if("geolocation" in navigator){
      navigator.geolocation.watchPosition(p=>{
        meLat=p.coords.latitude; meLon=p.coords.longitude;
        if(meM) meM.setLatLng([meLat, meLon]);
      }, null, {enableHighAccuracy:true});
    }

    ws.onmessage = (ev) => {
      const d = JSON.parse(ev.data);
      document.getElementById('hdr-mode').innerText = d.wifi ? 'WIFI BSSID' : 'GNSS FIX';
      document.getElementById('c-train').classList.toggle('on', d.modTrain);
      document.getElementById('c-health').classList.toggle('on', d.modHealth);

      const stNames = ['Repouso','Paseo','Carreira','Alerta!'];
      document.getElementById('st-val').innerText = stNames[d.state] || '--';
      document.getElementById('bat-val').innerText = `${d.batPct}% (${d.batV.toFixed(2)}V)`;
      document.getElementById('rssi-val').innerText = `${d.rssi.toFixed(0)} dBm`;
      document.getElementById('snr-val').innerText = `SNR: ${d.snr.toFixed(1)} dB`;
      document.getElementById('hex-val').innerText = d.hex;

      const bssidBox = document.getElementById('bssid-box');
      if(d.wifi){
        bssidBox.style.display='block';
        document.getElementById('bssid-val').innerText = d.bssid;
        document.getElementById('bssid-rssi').innerText = d.wifiRssi;
      } else {
        bssidBox.style.display='none';
        dogLat = d.lat; dogLon = d.lon;
        if(map && dogM && dogLat !== 0){
          dogM.setLatLng([dogLat, dogLon]);
          map.setView([dogLat, dogLon]);
        }
      }

      if(d.modHealth){
        document.getElementById('temp-val').innerText = `${d.temp.toFixed(1)} °C`;
        document.getElementById('resp-val').innerText = `${d.resp} rpm`;
        document.getElementById('alt-val').innerText = `Ladr: ${d.barks}`;
      } else {
        document.getElementById('temp-val').innerText = '--';
        document.getElementById('resp-val').innerText = '--';
        document.getElementById('alt-val').innerText = `${d.alt} m`;
      }
    };

    function sendCmd(cmd, p1, p2){
      const fKhz = parseFloat(document.getElementById('cfg-freq').value || '25.0');
      const param2 = (cmd === 1) ? Math.round((fKhz - 20.0) * 10) : p2;
      if(ws.readyState === WebSocket.OPEN){
        ws.send(JSON.stringify({cmd:cmd, p1:p1, p2:param2}));
      }
    }

    function toggleLost(){
      lostOn = !lostOn;
      sendCmd(lostOn ? 3 : 4, 0, 0);
      const b = document.getElementById('btn-lost');
      b.innerText = lostOn ? '✅ DESACTIVAR MODO PERDIDO (Voltar a Deep Sleep)' : '🚨 ACTIVAR MODO CAN PERDIDO (1 Hz)';
      b.style.background = lostOn ? '#238636' : '#b62324';
    }

    function applyCfg(){
      const slp = parseInt(document.getElementById('cfg-sleep').value, 10);
      const sf  = parseInt(document.getElementById('cfg-sf').value, 10);
      sendCmd(5, slp, sf);
      switchTab('search');
    }
  </script>
</body>
</html>
)rawliteral";

// ============================================================================
// FUNCIÓNS DE PANTALLA TFT, WEBSOCKET E SAÍDA SERIAL JSON PARA NODE-RED
// ============================================================================
void updateBaseTft() {
    tft.fillScreen(ST77XX_BLACK);
    tft.setTextSize(1);

    tft.setTextColor(ST77XX_YELLOW);
    tft.setCursor(4, 4);
    tft.print("BASE HELTEC SX1262 (AP)");

    tft.setTextColor(ST77XX_CYAN);
    tft.setCursor(4, 18);
    tft.printf("PKT #%lu | %.0fdBm SNR:%.1f",
               (unsigned long)latest.packetCount, latest.loraRssi, latest.loraSnr);

    tft.setTextColor(latest.wifiFallback ? ST77XX_ORANGE : ST77XX_GREEN);
    tft.setCursor(4, 32);
    if (latest.wifiFallback) {
        tft.printf("WiFi:%s", latest.bssidStr);
    } else {
        tft.printf("GPS:%.4f, %.4f", latest.lat, latest.lon);
    }

    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(4, 46);
    tft.printf("Bat:%u%% (%.2fV) T:%d H:%d",
               latest.batPct, latest.batVolt, latest.modTrainOk, latest.modHealthOk);

    tft.setCursor(4, 60);
    tft.print("WiFi: CollarPerro_Base");
}

void publishJsonToWebAndNodeRed() {
    JsonDocument doc;
    doc["id"]        = latest.packetCount;
    doc["wifi"]      = latest.wifiFallback;
    doc["modTrain"]  = latest.modTrainOk;
    doc["modHealth"] = latest.modHealthOk;
    doc["lat"]       = latest.lat;
    doc["lon"]       = latest.lon;
    doc["bssid"]     = latest.bssidStr;
    doc["wifiRssi"]  = latest.wifiRssi;
    doc["apCount"]   = latest.apCount;
    doc["alt"]       = latest.altitudeM;
    doc["temp"]      = latest.heatTempC;
    doc["resp"]      = latest.respRpm;
    doc["barks"]     = latest.barksMod4;
    doc["batPct"]    = latest.batPct;
    doc["batV"]      = latest.batVolt;
    doc["state"]     = latest.dogState;
    doc["rssi"]      = latest.loraRssi;
    doc["snr"]       = latest.loraSnr;
    doc["hex"]       = latest.rawHex;

    String jsonOut;
    serializeJson(doc, jsonOut);

    // 1. Emitir por WebSocket a todos os móbiles conectados ao SoftAP
    ws.textAll(jsonOut);

    // 2. Emitir liña JSON limpa por USB-CDC Serial para integración directa con Node-RED (Fase 4 Rúbrica)
    Serial.println(jsonOut);
}

void queueDownlinkCommand(uint8_t cmd, uint16_t p1, uint8_t p2) {
    BaseCommandPacket pkt;
    pkt.magic  = 0xB9;
    pkt.cmd    = cmd;
    pkt.param1 = p1;
    pkt.param2 = p2;
    pkt.crc6   = computeCRC6((uint8_t*)&pkt, sizeof(BaseCommandPacket) - 1, 0);

    pendingCmdPkt = pkt;
    hasPendingCmd = true;
}

void onWsEvent(AsyncWebSocket *srv, AsyncWebSocketClient *client, AwsEventType type,
               void *arg, uint8_t *data, size_t len) {
    if (type == WS_EVT_DATA) {
        AwsFrameInfo *info = (AwsFrameInfo*)arg;
        if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
            JsonDocument doc;
            if (!deserializeJson(doc, data, len)) {
                uint8_t  cmd = doc["cmd"] | 0;
                uint16_t p1  = doc["p1"]  | 0;
                uint8_t  p2  = doc["p2"]  | 0;
                queueDownlinkCommand(cmd, p1, p2);
            }
        }
    }
}

void processReceived12BytePayload(const uint8_t* raw) {
    CollarPayload12B pkt;
    memcpy(&pkt, raw, sizeof(CollarPayload12B));

    uint8_t rxState = pkt.state_and_crc6 & 0x03;
    uint8_t rxCrc6  = (pkt.state_and_crc6 >> 2) & 0x3F;
    uint8_t calcCrc = computeCRC6(raw, 11, rxState);

    if (rxCrc6 != calcCrc) {
        Serial.println("{\"error\":\"CRC6_MISMATCH\"}");
        return;
    }

    latest.packetCount++;
    latest.dogState     = rxState;
    latest.loraRssi     = radio.getRSSI();
    latest.loraSnr      = radio.getSNR();

    uint8_t bat5        = pkt.bat_and_flags & 0x1F;
    latest.batPct       = decodeBatteryPercent(bat5);
    latest.batVolt      = decodeBatteryVoltage(bat5);
    latest.wifiFallback = (pkt.bat_and_flags & FLAG_WIFI_FALLBACK) != 0;
    latest.modTrainOk   = (pkt.bat_and_flags & FLAG_MOD_TRAIN_OK)  != 0;
    latest.modHealthOk  = (pkt.bat_and_flags & FLAG_MOD_HEALTH_OK) != 0;

    if (!latest.wifiFallback) {
        latest.lat = (double)pkt.loc.gnss.lat_e7 / 10000000.0;
        latest.lon = (double)pkt.loc.gnss.lon_e7 / 10000000.0;
    } else {
        snprintf(latest.bssidStr, sizeof(latest.bssidStr),
                 "%02X:%02X:%02X:%02X:%02X:%02X",
                 pkt.loc.wifi.bssid[0], pkt.loc.wifi.bssid[1], pkt.loc.wifi.bssid[2],
                 pkt.loc.wifi.bssid[3], pkt.loc.wifi.bssid[4], pkt.loc.wifi.bssid[5]);
        latest.wifiRssi = pkt.loc.wifi.wifi_rssi;
        latest.apCount  = pkt.loc.wifi.ap_count;
    }

    if (latest.modHealthOk) {
        latest.heatTempC = pkt.aux.health.temp_half_c * 0.5f;
        latest.respRpm   = pkt.aux.health.resp_or_bark & 0x3F;
        latest.barksMod4 = (pkt.aux.health.resp_or_bark >> 6) & 0x03;
    } else {
        latest.altitudeM = pkt.aux.altitude_m;
    }

    snprintf(latest.rawHex, sizeof(latest.rawHex),
             "%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
             raw[0], raw[1], raw[2], raw[3], raw[4], raw[5],
             raw[6], raw[7], raw[8], raw[9], raw[10], raw[11]);

    // Se hai un comando de usuario en cola, respondemos inmediatamente dentro da xanela RX de 1.5s do colar
    if (hasPendingCmd) {
        delay(60);
        BaseCommandPacket toSend = pendingCmdPkt;
        hasPendingCmd = false;
        radio.transmit((uint8_t*)&toSend, sizeof(BaseCommandPacket));
        radio.startReceive();
    }

    updateBaseTft();
    publishJsonToWebAndNodeRed();
}

void setup() {
    Serial.begin(115200);

    // Activar Vext e Backlight da pantalla TFT ST7735 na Estación Base
    pinMode(HELTEC_VEXT_CTRL, OUTPUT);
    digitalWrite(HELTEC_VEXT_CTRL, HIGH);
    pinMode(HELTEC_TFT_BL, OUTPUT);
    digitalWrite(HELTEC_TFT_BL, HIGH);
    delay(30);

    tftSPI.begin(HELTEC_TFT_SCLK, -1, HELTEC_TFT_MOSI, HELTEC_TFT_CS);
    tft.initR(INITR_MINI160x80_PLUGIN);
    tft.setRotation(1);
    tft.fillScreen(ST77XX_BLACK);
    tft.setTextColor(ST77XX_CYAN);
    tft.setCursor(4, 10);
    tft.print("Iniciando Base SX1262...");

    // Inicializar Radio LoRa SX1262 con RadioLib
    loraSPI.begin(HELTEC_LORA_SCK, HELTEC_LORA_MISO, HELTEC_LORA_MOSI, HELTEC_LORA_NSS);
    int state = radio.begin(LORA_FREQ_MHZ, LORA_BW_KHZ, LORA_DEFAULT_SF, LORA_CR,
                            LORA_SYNC_WORD, LORA_TX_POWER_DBM, LORA_PREAMBLE_LEN);
    if (state != RADIOLIB_ERR_NONE) {
        tft.setTextColor(ST77XX_RED);
        tft.setCursor(4, 28);
        tft.printf("Erro SX1262: %d", state);
        while (true) { delay(500); }
    }
    radio.setCRC(2);
    radio.setDio1Action(onLoRaDio1Isr);
    radio.startReceive();

    // Punto de Acceso Wi-Fi + Captive Portal + mDNS (collar.local)
    WiFi.mode(WIFI_AP);
    WiFi.softAP("CollarPerro_Base", "12345678");
    IPAddress apIP = WiFi.softAPIP();
    dnsServer.start(53, "*", apIP);

    if (MDNS.begin("collar")) {
        MDNS.addService("http", "tcp", 80);
    }

    ws.onEvent(onWsEvent);
    server.addHandler(&ws);

    server.on("/", HTTP_GET, [](AsyncWebServerRequest *req) {
        req->send_P(200, "text/html", INDEX_HTML);
    });
    server.on("/generate_204", HTTP_GET, [](AsyncWebServerRequest *req) { req->redirect("/"); });
    server.on("/hotspot-detect.html", HTTP_GET, [](AsyncWebServerRequest *req) { req->redirect("/"); });
    server.onNotFound([](AsyncWebServerRequest *req) { req->redirect("/"); });

    server.begin();
    updateBaseTft();
}

void loop() {
    dnsServer.processNextRequest();
    ws.cleanupClients();

    // Tamén permite enviar comandos inmediatos se o colar está en modo continuo (1 Hz)
    if (hasPendingCmd && !loraRxFlag) {
        // Se está en modo perdido (RX continuo), transmitimos directamente
        if (latest.dogState == DOG_RUNNING) {
            BaseCommandPacket toSend = pendingCmdPkt;
            hasPendingCmd = false;
            radio.transmit((uint8_t*)&toSend, sizeof(BaseCommandPacket));
            radio.startReceive();
        }
    }

    if (loraRxFlag) {
        loraRxFlag = false;
        size_t len = radio.getPacketLength();
        if (len == sizeof(CollarPayload12B)) {
            uint8_t buf[sizeof(CollarPayload12B)];
            if (radio.readData(buf, sizeof(buf)) == RADIOLIB_ERR_NONE) {
                processReceived12BytePayload(buf);
            }
        }
        radio.startReceive();
    }
}
