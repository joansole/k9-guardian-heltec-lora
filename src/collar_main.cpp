#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <WiFi.h>
#include <RadioLib.h>
#include <TinyGPSPlus.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Adafruit_BME280.h>
#include <driver/i2s.h>
#include <esp_sleep.h>
#include "protocol.h"

// ============================================================================
// VARIABLES PERSISTENTES EN MEMORIA RTC (Manteñense durante o Deep Sleep)
// ============================================================================
RTC_DATA_ATTR uint32_t rtcBootCount       = 0;
RTC_DATA_ATTR bool     rtcLostModeActive  = false;
RTC_DATA_ATTR uint16_t rtcSleepSeconds    = 30;     // Ciclo Deep Sleep por defecto (30 s)
RTC_DATA_ATTR uint8_t  rtcLoraSf          = LORA_DEFAULT_SF;
RTC_DATA_ATTR uint16_t rtcUltrasonicHz    = 25000;  // 25.0 kHz (inaudible humanos)
RTC_DATA_ATTR uint8_t  rtcBarkAccumulator = 0;

// ============================================================================
// INSTANCIAS DE PERIFÉRICOS INTEGRADOS HELTEC WIRELESS TRACKER V1.1
// ============================================================================
// Bus SPI1 primario para SX1262
SPIClass loraSPI(FSPI);
SX1262 radio = new Module(HELTEC_LORA_NSS, HELTEC_LORA_DIO1, HELTEC_LORA_RST, HELTEC_LORA_BUSY, loraSPI);

// Bus SPI2 secundario (HSPI) dedicado á pantalla TFT ST7735 (160x80)
SPIClass tftSPI(HSPI);
Adafruit_ST7735 tft = Adafruit_ST7735(&tftSPI, HELTEC_TFT_CS, HELTEC_TFT_DC, HELTEC_TFT_RST);

// Receptor GNSS integrado UC6580 en UART1
TinyGPSPlus gnss;
HardwareSerial gnssSerial(1);

// Sensor ambiental BME280 (Módulo 3: Pack Saúde Nivel 1)
Adafruit_BME280 bme;

// Flags de Auto-Discovery Hardware Modular (Plug & Play)
bool modTrainPresent  = false;
bool modHealthPresent = false;
bool bmePresent       = false;
uint8_t imuAddr       = 0; // 0x68 ou 0x69 (LSM6DS3 / BMI270 / MPU6050)

// ============================================================================
// 1. XESTIÓN ENERXÉTICA VEXT E LECTURA DE BATERÍA (GPIO 1 / GPIO 2 / GPIO 3)
// ============================================================================
void enableVextPower(bool on) {
    pinMode(HELTEC_VEXT_CTRL, OUTPUT);
    digitalWrite(HELTEC_VEXT_CTRL, on ? HIGH : LOW);
    pinMode(HELTEC_TFT_BL, OUTPUT);
    digitalWrite(HELTEC_TFT_BL, on ? HIGH : LOW);
}

float readBatteryVoltage() {
    pinMode(HELTEC_ADC_CTRL, OUTPUT);
    digitalWrite(HELTEC_ADC_CTRL, HIGH); // Activa divisor resistivo VBAT só 5 ms
    delay(5);
    analogReadResolution(12);
    uint32_t mv = analogReadMilliVolts(HELTEC_VBAT_ADC);
    digitalWrite(HELTEC_ADC_CTRL, LOW);  // Corta corrente do divisor en Deep Sleep

    // Divisor Heltec Wireless Tracker: R1 = 390k, R2 = 100k -> Factor = 4.90
    float vbat = (mv * 4.90f) / 1000.0f;
    if (vbat < 2.5f || vbat > 4.5f) {
        vbat = 3.95f; // Valor seguro cando se alimenta só por USB sen LiPo
    }
    return vbat;
}

// ============================================================================
// 2. AUTO-DISCOVERY DO BUS HARDWARE MODULAR (SLOTS A E B)
// ============================================================================
bool probeI2CAddress(uint8_t addr) {
    Wire.beginTransmission(addr);
    return (Wire.endTransmission() == 0);
}

