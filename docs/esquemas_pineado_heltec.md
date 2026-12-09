# Esquemas Eléctricos y Guía de Pineado de Instalación (Heltec Wireless Tracker V1.1)

> [!CAUTION]
> **Regla #1 antes de alimentar la placa en el taller:** Conecta **SIEMPRE** la antena LoRa de **868 MHz** al conector coaxial **IPEX (U.FL)** antes de enchufar el cable USB-C o la batería LiPo. Si el transceptor `SX1262` transmite a 17–20 dBm sin carga de antena de 50 Ω, la onda estacionaria reflejada puede destruir la etapa de salida RF en pocos segundos.

---

## 1. Esquema General de Interconexión Modular (Placa Base + Slots A y B)

En la placa perforada (*perfboard* de `5 × 7 cm`) del collar soldaremos **dos tiras hembra de 18 pines** para alojar la **Heltec Wireless Tracker V1.1** y **dos conectores hembra independientes (Slot A y Slot B)** para poder pinchar o retirar los módulos de **Adiestramiento** y **Salud** según la configuración del cliente:

```mermaid
flowchart LR
    subgraph PWR["ALIMENTACIÓN Y ANTENA"]
        BAT["Batería LiPo / 18650 (3.7V)\nConector JST 1.25mm (+ Rojo / - Negro)"]
        ANT["Antena LoRa 868 MHz\nConector IPEX U.FL"]
    end

    subgraph HELTEC["NÚCLEO: HELTEC WIRELESS TRACKER V1.1 (Core Rastreo)"]
        direction TB
        JST["Conector VBAT JST\n+ Cargador USB-C integrado"]
        RF["Módem SX1262 (GPIO 8..14)\n+ GNSS UC6580 (GPIO 33/34)\n+ TFT ST7735 (GPIO 38..42, 21)"]
        VEXT["MOSFET Interno Vext (GPIO 3)\nSalida Conmutada Pines 'Ve' (J2-3 / J2-4)"]
        J2J3["Pines Libres J2 / J3:\nI2C: GPIO 4, 5 | INT: GPIO 6\nI2S: GPIO 7, 15(36), 16(46)\nPWM/CTRL: GPIO 47, 48, 26, 17(37), 45"]
    end

    subgraph SLOTA["SLOT A: MÓDULO 2 — PACK ADIESTRAMIENTO (Zócalo 7 Pines)"]
        direction TB
        DRV["Driver Puente-H Doble DRV8833\nVCC <- Ve / VBAT | GND <- GND\nSLP <- GPIO 17/37 (Sleep <2µA)"]
        PIEZO["Transductor Ultrasónico 25 kHz\n(Sin polaridad: entre OUT1 y OUT2 -> 8 Vpp)"]
        MOTOR["Motor Háptico Moneda ERM 3V\n(+ a OUT3 | - a OUT4/GND)"]
        RID["Auto-Discovery Hardware\nResistencia 4.7 kΩ entre GPIO 45 y GND"]
        DRV ==>|"OUT1 + OUT2 (Diferencial)"| PIEZO
        DRV ==>|"OUT3 (PWM)"| MOTOR
    end

    subgraph SLOTB["SLOT B: MÓDULO 3 — PACK SALUD NIVEL 1 (Zócalo 8 Pines)"]
        direction TB
        IMU["IMU BMI270 / LSM6DS3 (o MPU6050)\nVCC <- Ve | GND <- GND\nSDA <- GPIO 4 | SCL <- GPIO 5\nINT -> GPIO 6 (Wake-on-Motion)"]
        BME["Sensor Ambiental BME280 (3.3V)\nVCC <- Ve | GND <- GND\nSDA <- GPIO 4 | SCL <- GPIO 5"]
        MIC["Micrófono MEMS INMP441\nVDD <- Ve | GND & L/R <- GND\nWS <- GPIO 7 | SCK <- GPIO 36 | SD -> GPIO 46"]
    end

    BAT ==> JST
    ANT ==> RF
    VEXT ===>|"3.3V Conmutado (0V en Deep Sleep)"| SLOTA
    VEXT ===>|"3.3V Conmutado (0V en Deep Sleep)"| SLOTB
    J2J3 ==>|"GPIO 47, 48, 26, 37, 45"| SLOTA
    J2J3 ==>|"GPIO 4, 5, 6, 7, 36, 46"| SLOTB
```

