# 🐕 K9 Guardian — Sistema Modular de Xeolocalización Híbrida, Adestramento e Saúde Canina

Proxecto IoT modular de ultra-baixo consumo baseado en **Heltec Wireless Tracker V1.1 (`ESP32-S3FN8` + LoRa `SX1262` + GNSS `UC6580` + TFT `ST7735`)**, desenvolvido para o módulo de *Instalación de dispositivos e sistemas conectados, IoT* (CIFP Politécnico de Lugo).

---

## 🧩 Arquitectura Hardware Modular (*Plug & Play*)

O sistema constrúese sobre unha única placa base con **autodescubrimento hardware** ao arrancar:

1. **Módulo 1 — Core Rastrexo Híbrido (Integrado):**
   * Posicionamento satelital multi-constelación (`UC6580`: GPS + Galileo + GLONASS) con filtro `HDOP` e *timeout*.
   * **Respaldo Wi-Fi BSSID en interiores:** Escaneo pasivo da MAC do punto de acceso máis próximo cando non hai cobertura satelital baixo cuberta.
   * **Payload Binario LoRa de exactamente `12 Bytes`** con integridade `CRC-6` + `CRC-16` hardware en banda ISM `868.1 MHz` (`Duty Cycle < 1%`).
   * **Xestión enerxética Deep Sleep (`< 30 µA`):** Corte físico de alimentación a periféricos mediante o MOSFET `Vext` (`GPIO 3 = LOW`) e lectura de batería LiPo/18650 con divisor conmutado (`GPIO 1` / `GPIO 2`).
2. **Módulo 2 — Slot A: Pack Adestramento (`GPIO 45 Auto-Discovery`):**
   * Ponte-H diferencial **`DRV8833`** (`~8 Vpp` sen bobinas *boost* e modo `nSLEEP < 2 µA`).
   * **Transdutor piezoeléctrico ultrasónico canino de `25.0 kHz`** (inaudible para humanos `> 20 kHz`, máxima sensibilidade auditiva canina) + **motor háptico tipo moeda ERM**.
3. **Módulo 3 — Slot B: Pack Saúde Nivel 1 (`I2C 0x68/0x76 + I2S`):**
   * Biometría non invasiva sen atravesar o pelaxe: actigrafía cinemática `ODBA` e frecuencia respiratoria en repouso (`BMI270` / `LSM6DS3` / `MPU6050`), índice de risco de golpe de calor (`BME280` Temperatura + Humidade) e acústica/prurito (`INMP441`).

---

## 📁 Estrutura do Repositorio

```text
DogLoRaCollar/
├── platformio.ini          # Configuración multi-entorno (env:collar e env:base)
├── include/
│   └── protocol.h          # Pinout Heltec V1.1 e Payload binario de 12 Bytes + CRC6
├── src/
│   ├── collar_main.cpp     # Firmware do Nodo Colar (Deep Sleep, Vext, GNSS/WiFi, Slots)
│   └── base_main.cpp       # Firmware da Estación Base (SoftAP, WebSockets, JSON Node-RED)
├── sim_web/
│   ├── busqueda.html       # Simulación web interactiva: Rastrexo, Saúde e Payload 12B
│   └── configuracion.html  # Simulación web interactiva: Módulos, Autonomía e Ultrasón 25kHz
└── docs/                   # Esquemas eléctricos, pineado J2/J3 e estudo de compoñentes
```

---

## 🚀 Compilación e Carga (PlatformIO)

```bash
# Compilar e cargar o Nodo Colar
pio run -e collar -t upload

# Compilar e cargar a Estación Base / Gateway
pio run -e base -t upload
```

## 🌐 Simulación Web Móbil Local

Podes abrir directamente `sim_web/busqueda.html` e `sim_web/configuracion.html` no navegador ou servilos localmente con Python:

```bash
python -m http.server 8095 --directory sim_web
```