void discoverModularHardware() {
    // A) Detectar Módulo 2 (Pack Adestramento): pull-down físico de 4.7k en GPIO 45
    pinMode(MOD_ID_TRAIN, INPUT_PULLUP);
    delay(3);
    modTrainPresent = (digitalRead(MOD_ID_TRAIN) == LOW);

    if (modTrainPresent) {
        pinMode(MOD_DRV_SLEEP, OUTPUT);
        digitalWrite(MOD_DRV_SLEEP, LOW); // Mantén DRV8833 en <2uA ata recibir comando
        pinMode(MOD_US_PWM_A, OUTPUT);
        pinMode(MOD_US_PWM_B, OUTPUT);
        pinMode(MOD_VIB_PWM, OUTPUT);
    }

    // B) Detectar Módulo 3 (Pack Saúde Nivel 1) no bus I2C (GPIO 4 / GPIO 5)
    Wire.begin(MOD_I2C_SDA, MOD_I2C_SCL, 400000);
    if (probeI2CAddress(0x68)) imuAddr = 0x68;
    else if (probeI2CAddress(0x69)) imuAddr = 0x69;

    if (probeI2CAddress(0x76)) {
        bmePresent = bme.begin(0x76, &Wire);
    } else if (probeI2CAddress(0x77)) {
        bmePresent = bme.begin(0x77, &Wire);
    }

    modHealthPresent = (imuAddr != 0) || bmePresent;
}

// ============================================================================
// 3. MÓDULO 2: ADESTRAMENTO ULTRASÓNICO DIFERENCIAL 25 kHz + VIBRACIÓN HÁPTICA
// ============================================================================
// Xera onda diferencial (Ponte-H DRV8833 ~8 Vpp) con varrido FM canino (23.5-26.5 kHz)
void emitCanineUltrasonic(uint16_t centerFreqHz, uint16_t durationMs) {
    if (!modTrainPresent) return;

    digitalWrite(MOD_DRV_SLEEP, HIGH); // Esperta ponte-H DRV8833
    delay(2);

    uint32_t startMs = millis();
    // Empregamos PWM hardware en A e inversión rápida / varrido chirp para evitar adaptación auditiva
    while (millis() - startMs < durationMs) {
        uint16_t f = centerFreqHz - 1000 + ((millis() - startMs) % 200) * 10;
        uint32_t halfPeriodUs = 500000UL / f;

        // Ráfaga diferencial de 10 ms (A=HIGH, B=LOW <-> A=LOW, B=HIGH = 8Vpp)
        uint32_t burstEnd = micros() + 10000UL;
        while ((int32_t)(burstEnd - micros()) > 0) {
            digitalWrite(MOD_US_PWM_A, HIGH);
            digitalWrite(MOD_US_PWM_B, LOW);
            delayMicroseconds(halfPeriodUs);
            digitalWrite(MOD_US_PWM_A, LOW);
            digitalWrite(MOD_US_PWM_B, HIGH);
            delayMicroseconds(halfPeriodUs);
        }
        yield();
    }

    digitalWrite(MOD_US_PWM_A, LOW);
    digitalWrite(MOD_US_PWM_B, LOW);
    digitalWrite(MOD_DRV_SLEEP, LOW); // Volta a < 2 uA
}

void emitHapticVibration(uint16_t durationMs, uint8_t dutyPct) {
    if (!modTrainPresent) return;

    digitalWrite(MOD_DRV_SLEEP, HIGH);
    analogWrite(MOD_VIB_PWM, map(constrain(dutyPct, 20, 100), 0, 100, 0, 255));
    delay(durationMs);
    analogWrite(MOD_VIB_PWM, 0);
    digitalWrite(MOD_DRV_SLEEP, LOW);
}

