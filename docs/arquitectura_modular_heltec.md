# Estudio de Ingeniería: Arquitectura Hardware Modular para Collar Inteligente K9 (Heltec Wireless Tracker)

> [!IMPORTANT]
> Este diseño cumple simultáneamente dos objetivos: **1)** crear un **único producto comercial modular (*Plug & Play*)** configurable según los paquetes que adquiera el cliente (**Rastreo**, **Adiestramiento** y **Salud**), y **2)** alcanzar la puntuación máxima (**Excelente 9–10**) en los 5 criterios de la rúbrica oficial del proyecto (*LoRa ≤ 12 B*, *GNSS + Fallback Wi-Fi BSSID*, y *Deep Sleep con corte físico `< 50 µA`*).

---

## 1. Concepto de Producto: Arquitectura "Core + Slots Plug & Play"

En lugar de fabricar tres collares distintos, el producto se concibe como una **Placa Madre Base (Módulo 1: Core Rastreo)** alojada en la cápsula central estanca del collar, que expone un **Bus de Expansión Interno de 10 pines** (conector JST-GH / tira de pines de paso 2.54 mm en el prototipo de taller) sobre el que se acoplan físicamente uno o ambos módulos opcionales tipo *Shield / Mezzanine*:

```mermaid
flowchart TD
    subgraph CORE["MÓDULO 1: CORE RASTREO (Siempre presente)"]
        MCU["Heltec Wireless Tracker V1.1\n(ESP32-S3FN8 + Wi-Fi BSSID)"]
        LORA["Radio LoRa Semtech SX1262\n(868 MHz ISM • Payload 12 B)"]
        GNSS["GNSS Multi-Constelación UC6580\n(GPS + Galileo + GLONASS)"]
        TFT["Pantalla TFT Color ST7735\n(160x80 px)"]
        PWR["Gestión Energética Integrada\nVext MOSFET (GPIO 3) + VBAT ADC (GPIO 1/2)"]
        BAT["Batería LiPo / 18650 (3.7V)\nProtección + Cargador TP4056 integrado"]
    end

    BUS[["BUS DE EXPANSIÓN MODULAR (10 Pines)\nVext (3.3V Conmutado) | 5V/VBAT | GND | I2C (SDA/SCL) | PWM_US (A/B) | HAPTIC | ID_TRAIN"]]

    subgraph MOD_TRAIN["MÓDULO 2: PACK ADIESTRAMIENTO (Enchufable)"]
        DRV["Puente-H Diferencial DRV8833 / L9110S\n(Multiplica tensión x2 -> ~7.4V a 10Vpp)"]
        US["Transductor Piezo Ultrasónico 25 kHz\n(Inaudible humanos >20kHz / Audible perros)"]
        VIB["Motor Háptico ERM Encapsulado (Moneda)\n+ Driver / Canal 2 Puente-H"]
        ID2["Pin Detección Hardware\n(Pull-down 10kΩ en ID_TRAIN)"]
    end

    subgraph MOD_HEALTH["MÓDULO 3: PACK SALUD NIVEL 1 (Enchufable)"]
        IMU["IMU 6 Ejes Ultra-Bajo Consumo\nBMI270 / LSM6DS3 (o MPU6050 taller)\nActigrafía + Respiración en reposo + Sueño"]
        TEMP["Sensor Temp. Ambiental / Pelaje\nBME280 / TMP117 (I2C)\nAlerta de Golpe de Calor e Humedad"]
        MIC["Micrófono MEMS Digital I2S / PDM\nINMP441 o SPH0645\nDetección de Ladridos, Tos y Rascado"]
    end

    CORE === BUS
    BUS -. "Slot A (Actuadores)" .-> MOD_TRAIN
    BUS -. "Slot B (Biometría I2C/I2S)" .-> MOD_HEALTH
```