> [!IMPORTANT]
> **Detalle clave para el 10 en la Rúbrica (`< 50 µA` en Deep Sleep):** Todos los sensores externos (`BMI270`/`MPU6050`, `BME280` e `INMP441`) se alimentan **exclusivamente desde el pin `Ve` (`J2 Pin 3` y `J2 Pin 4`)**, **NUNCA desde el pin `3V3` fijo**. Cuando el ESP32-S3 pone `GPIO 3 = LOW` antes de dormir, el MOSFET interno de la Heltec corta físicamente a `0,00 V` tanto el GPS `UC6580` y la pantalla `TFT` como todos los módulos enchufados en `Ve`.

---

## 2. Tabla Maestra de Pineado de la Heltec Wireless Tracker (Cabeceras J2 y J3)

Mirando la placa **con el conector USB-C hacia arriba y la pantalla TFT mirando hacia ti**:
* **`J2`** es la tira vertical de **18 pines de la izquierda** (contando del `1` arriba junto al USB al `18` abajo).
* **`J3`** es la tira vertical de **18 pines de la derecha** (contando del `1` arriba junto al USB al `18` abajo).

### A) Cabecera Izquierda `J2`

| Pin Física | Serigrafía PCB | Estado | Destino en nuestra Instalación |
| :---: | :---: | :---: | :--- |
| `J2-1` | **GND** | **USO COMÚN** | **Bus `GND` general** (Slot A + Slot B). |
| `J2-2` | **5V** | Libre | Salida 5V solo cuando hay cable USB conectado. |
| `J2-3` | **Ve** (`Vext`) | **ALIM. SLOT B** | **`VCC` Conmutado 3.3V** $\rightarrow$ Alimenta `BMI270`, `BME280` e `INMP441`. |
| `J2-4` | **Ve** (`Vext`) | **ALIM. SLOT A** | **`VCC` Conmutado 3.3V** $\rightarrow$ Pin `SLP` / control de habilitación `DRV8833`. |
| `J2-5` | **RX** (`GPIO 44`) | Reservado | UART0 RX (no conectar nada para evitar conflictos de arranque). |
| `J2-6` | **TX** (`GPIO 43`) | Reservado | UART0 TX. |
| `J2-7` | **RST** | Reservado | Reset general del microcontrolador. |
| `J2-8` | **0** (`GPIO 0`) | Reservado | Botón `USER / BOOT` en placa (strapping pin: no forzar a GND al arrancar). |
| `J2-9` | **36** (`GPIO 36`) | **SLOT B (Salud)** | **`INMP441 SCK` (BCLK)** — Reloj de bits I2S del micrófono. *(Sin conflicto en V1.1)*. |
| `J2-10` | **35** (`GPIO 35`) | Reservado PCB | LED blanco integrado de estado en la Heltec. |
| `J2-11` | **34** (`GPIO 34`) | **PROHIBIDO** | Conectado internamente al **GNSS `UC6580` RX**. |
| `J2-12` | **33** (`GPIO 33`) | **PROHIBIDO** | Conectado internamente al **GNSS `UC6580` TX**. |
| `J2-13` | **47** (`GPIO 47`) | **SLOT A (Train)** | **`DRV8833 IN1`** — Señal PWM Ultrasónica `25.0 kHz` (Fase Directa `A`). |
| `J2-14` | **48** (`GPIO 48`) | **SLOT A (Train)** | **`DRV8833 IN2`** — Señal PWM Ultrasónica `25.0 kHz` (Fase Invertida `B` = `8 Vpp`). |
| `J2-15` | **26** (`GPIO 26`) | **SLOT A (Train)** | **`DRV8833 IN3`** — Señal PWM de intensidad para el **Motor Háptico Moneda**. |
| `J2-16` | **21** (`GPIO 21`) | **PROHIBIDO** | Conectado internamente al cátodo **Backlight de la pantalla TFT**. |
| `J2-17` | **20** (`GPIO 20`) | **PROHIBIDO** | **USB-C Nativo `D+`** (Comunicación Serie y carga de firmware). |
| `J2-18` | **19** (`GPIO 19`) | **PROHIBIDO** | **USB-C Nativo `D-`** (Comunicación Serie y carga de firmware). |

### B) Cabecera Derecha `J3`

