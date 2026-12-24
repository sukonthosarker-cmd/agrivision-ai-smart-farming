# Hardware Schematic Pin Map, BOM & Electrical Notes

**Schematic File:** `Schematic_AgriVision-AI_2026-12-24_clean.svg` (EasyEDA, Rev 1.0, Drawn by Sukontho, 2026-12-24)  
**Documented Kits:** `AGRI-1001` (`ESP32 Dev Module`) and `AGRI-1002` (`ESP32-S3-N16R8 WROOM-1`)

---

## 1. Solar Power Distribution Architecture

```text
[12V 10W Solar Panel (U2)]
       │  +Vin (Pin 1) -> U1 +Vin (Pin 6)   [12V Photovoltaic Input]
       │  -Vin (Pin 2) -> U1 -Vin (Pin 7)
       ▼
[MPPT CN3791 Solar Charger (U1)]
       │  +Vout (Pin 2) -> U3 + (Pin 10)    [3.7V 1S Li-ion Charging Stage]
       │  -Vout (Pin 3) -> U3 - (Pin 11)
       ▼
[18650 Battery Shield V3 (U3)]
       │  + (Pin 12) [5V Regulated Output] ─┬─> Controller 5V Input
       │                                    ├─> 1-Ch 5V Relay Module VCC
       │                                    └─> 1-Ch 5V Relay Module COM
       │  - (Pin 13) [Common GND] ──────────┴─> Relay GND, 1N4007 Anode (A),
       │                                        DC Pump (-), Controller GND, Sensor GNDs
       ▼
[Controller On-Board 3.3V Regulator]
       └──> 3.3V Sensor Rail ──> Soil Moisture VCC, Raindrop VCC, DHT22 VCC,
                                 DS18B20 VCC, BH1750 VCC, R1 (4.7 kΩ Pull-Up)
```

---

## 2. Exact Pin-to-Pin Wiring Table (Both Kits)

| Ref | Module / Component | Module Pin | `AGRI-1001` (ESP32) | `AGRI-1002` (ESP32-S3-N16R8) | Net / Notes |
| :--- | :--- | :--- | :---: | :---: | :--- |
| `U2` | 12V 10W Solar Panel | `+Vin` / `-Vin` | `U1 +Vin` / `-Vin` | `U1 +Vin` / `-Vin` | `12V` solar input |
| `U1` | MPPT CN3791 | `+Vout` / `-Vout` | `U3 +` / `-` | `U3 +` / `-` | `3.7V` Li-ion rail |
| `U3` | 18650 Battery Shield V3 | `+` / `-` | `5V` / `GND` | `5V` (Pin 21) / `GND` (Pin 22) | `5V` regulated rail + relay supply |
| `P1` | Capacitive Soil Moisture Sensor | `SIG` | **`GPIO 34`** | **`GPIO 4`** (Pin 4) | ADC1 (Wi-Fi safe) |
| `P1` | Capacitive Soil Moisture Sensor | `VCC` / `GND` | `3.3V` / `GND` | `3V3` (Pin 1) / `GND` (Pin 22) | `3.3V` sensor rail |
| `U7+U9` | Raindrop Pad + Module | `AO` | **`GPIO 35`** | **`GPIO 5`** (Pin 5) | ADC1 analog output |
| `U7+U9` | Raindrop Pad + Module | `Vcc` / `GND` | `3.3V` / `GND` | `3V3` (Pin 1) / `GND` (Pin 22) | `3.3V` sensor rail |
| `U10` | DHT22 Temp & Humidity | `DATA` | **`GPIO 4`** | **`GPIO 6`** (Pin 6) | Digital single-bus |
| `U10` | DHT22 Temp & Humidity | `Vcc` / `GND` | `3.3V` / `GND` | `3V3` (Pin 1) / `GND` (Pin 22) | `3.3V` sensor rail |
| `U11` | DS18B20 Waterproof Probe | `DQ` | **`GPIO 27`** | **`GPIO 7`** (Pin 7) | 1-Wire data + `R1` pull-up |
| `R1` | Axial Resistor (`4.7 kΩ`) | Pin 1 / Pin 2 | `3.3V` / `GPIO 27` | `3.3V` / `GPIO 7` | 1-Wire pull-up resistor |
| `U11` | DS18B20 Waterproof Probe | `Vcc` / `GND` | `3.3V` / `GND` | `3V3` (Pin 1) / `GND` (Pin 22) | `3.3V` sensor rail |
| `U12` | BH1750 FVI Light Sensor | `SDA` / `SCL` | **`GPIO 21` / `GPIO 22`** | **`GPIO 8` (Pin 12) / `GPIO 9` (Pin 15)** | I2C bus |
| `U12` | BH1750 FVI Light Sensor | `Vcc` / `GND` | `3.3V` / `GND` | `3V3` (Pin 1) / `GND` (Pin 22) | `3.3V` sensor rail |
| `U6` | 1-Channel 5V Relay Module | `SIG` | **`GPIO 26`** | **`GPIO 16`** (Pin 9) | Digital actuator trigger |
| `U6` | 1-Channel 5V Relay Module | `COM` / `NO` | `5V` / Pump `+` | `5V` / Pump `+` | Switched pump rail |
| `D1` | `1N4007` Flyback Diode | `K` / `A` | Pump `+` / `GND` | Pump `+` / `GND` | Inductive kickback clamp |
| `MQT1` | 3–6V DC Submersible Pump | `+` / `-` | Relay `NO` / `GND` | Relay `NO` / `GND` | Switched `5V` load |