### ¿Cómo sabe el collar qué ha comprado o conectado el cliente? (Auto-Discovery)
El firmware es **único para todos los clientes**. Al encenderse (tras *Power-On Reset*), el ESP32-S3 activa la línea `Vext` (`GPIO 3 = HIGH`) durante `30 ms` y ejecuta una rutina de **autodescubrimiento hardware**:
1. **Detección del Pack Salud:** Escanea el bus I2C (`GPIO 4 / GPIO 5`). Si recibe `ACK` en la dirección del IMU (`0x68`/`0x69`) y del sensor térmico (`0x76`/`0x48`), activa automáticamente `MODULE_HEALTH_PRESENT = true`.
2. **Detección del Pack Adiestramiento:** Lee el pin `ID_TRAIN` (`GPIO 15`) configurado con `INPUT_PULLUP` interno (~45 kΩ). La plaquita de Adiestramiento lleva soldada una resistencia de `4.7 kΩ` a `GND`. Si al leer el pin vale `LOW`, el firmware activa `MODULE_TRAIN_PRESENT = true`.
3. **Sincronización con la App Móvil:** En la trama de estado, la estación base recibe la máscara de módulos instalados y **muestra u oculta dinámicamente** en el móvil los botones de *Ultrasonido/Vibración* o las tarjetas de *Constantes Vitales*.

---

## 2. Auditoría de Pines de la Heltec Wireless Tracker (V1.1)

Antes de elegir componentes, debemos blindar todos los GPIOs que la **Heltec Wireless Tracker** ya utiliza internamente en su PCB para evitar colisiones:

| Subsistema Interno Heltec | GPIOs Ocupados (PROHIBIDO USAR FUERA) | Notas Críticas de Hardware |
| :--- | :--- | :--- |
| **Radio LoRa `SX1262` (SPI2)** | `GPIO 8` (NSS), `9` (SCK), `10` (MOSI), `11` (MISO), `12` (RST), `13` (BUSY), `14` (DIO1) | Requiere librería **`RadioLib`** (incompatible con `LoRa.h` antigua). |
| **GNSS `UC6580` (UART)** | `GPIO 33` (GPS_TX $\rightarrow$ ESP_RX), `GPIO 34` (GPS_RX $\leftarrow$ ESP_TX) | Alimentado por la línea conmutada `Vext`. Soporta GPS + Galileo + GLONASS. |
| **Pantalla TFT `ST7735`** | `GPIO 38` (CS), `39` (RST), `40` (DC), `41` (SCLK), `42` (MOSI), `21` (LED Backlight) | En bus SPI independiente. Apagar `GPIO 21` ahorra ~15 mA al instante. |
| **Control Energía y Batería** | `GPIO 3` (`Vext_Ctrl`), `GPIO 1` (`VBAT_ADC`), `GPIO 2` (`ADC_Ctrl`) | **`GPIO 3` corta físicamente VCC** del GPS, TFT y pines externos **`Ve`**! |
| **USB Nativo / Consola** | `GPIO 19` (USB D-), `GPIO 20` (USB D+), `GPIO 43` (TX0), `GPIO 44` (RX0), `GPIO 0` (BOOT) | No tocar `19/20` para no perder la depuración y carga USB-C nativa. |

### Mapa Limpio de Pines Libres en Cabeceras `J2` y `J3` (Asignación al Bus Modular)
Nos quedan **10 GPIOs 100% libres, limpios y compatibles con RTC/PWM/I2C/I2S**:
* **Bus I2C Modular (Pack Salud):** `SDA = GPIO 4`, `SCL = GPIO 5` + Pin interrupción `IMU_INT = GPIO 6` (Pin RTC: permite despertar al ESP32 del *Deep Sleep* si el perro empieza a correr).
* **Bus Audio I2S (Pack Salud - Micrófono):** `I2S_WS = GPIO 7`, `I2S_SCK = GPIO 15`, `I2S_SD = GPIO 16` *(o `GPIO 45/46/47` según disposición física en J2/J3)*.
* **Salidas Pack Adiestramiento:**
  * `US_PWM_A = GPIO 17` / `GPIO 47` (Canal PWM complementario A a `25.000 Hz`).
  * `US_PWM_B = GPIO 18` / `GPIO 48` (Canal PWM complementario B invertido a `25.000 Hz`).
  * `VIB_PWM = GPIO 26` (Control PWM intensidad vibración háptica).
  * `ID_TRAIN = GPIO 45` (Detección *Plug & Play* del módulo de adiestramiento).

