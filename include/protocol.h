#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

// ============================================================================
// CONFIGURACIÓN HARDWARE HELTEC WIRELESS TRACKER V1.1 (ESP32-S3FN8)
// ============================================================================
// 1. Radio LoRa Semtech SX1262 (SPI Primario)
#define HELTEC_LORA_NSS      8
#define HELTEC_LORA_SCK      9
#define HELTEC_LORA_MOSI     10
#define HELTEC_LORA_MISO     11
#define HELTEC_LORA_RST      12
#define HELTEC_LORA_BUSY     13
#define HELTEC_LORA_DIO1     14

// 2. Módulo GNSS Integrado UC6580 (GPS + Galileo + GLONASS)
#define HELTEC_GNSS_RX       33  // TX do UC6580 -> RX do ESP32-S3
#define HELTEC_GNSS_TX       34  // RX do UC6580 <- TX do ESP32-S3
#define HELTEC_GNSS_BAUD     115200

// 3. Pantalla TFT Color ST7735 (0.96" 160x80, Bus HSPI dedicado)
#define HELTEC_TFT_CS        38
#define HELTEC_TFT_RST       39
#define HELTEC_TFT_DC        40
#define HELTEC_TFT_SCLK      41
#define HELTEC_TFT_MOSI      42
#define HELTEC_TFT_BL        21  // Backlight (HIGH = aceso)

// 4. Xestión Enerxética e Monitorización de Batería LiPo / 18650
#define HELTEC_VEXT_CTRL     3   // MOSFET Vext (HIGH = ON, LOW = CORTE 0V <30uA)
#define HELTEC_VBAT_ADC      1   // Divisor resistivo 390k / 100k (ADC1_CH0)
#define HELTEC_ADC_CTRL      2   // Control do divisor VBAT (HIGH para medir)
#define HELTEC_USER_BTN      0   // Botón PRG / USER

// 5. BUS DE EXPANSIÓN MODULAR PLUG & PLAY (Pines libres en cabeceiras J2/J3)
// -- Slot B: Módulo 3 (Pack Saúde Nivel 1: IMU + BME280 + INMP441) --
#define MOD_I2C_SDA          4
#define MOD_I2C_SCL          5
#define MOD_IMU_INT          6   // Pin RTC Wake-on-Motion
#define MOD_I2S_WS           7
#define MOD_I2S_SCK          36  // J2-9 (GPIO 36 en tira exterior)
#define MOD_I2S_SD           46  // J3-5 (GPIO 46 en tira exterior)

// -- Slot A: Módulo 2 (Pack Adestramento: Ponte-H DRV8833 25kHz + Háptico) --
#define MOD_US_PWM_A         47  // J2-13: Saída diferencial A cara transdutor 25 kHz
#define MOD_US_PWM_B         48  // J2-14: Saída diferencial B invertida (8 Vpp)
#define MOD_VIB_PWM          26  // J2-15: Control PWM motor háptico moeda ERM
#define MOD_DRV_SLEEP        37  // J3-4:  Pin nSLEEP/EEP do DRV8833 (LOW = <2uA)
#define MOD_ID_TRAIN         45  // J3-6:  Auto-Discovery: Pull-down 4.7k no módulo

// ============================================================================
// PARÁMETROS RADIO LORA ISM EUROPA (868 MHz) - RÚBRICA FASE 2
// ============================================================================
#define LORA_FREQ_MHZ        868.1f
#define LORA_BW_KHZ          125.0f
#define LORA_DEFAULT_SF      7       // SF7..SF10 configurables
#define LORA_CR              5       // Coding Rate 4/5
#define LORA_SYNC_WORD       0x34    // SyncWord privado SX1262
#define LORA_TX_POWER_DBM    17      // 14..20 dBm
#define LORA_PREAMBLE_LEN    8

// Xanela de escoita RX tipo LoRaWAN Clase A tras cada envío TX
#define LORA_RX_WINDOW_MS    1500

// ============================================================================
// ESTADOS E FLAGS DO SISTEMA MODULAR
// ============================================================================
enum DogActivityState : uint8_t {
    DOG_SLEEP_REST  = 0,  // Repouso / Sono (mide respiración)
    DOG_WALKING     = 1,  // Paseo normal
    DOG_RUNNING     = 2,  // Carreira intensa
    DOG_SCRATCH_ALT = 3   // Prurito (rascado) ou alerta acústica/térmica
};

// Máscara de bits do Byte 10 (bat_and_flags)
#define FLAG_WIFI_FALLBACK   (1 << 5)  // 0 = Fix GNSS, 1 = Respaldo Wi-Fi BSSID
#define FLAG_MOD_TRAIN_OK    (1 << 6)  // 1 = Módulo 2 Adestramento conectado
#define FLAG_MOD_HEALTH_OK   (1 << 7)  // 1 = Módulo 3 Saúde Nivel 1 conectado