---

## 3. Bill of Materials (BOM)

| Ref | Component | Qty | Role / Specification |
| :--- | :--- | :---: | :--- |
| `U5` | ESP32-S3-DevKitC-1 (N16R8) / ESP32 DevKit | 1 | Wi-Fi microcontroller (`AGRI-1002` / `AGRI-1001`) |
| `U2` | Solar Panel | 1 | 12 V, 10 W photovoltaic generation |
| `U1` | CN3791 MPPT Charge Controller | 1 | 12 V solar-to-1S Li-ion MPPT charging |
| `U3` | 18650 Battery Shield V3 + 3.7 V 18650 Cell | 1 | Energy storage and 5 V boost output |
| `P1` | Capacitive Soil Moisture Sensor | 1 | Corrosion-resistant analog moisture probe |
| `U7, U9` | Raindrop Sensor Plate & Comparator Module | 1 | Local rainfall detection (`AO`) |
| `U10` | DHT22 (AM2302) | 1 | Ambient air temperature & relative humidity |
| `U11` | DS18B20 Waterproof Probe | 1 | Soil temperature sensing (1-Wire) |
| `R1` | `4.7 kΩ` Resistor (1/4 W) | 1 | External pull-up resistor for DS18B20 `DQ` |
| `U12` | BH1750 FVI (GY-302) | 1 | Ambient light intensity (lux) via I2C |
| `U6` | 1-Channel 5V Relay Module | 1 | Opto-isolated pump switching |
| `D1` | `1N4007` Rectifier Diode | 1 | Reverse-biased flyback protection across pump |
| `MQT1` | 3–6V DC Mini Submersible Water Pump | 1 | Field irrigation actuator |

---

## 4. Schematic Audit Summary (Original vs. Cleaned SVG)

Programmatic netlist inspection of `Schematic_AgriVision-AI_2026-12-24_original.svg` identified three presentation/label defects that were corrected in `Schematic_AgriVision-AI_2026-12-24_clean.svg`:
1. **Corrected Output Polarity Labels on `U1` (`MPPT CN3791`):** Pins 2 and 3 previously had inverted `-Vout` / `+Vout` labels relative to the `3.7V` wire entering `Battery Shield V3` `+` (Pin 10). Corrected so `+Vout -> +` and `-Vout -> -`.
2. **Corrected Spelling:** Fixed `"Raindrop mdule"` to `"Raindrop Module"`.
3. **Canvas Cleanup:** Removed stray `"Text"` annotation at `(-65.02, -970)` and invisible orphan `U8` annotation, tightening the SVG `viewBox` for clean rendering in GitHub and print media.