*(Nota: Al verificar físicamente la serigrafía lateral de vuestra Heltec Wireless Tracker en el taller, usaremos exclusivamente los pines serigrafiados en J2/J3 libres: `4, 5, 6, 7, 15/45, 16/46, 47, 48, 26` junto con los pines `Ve` [3.3V conmutado por `Vext`], `5V`/`3V3` y `GND`).*

---

## 3. Investigación Electrónica por Módulo (Selección de Componentes para Taller)

### Módulo 1: CORE RASTREO (Híbrido LoRa + GNSS + Wi-Fi BSSID)
Es la propia **Heltec Wireless Tracker** junto con su batería y antenas. No requiere chips adicionales, pero sí tres elementos físicos clave para el prototipo:

1. **Antena LoRa 868 MHz (Conector IPEX / U.FL):**
   * *Advertencia crítica de taller:* **Jamás encender el código de transmisión del `SX1262` sin la antena IPEX conectada**, ya que la potencia reflejada quema el amplificador RF interno. Para un collar, se recomienda una **antena helicoidal flexible de goma corta (5 cm, 868 MHz) o antena FPC adhesiva interna** pegada a la pared plástica de la carcasa.
2. **Batería:**
   * **Opción compacta (perros medianos/pequeños):** Batería **LiPo prismática `103450` (3.7 V, 1800–2000 mAh)** con circuito PCM de protección integrado y conector **`JST-SH 1.25 mm` de 2 pines** (ojo a la polaridad de Heltec antes de enchufar, suele venir cable rojo `+` y negro `-`, conviene medir con polímetro).
   * **Opción gran autonomía (perros grandes / caza / montaña):** Portapilas **18650** con celda de `3000–3500 mAh` (mencionada explícitamente en la Fase 1 de la guía docente).
3. **Geolocalización Híbrida (Cumplimiento Rúbrica 10/10):**
   * **Exterior:** El chip integrado `UC6580` capta GPS + Galileo.
   * **Interior (bajo cubierta):** Si tras el *timeout* no hay satélites, la propia antena Wi-Fi 2.4 GHz en PCB del ESP32-S3 escanea las direcciones MAC (`BSSID`) de los routers cercanos sin gastar hardware extra.

---

### Módulo 2: PACK ADIESTRAMIENTO (Ultrasonido Canino Puro + Vibración Háptica)

Aquí hay un reto electrónico muy interesante que suele fallar en proyectos amateur si no se diseña bien:

> [!WARNING]
> **¿Por qué NO sirve un buzzer común ni un sensor HC-SR04?**
> 1. Un **buzzer activo** tiene un oscilador fijo a ~2.7 kHz (totalmente audible y molesto para humanos).
> 2. Un **buzzer pasivo magnético estándar** cae en picado su respuesta acústica por encima de 6–8 kHz.
> 3. Una cápsula de sensor de distancia **`HC-SR04` está tallada mecánicamente para resonar exactamente a `40 kHz` ± 1 kHz**: si la excitas a 25 kHz apenas emite presión sonora (dB), y a 40 kHz la atenuación en aire y pelaje es muy alta.

#### Selección Óptima de Componentes para Adiestramiento:
1. **Transductor Ultrasónico Piezoeléctrico de Banda Ancha / Resonancia Canina (`22 kHz – 27 kHz`):**
   * **Componente comercial ideal:** Transductor piezoeléctrico ultrasónico abierto de **25 kHz** (ej. **`Manorshi MSO-P1625H12T`** de 16 mm, **`Pro-Wave 250ST160`** de `25.0 kHz` y `115 dB SPL`, o tweeter piezoeléctrico cerámico compacto tipo **Murataserie PKM / Kemo L010** que responde de `2 kHz a 30 kHz`).
   * **Frecuencia de trabajo recomendada en firmware:** Barrido (*chirp* o modulación FM) entre **`23.5 kHz` y `26.5 kHz`**. Es **100% silencioso para el oído humano adulto** (corte en ~17–19 kHz), pero cae exactamente en la zona de máxima sensibilidad auditiva del perro, provocando una reacción de atención inmediata sin causarle dolor si se limita a ráfagas cortas (`300–600 ms`).