| Pin Física | Serigrafía PCB | Estado | Destino en nuestra Instalación |
| :---: | :---: | :---: | :--- |
| `J3-1` | **GND** | **USO COMÚN** | **Masa de potencia (`GND`)** hacia el driver `DRV8833`. |
| `J3-2` | **3V3** | Precaución | `3.3V` siempre encendido (útil **solo** para alimentar `VM` del `DRV8833` con su pin `SLP=LOW`, o alimentar `VM` directo de `VBAT+`). |
| `J3-3` | **3V3** | Libre | `3.3V` permanente. |
| `J3-4` | **37** (`GPIO 37`) | **SLOT A (Train)** | **`DRV8833 EEP/SLP`** — Despierta el puente-H solo durante el pitido/vibración (`LOW = <2 µA`). |
| `J3-5` | **46** (`GPIO 46`) | **SLOT B (Salud)** | **`INMP441 SD`** — Entrada de datos de audio digital I2S (detección de ladridos). |
| `J3-6` | **45** (`GPIO 45`) | **SLOT A (Train)** | **`ID_TRAIN` (Auto-Discovery)** — Conectar resistencia `4.7 kΩ` a `GND` en la placa Slot A. |
| `J3-7..11`| **42,41,40,39,38** | **PROHIBIDO** | Bus SPI2 dedicado a la **Pantalla TFT Color `ST7735`**. |
| `J3-12` | **7** (`GPIO 7`) | **SLOT B (Salud)** | **`INMP441 WS` (LRCK)** — Selección de canal de palabra I2S. |
| `J3-13` | **6** (`GPIO 6`) | **SLOT B (Salud)** | **`IMU INT`** — Pin RTC *Wake-on-Motion* (despierta del Deep Sleep si el perro corre). |
| `J3-14` | **5** (`GPIO 5`) | **SLOT B (Salud)** | **Bus I2C `SCL`** — Compartido en paralelo entre `BMI270`/`MPU6050` y `BME280`. |
| `J3-15` | **4** (`GPIO 4`) | **SLOT B (Salud)** | **Bus I2C `SDA`** — Compartido en paralelo entre `BMI270`/`MPU6050` y `BME280`. |
| `J3-16` | **3** (`GPIO 3`) | **PROHIBIDO** | Control interno **`Vext_Ctrl`** (gobernado por software). |
| `J3-17` | **2** (`GPIO 2`) | **PROHIBIDO** | Control interno **`ADC_Ctrl`** del medidor de batería. |
| `J3-18` | **1** (`GPIO 1`) | **PROHIBIDO** | Entrada analógica interna **`VBAT_ADC`** (divisor `390kΩ / 100kΩ`). |

*(Nota: Los pines `GPIO 8` a `GPIO 14` ni siquiera salen a las tiras exteriores porque van enrutados internamente al chip LoRa `SX1262`).*

---

## 3. Cableado Punto a Punto de cada Módulo Enchufable

### Módulo 2 — Slot A: Pack Adiestramiento (`DRV8833` + Ultrasonido 25 kHz + Motor Háptico)

El módulo `DRV8833` es ideal porque funciona desde **`2.7 V` hasta `10.8 V`** (perfecto para una batería LiPo de `3.7 V`), soporta `1.5 A` por canal y no requiere diodos externos:

```text
  [ HELTEC TRACKER ]                     [ MÓDULO PUENTE-H DRV8833 ]                 [ ACTUADORES ]
 ────────────────────                   ─────────────────────────────               ────────────────
  VBAT+ (o J3-2 3V3) ─────────────────►  VCC / VM (Alimentación motor/piezo)
  J3-1  (GND)        ────────┬────────►  GND
  J3-4  (GPIO 37)    ────────┼────────►  EEP / SLP (Enable: HIGH activo, LOW <2µA)
                             │
  J2-13 (GPIO 47)    ────────┼────────►  IN1  ┐ (Canal A en Puente Completo)        ┌──► Pata 1 Transductor
  J2-14 (GPIO 48)    ────────┼────────►  IN2  ┘  OUT1 ──────────────────────────────┘    Piezo Ultrasónico
                             │                   OUT2 ─────────────────────────────────► Pata 2 (25.0 kHz @ ~8Vpp)
                             │
  J2-15 (GPIO 26)    ────────┼────────►  IN3  ┐ (Canal B Medio Puente)
  J3-1  (GND)        ────────┼────────►  IN4  ┘  OUT3 ─────────────────────────────────► Cable ROJO (+) Motor Moneda ERM
                             ├─────────────────  (GND) ────────────────────────────────► Cable AZUL/NEGRO (-) Motor ERM
                             │
  J3-6  (GPIO 45)    ───[ R = 4.7 kΩ ]───┘  (Puente Auto-Discovery en la propia plaquita del Slot A)
```

* **Truco de montaje en taller:** Muchos módulos pequeños `DRV8833` traen un jumper o resistencia pull-up en el pin `EEP`/`ULT` (`nSLEEP`). Asegúrate de conectarlo a `GPIO 37` (o directamente al pin conmutado `Ve` `J2-4` si quieres ahorrar un cable: así el `DRV8833` solo se energiza cuando `Vext` está encendido).