// Comandos descendentes (Estación Base -> Colar, 6 Bytes)
enum DownlinkCommand : uint8_t {
    CMD_NOP              = 0x00,
    CMD_ULTRASONIC_PULSE = 0x01,  // Emite asubío ultrasónico canino (22-27 kHz)
    CMD_HAPTIC_VIBRATE   = 0x02,  // Activa motor háptico ERM
    CMD_LOST_MODE_ON     = 0x03,  // Suspende Deep Sleep -> Rastrexo continuo 1 Hz
    CMD_LOST_MODE_OFF    = 0x04,  // Restaura ciclo Deep Sleep con corte Vext
    CMD_SET_RADIO_CFG    = 0x05   // Actualiza ciclo Deep Sleep, SF e frecuencia US
};

// ============================================================================
// PAYLOAD BINARIO ULTRA-COMPACTO DE EXACTAMENTE 12 BYTES (RÚBRICA 10/10)
// ============================================================================
#pragma pack(push, 1)

struct GnssCoordsPayload {
    int32_t lat_e7;       // Bytes 0..3: Latitude * 1e7 (precisión ~1.1 cm)
    int32_t lon_e7;       // Bytes 4..7: Lonxitude * 1e7
};

struct WifiBssidPayload {
    uint8_t bssid[6];     // Bytes 0..5: Enderezo MAC do AP Wi-Fi máis forte
    int8_t  wifi_rssi;    // Byte 6: RSSI Wi-Fi en dBm (ex. -62)
    uint8_t ap_count;     // Byte 7: Número de redes Wi-Fi vistas / Sats=0
};

union LocationUnion {
    GnssCoordsPayload gnss;
    WifiBssidPayload  wifi;
};

struct HealthMetricsPayload {
    uint8_t temp_half_c;  // Byte 8: Temperatura / HeatIndex en pasos de 0.5 °C
    uint8_t resp_or_bark; // Byte 9: Bits 0..5 = Resp RPM (0..63), Bits 6..7 = Ladridos mod 4
};

union AuxTelemetryUnion {
    int16_t              altitude_m; // Bytes 8..9 (sen Pack Saúde): Altitude GNSS en metros
    HealthMetricsPayload health;     // Bytes 8..9 (con Pack Saúde): Biometría Nivel 1
};

struct CollarPayload12B {
    LocationUnion     loc;            // Bytes 0..7  (8 Bytes)
    AuxTelemetryUnion aux;            // Bytes 8..9  (2 Bytes)
    uint8_t           bat_and_flags;  // Byte 10     (1 Byte: bits 0..4 Bat, bit5 WiFi, bit6 Train, bit7 Health)
    uint8_t           state_and_crc6; // Byte 11     (1 Byte: bits 0..1 DogActivityState, bits 2..7 CRC-6)
};

static_assert(sizeof(CollarPayload12B) == 12, "ERRO CRITICO: O payload LoRa debe medir exactamente 12 bytes!");

// Trama de mando Base -> Colar (6 Bytes compactos)
struct BaseCommandPacket {
    uint8_t  magic;        // 0xK9 -> 0xB9
    uint8_t  cmd;          // DownlinkCommand
    uint16_t param1;       // Duración ms (ex. 400) ou intervalo Deep Sleep (s)
    uint8_t  param2;       // Frecuencia US ((kHz - 20.0) * 10) ou PWM % / SF
    uint8_t  crc6;         // Integridade CRC-6
};

#pragma pack(pop)

// ============================================================================
// FUNCIÓNS AUXILIARES DE CODIFICACIÓN E INTEGRIDADE CRC-6 (Polinomio 0x03)
// ============================================================================
inline uint8_t computeCRC6(const uint8_t* data, size_t len, uint8_t lastByteLow2Bits = 0) {
    uint8_t crc = 0x3F;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; ++b) {
            if (crc & 0x20) {
                crc = ((crc << 1) ^ 0x03) & 0x3F;
            } else {
                crc = (crc << 1) & 0x3F;
            }
        }
    }
    crc ^= (lastByteLow2Bits & 0x03);
    return crc & 0x3F;
}

inline uint8_t encodeBattery5Bit(float voltageV) {
    if (voltageV <= 3.10f) return 0;
    if (voltageV >= 4.20f) return 31;
    return (uint8_t)(((voltageV - 3.10f) / 1.10f) * 31.0f + 0.5f);
}

inline uint8_t decodeBatteryPercent(uint8_t bat5Bit) {
    uint16_t pct = ((uint16_t)(bat5Bit & 0x1F) * 100) / 31;
    return (pct > 100) ? 100 : (uint8_t)pct;
}

inline float decodeBatteryVoltage(uint8_t bat5Bit) {
    return 3.10f + ((float)(bat5Bit & 0x1F) / 31.0f) * 1.10f;
}

#endif // PROTOCOL_H