2. **El Secreto de Potencia sin Bobinas Pesadas: Driver Puente-H (`DRV8833` o `L9110S`):**
   * Un piezoeléctrico conectado directo a un pin GPIO de `3.3 V` suena muy flojo porque los cristales piezoeléctricos necesitan excursión de voltaje pico a pico ($V_{pp}$).
   * En lugar de usar un convertidor *Boost* de 12V (que consume en reposo y mete ruido), usamos un **módulo diminuto de Puente-H doble `DRV8833`** (cuesta ~1,50 €, mide `18 x 21 mm` y tiene pin **`SLP` (Sleep)** con consumo de **`< 2 µA`** cuando está apagado):
     * **Canal A del `DRV8833` (Puente completo diferencial $\rightarrow$ Transductor 25 kHz):** Conectamos las dos patas del transductor piezoeléctrico entre `OUT1` y `OUT2` (sin conectar a GND). Con el periférico PWM `MCPWM` o `LEDC` del ESP32-S3 inyectamos `25 kHz` en `IN1` y la misma señal **invertida 180°** en `IN2`. Alimentado desde la batería (`~4.0 V`), el piezo ve una onda cuadrada diferencial de **`8.0 V pico a pico`** (+6 dB de potencia acústica extra sin transformador).
     * **Canal B del `DRV8833` ($\rightarrow$ Motor de Vibración Háptica):** Con el mismo chip `DRV8833` ya tenemos integrado el transistor de potencia y los diodos *flyback* para controlar el motor vibrador en `OUT3`/`OUT4`, permitiendo incluso **modular por PWM la intensidad de la vibración** (Toque suave 40% vs. Alerta firme 100%).
3. **Actuador Háptico:**
   * **Motor de vibración tipo moneda encapsulado (`ERM Coin Motor 1027` o `1034`, 3V, 10 mm diámetro, ~65 mA):** A diferencia de los motores cilíndricos con pesa excéntrica al aire, los **tipo moneda están blindados herméticamente**, no se traban con cables ni espuma dentro de la carcasa del collar y transmiten la vibración plana directamente a la correa del cuello.

---

### Módulo 3: PACK SALUD NIVEL 1 (Biometría No Invasiva sin contacto dérmico)

Al optar por **Nivel 1 (sin electrodos ni agujas que atraviesen el pelaje)**, todas las métricas de salud se extraen mediante **cinemática inercial de alta resolución**, **termohigrometría ambiental cercana al cuerpo** y **acústica de eventos clínicos**:

| Constante / Indicador de Salud | Sensor Recomendado (Módulo Breakout Taller) | Principio Físico y Algoritmo Embebido | Consumo Activo / Sleep |
| :--- | :--- | :--- | :--- |
| **1. Actividad Física, Sueño y Frecuencia Respiratoria en Reposo** | **Opción Pro:** **`BMI270`** o **`LSM6DS3TR-C`** (I2C `0x68`)<br>*Alternativa básica taller:* `MPU6050` | • **Actigrafía:** Integral de aceleración dinámica (ODBA - *Overall Dynamic Body Acceleration*), métrica estándar en biología veterinaria.<br>• **Frecuencia Respiratoria (RPM):** Cuando el perro duerme (`ODBA < umbral`), un filtro paso-banda (`0.15 Hz – 0.8 Hz`, equivalente a `9–48 resp/min`) sobre el eje Z del cuello mide la expansión torácica/cervical.<br>• **Wake-on-Motion:** Despierta al ESP32 solo si el perro se mueve. | **BMI270:** `30 µA` (modo bajo consumo) / `0.5 µA` apagado por `Vext`. |
| **2. Riesgo de Golpe de Calor (Índice Térmico Canino)** | **`BME280`** (I2C `0x76`) o **`SHT31`** (`0x44`) | Los perros **no sudan**; termorregulan jadeando. El golpe de calor depende críticamente de la combinación **Temperatura + Humedad Relativa** (si `T > 29 °C` y `HR > 70%`, el jadeo deja de enfriar al animal). Calcular el *Heat Index* junto al pelaje es mucho más útil y fiable que medir solo temperatura aislada por el pelo. | **`3.6 µA`** a 1 Hz / `0 µA` cortado por `Vext`. |
| **3. Salud Acústica: Ladrido/Estrés, Tos (Traqueobronquitis) y Prurito (Rascado)** | **`INMP441`** (I2S Digital) *(combinado con el IMU)* | • **Ladridos / Ansiedad por separación:** Picos acústicos > umbral en banda `400 Hz – 2.5 kHz`.<br>• **Detección de Rascado Dermatológico (Alergias/Pulgas):** Firma cruzada muy conocida en collares veterinarios: el `BMI270` detecta vibración rítmica rápida en el cuello (`3 – 6 Hz`) **sin desplazamiento GPS** y sin ladrido. | `1.4 mA` activo / `0 µA` cortado por `Vext`. |