---

### Módulo 3 — Slot B: Pack Salud Nivel 1 (`BMI270`/`MPU6050` + `BME280` + `INMP441`)

Los tres sensores funcionan a **`3.3 V`** y cuelgan directamente de la línea conmutada **`Ve` (`J2-3`)**:

| Pin del Conector Slot B | Pin Heltec Origen | Pin en IMU (`LSM6DS3` / `BMI270` / `MPU6050`) | Pin en `BME280` (3.3V) | Pin en Micrófono `INMP441` |
| :---: | :---: | :---: | :---: | :---: |
| **Pin 1 (`VCC_MOD`)** | **`J2-3` (`Ve`)** | `VCC` / `VIN` | `VCC` / `VIN` | `VDD` |
| **Pin 2 (`GND`)** | **`J2-1` (`GND`)** | `GND` *(y `AD0=GND` $\rightarrow$ `0x68`)* | `GND` *(SDO=GND $\rightarrow$ `0x76`)* | `GND` **y también pin `L/R` a `GND`** |
| **Pin 3 (`I2C_SDA`)** | **`J3-15` (`GPIO 4`)** | `SDA` | `SDA` | *(No conecta)* |
| **Pin 4 (`I2C_SCL`)** | **`J3-14` (`GPIO 5`)** | `SCL` | `SCL` | *(No conecta)* |
| **Pin 5 (`IMU_INT`)** | **`J3-13` (`GPIO 6`)** | `INT` / `INT1` | *(No conecta)* | *(No conecta)* |
| **Pin 6 (`I2S_WS`)** | **`J3-12` (`GPIO 7`)** | *(No conecta)* | *(No conecta)* | `WS` |
| **Pin 7 (`I2S_SCK`)** | **`J2-9` (`GPIO 36`)** | *(No conecta)* | *(No conecta)* | `SCK` |
| **Pin 8 (`I2S_SD`)** | **`J3-5` (`GPIO 46`)** | *(No conecta)* | *(No conecta)* | `SD` |

> [!TIP]
> **Dos comprobaciones típicas en taller con estos módulos:**
> 1. En el micrófono **`INMP441`**, no olvides puentear su pin **`L/R` a `GND`**: eso fija la transmisión en el canal izquierdo (`I2S_CHANNEL_FMT_ONLY_LEFT`). Si `L/R` queda flotando al aire, leerás ceros o ruido aleatorio.
> 2. Tanto el módulo `BME280` como el `MPU6050`/`LSM6DS3` suelen incluir ya sus propias resistencias *pull-up* de `4.7 kΩ` o `10 kΩ` en `SDA` y `SCL`, por lo que al ponerlos en paralelo en `GPIO 4` y `GPIO 5` funcionan directamente a `400 kHz` sin añadir resistencias extra.

---

## 4. Instalación de la Estación Base (Segunda Placa Heltec)

La **Estación Base / Gateway** no necesita soldadura alguna en las tiras `J2`/`J3`:
1. Conectar su **antena LoRa 868 MHz** en el conector **IPEX**.
2. Conectar por **cable USB-C** al ordenador (para alimentar la placa y entregar simultáneamente la trama JSON limpia a **Node-RED** a `115200 bps`) o a un *Powerbank* / batería LiPo `JST 1.25mm` cuando salgáis a hacer los **ensayos de alcance en campo abierto vs. entorno urbano** (Fase 4 de la guía docente).

---

## 5. Checklist de Verificación con Polímetro antes de Dar Tensión

1. **Continuidad `Ve` vs `GND`:** Con la placa apagada y los módulos pinchados en Slot A y Slot B, mide resistencia entre `J2-3 (Ve)` y `J2-1 (GND)`. Debe dar `> 1 kΩ` (sin cortocircuito).
2. **Polaridad del conector JST de Batería:** Comprueba con el multímetro en voltios DC que el cable **Rojo (+)** de tu batería LiPo coincide con el símbolo **`+`** serigrafiado junto al conector JST blanco en la cara inferior de la Heltec Wireless Tracker (muchas baterías genéricas de AliExpress vienen con los cables rojo y negro invertidos en el conector JST 1.25mm).
3. **Verificación del Corte `Vext` (`< 50 µA`):** Cuando el collar entre en *Deep Sleep*, apoya la punta roja del polímetro en `J2-3 (Ve)` y la negra en `GND`: debes medir exactamente **`0.00 V`**, demostrando físicamente ante el profesor el corte hardware total de alimentación a periféricos exigido por la rúbrica.