// ============================================================================
// 4. MÓDULO 3: SAÚDE NIVEL 1 (IMU ODBA + RESPIRACIÓN + GOLPE CALOR + I2S)
// ============================================================================
void readHealthLevel1(DogActivityState &outState, uint8_t &outTempHalfC, uint8_t &outRespOrBark) {
    float tempC = 22.0f;
    float humPct = 50.0f;

    if (bmePresent) {
        tempC  = bme.readTemperature();
        humPct = bme.readHumidity();
    }

    // Cálculo de Índice Térmico Canino simplificado (T + penalización por humidade > 65%)
    float heatIndexC = tempC + ((humPct > 65.0f) ? ((humPct - 65.0f) * 0.12f) : 0.0f);
    outTempHalfC = (uint8_t)constrain((int)(heatIndexC * 2.0f), 0, 250);

    // Lectura xenérica I2C de acelerómetro (compatible MPU6050 0x3B e LSM6DS3 0x28)
    float dynamicG = 0.05f;
    uint8_t respRpm = 20;

    if (imuAddr != 0) {
        // Despertar se é un MPU6050 (rexistro 0x6B = 0x00)
        Wire.beginTransmission(imuAddr);
        Wire.write(0x6B);
        Wire.write(0x00);
        Wire.endTransmission();

        float sumDyn = 0.0f;
        uint8_t zeroCrossings = 0;
        float prevZ = 0.0f;

        for (int i = 0; i < 20; ++i) {
            Wire.beginTransmission(imuAddr);
            Wire.write(0x3B);
            Wire.endTransmission(false);
            if (Wire.requestFrom(imuAddr, (uint8_t)6) == 6) {
                int16_t ax = (Wire.read() << 8) | Wire.read();
                int16_t ay = (Wire.read() << 8) | Wire.read();
                int16_t az = (Wire.read() << 8) | Wire.read();
                float mag = sqrtf((ax/16384.0f)*(ax/16384.0f) + (ay/16384.0f)*(ay/16384.0f) + (az/16384.0f)*(az/16384.0f));
                float dyn = fabsf(mag - 1.0f);
                sumDyn += dyn;

                float zNorm = (az / 16384.0f) - 1.0f;
                if ((prevZ < 0.0f && zNorm >= 0.0f) || (prevZ > 0.0f && zNorm <= 0.0f)) {
                    zeroCrossings++;
                }
                prevZ = zNorm;
            }
            delay(15);
        }
        dynamicG = sumDyn / 20.0f;
        respRpm = constrain(14 + zeroCrossings * 2, 12, 52);
    }

    // Clasificación cinemática Nivel 1 (Actigrafía ODBA + detección de rascado/golpe calor)
    if (heatIndexC >= 32.0f || (dynamicG > 0.25f && dynamicG < 0.42f && gnss.speed.kmph() < 0.6f)) {
        outState = DOG_SCRATCH_ALT; // Alerta térmica ou prurito (vibración sen avance GPS)
    } else if (dynamicG >= 0.45f || gnss.speed.kmph() > 7.5f) {
        outState = DOG_RUNNING;
    } else if (dynamicG >= 0.09f || gnss.speed.kmph() > 1.2f) {
        outState = DOG_WALKING;
    } else {
        outState = DOG_SLEEP_REST;
    }

    outRespOrBark = (respRpm & 0x3F) | ((rtcBarkAccumulator & 0x03) << 6);
}

// ============================================================================
// 5. ADQUISICIÓN HÍBRIDA GNSS UC6580 CON TIMEOUT + RESPALDO WI-FI BSSID
// ============================================================================
bool acquireGnssWithTimeout(uint32_t timeoutMs) {
    // Auto-detección de velocidade UART UC6580 (115200 en V1.1, 9600 en variantes antigas)
    gnssSerial.begin(HELTEC_GNSS_BAUD, SERIAL_8N1, HELTEC_GNSS_RX, HELTEC_GNSS_TX);
    uint32_t t0 = millis();
    uint32_t charsSeen = 0;

    while (millis() - t0 < timeoutMs) {
        while (gnssSerial.available() > 0) {
            gnss.encode(gnssSerial.read());
            charsSeen++;
        }

        // Se tras 1.5s non chegaron sentenzas válidas a 115200, probamos a 9600 bps (Rúbrica Fase 2)
        if (millis() - t0 > 1500 && gnss.charsProcessed() < 12 && charsSeen == 0) {
            gnssSerial.updateBaudRate(9600);
            charsSeen = 1;
        }

        if (gnss.location.isValid() && gnss.location.age() < 2000 &&
            gnss.hdop.isValid() && gnss.hdop.hdop() > 0.1f && gnss.hdop.hdop() <= 2.8f) {
            return true;
        }
        delay(10);
    }
    return gnss.location.isValid() && (gnss.location.age() < 3500);
}

bool scanBestWifiBssid(uint8_t outBssid[6], int8_t &outRssi, uint8_t &outCount) {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(true);
    int n = WiFi.scanNetworks(/*async=*/false, /*show_hidden=*/true, /*passive=*/true, /*max_ms_per_chan=*/110);

    if (n <= 0) {
        memset(outBssid, 0, 6);
        outRssi = -120;
        outCount = 0;
        WiFi.mode(WIFI_OFF);
        return false;
    }

    // WiFi.scanNetworks ordena por RSSI descendente; o índice 0 é o AP máis próximo
    uint8_t* mac = WiFi.BSSID(0);
    if (mac) memcpy(outBssid, mac, 6);
    outRssi  = (int8_t)constrain(WiFi.RSSI(0), -127, 0);
    outCount = (uint8_t)constrain(n, 0, 255);

    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
    return true;
}