> [!TIP]
> **Ventaja de usar `LSM6DS3` / `BMI270` frente al `MPU6050` clásico:** Ambos cuestan casi lo mismo (~2,50 € en módulo GY-LSM6DS3), usan exactamente los mismos 2 cables I2C (`SDA/SCL`), pero consumen **10 veces menos batería** que el `MPU6050` (que está descatalogado y consume ~3.6 mA). Aun así, nuestro código I2C puede soportar **ambos chips** indistintamente según lo que tengáis en el cajón del taller.

---

## 4. Gestión Energética Ultra-Bajo Consumo (`< 50 µA`) y Ventana de Escucha

Un punto vital al combinar **Rastreo con Deep Sleep (Rúbrica Fase 3)** y **Adiestramiento bajo demanda** es: *¿Cómo recibe el collar la orden de Ultrasonido si el ESP32 está en Deep Sleep?*

Implementamos **2 Perfiles Energéticos Conmutables** (igual que los dispositivos industriales):

1. **Perfil A — *Autonomía Extrema / Rastreo Híbrido* (Cumplimiento estricto Rúbrica `< 50 µA`):**
   * El collar duerme en `Deep Sleep` con `Vext = LOW` (`GPIO 3 = LOW` $\rightarrow$ GPS, pantalla TFT, sensores I2C y puente `DRV8833` reciben **0,00 V**, consumo residual total `~18–35 µA`).
   * Cada $T$ segundos (ej. `30 s` o `60 s`, o al instante si el pin `INT` del acelerómetro detecta movimiento brusco), despierta, adquiere posición **GNSS** (o **Wi-Fi BSSID** si está bajo techo), envía el **paquete LoRa de 12 Bytes** y abre inmediatamente una **Ventana RX de 1.5 segundos** (arquitectura *LoRaWAN Clase A*).
   * Si en la App el usuario activó *"Modo Paseo / Adiestramiento Activo"* o *"Modo Perro Perdido"*, la Estación Base le responde en esa ventana RX con un comando que cambia el collar al **Perfil B**.
2. **Perfil B — *Modo Paseo / Adiestramiento en Tiempo Real* (Baja Latencia):**
   * Mientras dura la sesión de entrenamiento o búsqueda activa, el `SX1262` permanece en `RxDutyCycle` / escucha continua (consumo ~5–12 mA con pantalla TFT apagada `GPIO 21 = LOW`), de modo que **cuando pulsas el botón de Ultrasonido 25 kHz o Vibración en el móvil, el perro recibe el estímulo en `< 80 milisegundos`**.

---

## 5. Lista de Materiales (BOM) para Montar el Prototipo en el Taller

Todo se puede montar de forma limpia sobre una pequeña placa perforada (*perfboard* / PCB prototipo de `5 x 7 cm`) donde pinchéis la Heltec y dos zócalos hembra para quitar y poner los módulos en directo delante del profesor durante la defensa:

| Bloque | Componente | Cantidad | Precio Aprox. | Interfaz |
| :--- | :--- | :---: | :---: | :--- |
| **Core (Rastreo)** | Placa **Heltec Wireless Tracker V1.1** (con antena LoRa 868 MHz) | 2 uds *(Collar + Base)* | ~24 € / ud | Integrado |
| **Alimentación** | Batería LiPo 3.7V `1800-2000 mAh` (conector JST 1.25mm) o Portapilas `18650` | 1 ud | ~8 € | `JST` + `GPIO 1/2` |
| **Interconexión** | Tiras de pines macho/hembra 2.54mm para hacer los **Slots Plug & Play** | 2 tiras | ~1 € | Mecánico |
| **Pack Adiestramiento** | Módulo Driver Puente-H doble **`DRV8833`** (con pin `SLP`) | 1 ud | ~1,80 € | 4 pines PWM + `SLP` |
| **Pack Adiestramiento** | Transductor Piezo Ultrasónico **`25 kHz`** (16mm abierto, ej. `250ST160` / tweeter piezo) | 1 ud | ~2,50 € | Salida `OUT1-OUT2` |
| **Pack Adiestramiento** | Motor de vibración háptica tipo moneda **`1027` / `1034` (3V)** | 1 ud | ~1,20 € | Salida `OUT3-OUT4` |
| **Pack Adiestramiento** | Resistencia `4.7 kΩ` (para pin `ID_TRAIN` de autodescubrimiento) | 1 ud | ~0,05 € | `GPIO 45` a `GND` |
| **Pack Salud (Nivel 1)** | Módulo IMU 6 ejes **`GY-LSM6DS3` / `BMI270`** *(o `GY-521 MPU6050`)* | 1 ud | ~2,80 € | I2C (`GPIO 4/5`) |
| **Pack Salud (Nivel 1)** | Módulo Ambiental **`BME280`** (3.3V, Temp + Humedad golpe de calor) | 1 ud | ~3,00 € | I2C (`GPIO 4/5`) |
| **Pack Salud (Nivel 1)** | Micrófono digital MEMS **`INMP441`** (Ladridos / ansiedad) | 1 ud | ~2,50 € | I2S (`GPIO 7/15/16`) |

---

## 6. Encaje del Payload Modular dentro del Límite de 12 Bytes de la Rúbrica

Incluso con los 3 módulos conectados a la vez, **seguimos cumpliendo estrictamente el límite `≤ 12 Bytes` de la rúbrica** gracias a la codificación binaria escalada:

| Byte(s) | Campo | Tipo | Contenido Modular (Exterior GNSS vs Interior Wi-Fi) |
| :---: | :--- | :---: | :--- |
| `0..3` | `lat_or_bssid0` | `int32_t` | **Exterior:** `Latitud × 10⁷` \| **Interior:** Primeros 4 bytes de la MAC Wi-Fi (`BSSID[0..3]`) |
| `4..7` | `lon_or_bssid1` | `int32_t` | **Exterior:** `Longitud × 10⁷` \| **Interior:** `BSSID[4..5]` (2 B) + `Wi-Fi RSSI` (1 B) + `Sats/HDOP` (1 B) |
| `8..9` | `alt_or_health` | `int16_t` | **Sin Pack Salud:** Altitud GNSS en metros (`int16_t`).<br>**Con Pack Salud:** Byte 8 = Temp/HeatIndex (`0.5°C/bit`), Byte 9 = Resp. RPM / Contador Ladridos. *(O alternancia par/impar de trama para enviar también altitud)*. |
| `10` | `bat_and_mods` | `uint8_t` | Bits `0..4`: Batería (`0–100%` en pasos de 3.2%) \| Bit `5`: `0=GNSS / 1=Wi-Fi BSSID` \| Bit `6`: `Pack Train OK` \| Bit `7`: `Pack Salud OK` |
| `11` | `state_and_crc` | `uint8_t` | Bits `0..1`: Estado (`Reposo`, `Paseo`, `Carrera`, `Rascado/Alerta`) \| Bits `2..7`: `CRC-6` de integridad |
| **TOTAL** | **Trama LoRa** | **12 Bytes** | **Time-on-Air en SF7 / 125 kHz ≈ `41.2 ms` (cumple holgadamente Duty Cycle < 1%)** |