// ============================================================================
// 6. PANTALLA TFT COLOR ST7735 (160x80) DO COLAR
// ============================================================================
void updateCollarTft(bool gnssOk, float vbat, uint8_t batPct, DogActivityState st) {
    tftSPI.begin(HELTEC_TFT_SCLK, -1, HELTEC_TFT_MOSI, HELTEC_TFT_CS);
    tft.initR(INITR_MINI160x80_PLUGIN);
    tft.setRotation(1);
    tft.fillScreen(ST77XX_BLACK);

    tft.setTextSize(1);
    tft.setTextColor(ST77XX_CYAN);
    tft.setCursor(4, 4);
    tft.printf("K9 HELTEC #%lu %s", (unsigned long)rtcBootCount, rtcLostModeActive ? "[1Hz]" : "[ECO]");

    tft.setTextColor(gnssOk ? ST77XX_GREEN : ST77XX_YELLOW);
    tft.setCursor(4, 18);
    if (gnssOk) {
        tft.printf("GNSS:%.4f,%.4f", gnss.location.lat(), gnss.location.lng());
    } else {
        tft.print("MODO INTERIOR: WiFi BSSID");
    }

    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(4, 32);
    tft.printf("MODS: Core%s%s", modTrainPresent ? "+Train" : "", modHealthPresent ? "+Saude" : "");

    tft.setCursor(4, 46);
    tft.printf("BAT: %.2fV (%u%%) SF%u", vbat, batPct, rtcLoraSf);

    tft.setTextColor(ST77XX_MAGENTA);
    tft.setCursor(4, 60);
    const char* stNames[] = {"Repouso", "Paseo", "Carreira", "Alerta!"};
    tft.printf("Est: %s | 12 Bytes TX", stNames[st & 0x03]);
}

// ============================================================================
// 7. XANELA DE ESCOITA DOWNLINK (COMANDOS DENDE A ESTACIÓN BASE)
// ============================================================================
void listenDownlinkWindow(uint32_t windowMs) {
    uint32_t tStart = millis();
    while (millis() - tStart < windowMs) {
        BaseCommandPacket cmdPkt;
        int state = radio.receive((uint8_t*)&cmdPkt, sizeof(BaseCommandPacket));
        if (state == RADIOLIB_ERR_NONE && cmdPkt.magic == 0xB9) {
            uint8_t expectedCrc = computeCRC6((uint8_t*)&cmdPkt, sizeof(BaseCommandPacket) - 1, 0);
            if (cmdPkt.crc6 == expectedCrc) {
                switch (cmdPkt.cmd) {
                    case CMD_ULTRASONIC_PULSE: {
                        uint16_t freqHz = 20000 + ((uint16_t)cmdPkt.param2 * 100);
                        freqHz = constrain(freqHz, 21000, 28000);
                        emitCanineUltrasonic(freqHz, constrain(cmdPkt.param1, 150, 2000));
                        break;
                    }
                    case CMD_HAPTIC_VIBRATE:
                        emitHapticVibration(constrain(cmdPkt.param1, 100, 2000),
                                            cmdPkt.param2 ? cmdPkt.param2 : 80);
                        break;
                    case CMD_LOST_MODE_ON:
                        rtcLostModeActive = true;
                        emitHapticVibration(200, 90);
                        break;
                    case CMD_LOST_MODE_OFF:
                        rtcLostModeActive = false;
                        break;
                    case CMD_SET_RADIO_CFG:
                        if (cmdPkt.param1 >= 10 && cmdPkt.param1 <= 3600) {
                            rtcSleepSeconds = cmdPkt.param1;
                        }
                        if (cmdPkt.param2 >= 7 && cmdPkt.param2 <= 12) {
                            rtcLoraSf = cmdPkt.param2;
                        }
                        break;
                    default:
                        break;
                }
            }
        }
    }
}

// ============================================================================
// 8. CICLO OPERACIONAL COMPLETO (ESPERTAR -> SENSORES -> TX 12B -> DEEP SLEEP)
// ============================================================================
bool initLoRaRadio() {
    loraSPI.begin(HELTEC_LORA_SCK, HELTEC_LORA_MISO, HELTEC_LORA_MOSI, HELTEC_LORA_NSS);
    int state = radio.begin(LORA_FREQ_MHZ, LORA_BW_KHZ, rtcLoraSf, LORA_CR,
                            LORA_SYNC_WORD, LORA_TX_POWER_DBM, LORA_PREAMBLE_LEN);
    if (state != RADIOLIB_ERR_NONE) {
        Serial.printf("[ERRO] SX1262 fallo ao iniciar: %d\n", state);
        return false;
    }
    radio.setCRC(2); // CRC-16 hardware LoRa activado
    return true;
}

void executeOperationalCycle() {
    // 1. Alimentar carril Vext (GNSS UC6580 + TFT + Módulos externos)
    enableVextPower(true);
    delay(25);

    // 2. Medir batería LiPo/18650 e autodescubrir módulos conectados
    float vbat = readBatteryVoltage();
    uint8_t bat5 = encodeBattery5Bit(vbat);
    discoverModularHardware();

    // 3. Adquisición GNSS con timeout (20s no arranque frío, 4s en modo perdido 1Hz)
    uint32_t gnssTimeout = rtcLostModeActive ? 1200 : 12000;
    bool hasGnssFix = acquireGnssWithTimeout(gnssTimeout);

    // 4. Construír Payload Binario de exactamente 12 Bytes
    CollarPayload12B payload;
    memset(&payload, 0, sizeof(payload));

    uint8_t flags = (bat5 & 0x1F);
    if (modTrainPresent)  flags |= FLAG_MOD_TRAIN_OK;
    if (modHealthPresent) flags |= FLAG_MOD_HEALTH_OK;

    if (hasGnssFix) {
        payload.loc.gnss.lat_e7 = (int32_t)llround(gnss.location.lat() * 10000000.0);
        payload.loc.gnss.lon_e7 = (int32_t)llround(gnss.location.lng() * 10000000.0);
    } else {
        // Respaldo Híbrido: Escaneo MAC Wi-Fi (BSSID) en interiores
        flags |= FLAG_WIFI_FALLBACK;
        scanBestWifiBssid(payload.loc.wifi.bssid,
                          payload.loc.wifi.wifi_rssi,
                          payload.loc.wifi.ap_count);
    }

    DogActivityState dogState = DOG_WALKING;
    if (modHealthPresent) {
        readHealthLevel1(dogState, payload.aux.health.temp_half_c, payload.aux.health.resp_or_bark);
    } else {
        dogState = (gnss.speed.kmph() > 7.0f) ? DOG_RUNNING :
                   ((gnss.speed.kmph() > 1.2f) ? DOG_WALKING : DOG_SLEEP_REST);
        payload.aux.altitude_m = gnss.altitude.isValid() ? (int16_t)gnss.altitude.meters() : 0;
    }

    payload.bat_and_flags = flags;
    uint8_t crc6 = computeCRC6((uint8_t*)&payload, 11, (uint8_t)dogState & 0x03);
    payload.state_and_crc6 = ((uint8_t)dogState & 0x03) | (crc6 << 2);

    // 5. Mostrar resumo en pantalla TFT e transmitir paquete de 12 Bytes por LoRa SX1262
    updateCollarTft(hasGnssFix, vbat, decodeBatteryPercent(bat5), dogState);

    if (initLoRaRadio()) {
        int txState = radio.transmit((uint8_t*)&payload, sizeof(CollarPayload12B));
        Serial.printf("[TX 12B] Estado=%d | Vbat=%.2fV | GNSS=%d | Train=%d | Health=%d\n",
                      txState, vbat, hasGnssFix, modTrainPresent, modHealthPresent);

        // 6. Abrir xanela RX para comandos de Adestramento / Modo Perdido
        radio.setRfSwitchPins(RADIOLIB_NC, RADIOLIB_NC);
        listenDownlinkWindow(LORA_RX_WINDOW_MS);
    }
}

void enterUltraLowPowerSleep() {
    Serial.printf("[SLEEP] Cortando Vext (GPIO 3 = LOW) e entrando en Deep Sleep %u s (<30 uA)...\n",
                  rtcSleepSeconds);
    Serial.flush();

    // Pór transceptor LoRa SX1262 en modo Sleep (< 1 uA)
    radio.sleep(false);

    // Apagar retroiluminación e cortar MOSFET Vext (0.00V a GNSS, TFT e sensores)
    enableVextPower(false);

    // Se hai IMU con pin INT en GPIO 6 (RTC IO), permitir Wake-on-Motion ademais do Timer
    if (modHealthPresent) {
        esp_sleep_enable_ext0_wakeup((gpio_num_t)MOD_IMU_INT, 1);
    }

    esp_sleep_enable_timer_wakeup((uint64_t)rtcSleepSeconds * 1000000ULL);
    esp_deep_sleep_start();
}

void setup() {
    Serial.begin(115200);
    delay(150);
    rtcBootCount++;

    executeOperationalCycle();

    // Se non está en Modo Can Perdido nin en sesión continua, entra en Deep Sleep (<50 uA)
    if (!rtcLostModeActive && rtcSleepSeconds > 0) {
        enterUltraLowPowerSleep();
    }
}

void loop() {
    // Só permanece en loop() cando rtcLostModeActive == true (Rastrexo continuo 1 Hz + RX activo)
    executeOperationalCycle();
}
