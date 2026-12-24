# AgriVision AI — Solar-Powered IoT & AI-Based Smart Farming System

[![Live PWA](https://img.shields.io/badge/Live%20App-Vercel%20PWA-059669?style=for-the-badge&logo=vercel&logoColor=white)](https://agrivisionai-project.vercel.app)
[![Controller](https://img.shields.io/badge/Hardware-ESP32%20%26%20ESP32--S3-0F766E?style=for-the-badge&logo=espressif&logoColor=white)](#3-dual-kit-hardware-pin-maps)
[![Cloud](https://img.shields.io/badge/Cloud-Firebase%20RTDB%20%26%20Firestore-FFCA28?style=for-the-badge&logo=firebase&logoColor=black)](#5-repository-structure)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue?style=for-the-badge)](LICENSE)

> **Design and Implementation of a Solar-Powered IoT and AI-Based Smart Farming System with a Mobile Application**  
> Undergraduate Thesis (**EEE 4000**, Group 44) — Department of Electrical and Electronic Engineering (EEE), Dhaka University of Engineering & Technology (DUET), Gazipur, Bangladesh.

- **Lead Developer & Team Coordinator:** [Sukontho](https://github.com/sukonthosarker-cmd)
- **Co-Author (Hardware Assembly & Bench Verification):** Dipok Chandra Roy
- **Supervisor:** Md. Mamun Sikder, Assistant Professor, Dept. of EEE, DUET
- **Live Web Application (PWA):** [https://agrivisionai-project.vercel.app](https://agrivisionai-project.vercel.app)
- **Thesis Submission Tag:** `v1.0-thesis`

---

## 1. Engineering Summary

**AgriVision AI** is an end-to-end embedded IoT and Progressive Web Application (PWA) prototype engineered for autonomous, off-grid precision irrigation and smallholder farm operations in Bangladesh.

The system uses a **decoupled safety-first architecture**: deterministic irrigation control and dry-run protection execute locally on solar-powered `ESP32` / `ESP32-S3` microcontrollers regardless of internet instability, while Firebase Realtime Database (RTDB), Cloud Firestore, and a bilingual (English / Bangla) mobile web application handle telemetry monitoring, AI-assisted crop advisory, local farmer–buyer trading, and farm accounting.

### Key Technical Highlights
- **Off-Grid Solar Power Stage:** 12 V 10 W photovoltaic panel -> `CN3791` MPPT Li-ion charger (3.7 V stage) -> 18650 Battery Shield V3 (regulated 5 V rail) -> ESP32-S3 3.3 V sensor rail, with `1N4007` flyback suppression across the DC submersible pump.
- **Deterministic Control & Safety Interlocks:**
  - **5-percentage-point hysteresis band** (`SOIL_HYSTERESIS = 5`) to eliminate relay chatter.
  - **Local rain sensor hold** combined with a **12-hour forecast rain hold** via Open-Meteo API.
  - **20 s dry-run protection** (2 s startup lock delay; latches pump off with alert if soil moisture gain `< 5` percentage points within 20 s).
- **Verified End-to-End Telemetry Integrity:** Raw ADC counts (`SOIL_DRY_ADC = 3100`, `SOIL_WET_ADC = 1300`), soil moisture index, and all six environmental indications traced consistently across serial logs, Firebase RTDB, and the farmer UI.
- **Bilingual Farmer & Buyer PWA:** English and Bangla interface deployed on Vercel with kit-ID/PIN pairing access control, AI crop advisory, privacy-first manual location lookup (OpenStreetMap Nominatim), 10 km direct farmer–buyer bidding, and a Smart Tally Khata ledger.

---

## 2. System Schematic (`ESP32-S3-N16R8` — `AGRI-1002`)

![AgriVision AI Hardware Schematic](schematics/Schematic_AgriVision-AI_2026-12-24_clean.svg)

> Full pin-to-pin wiring tables for both controller builds, power distribution diagram, Bill of Materials (BOM), and schematic audit notes are documented in [`schematics/PIN_MAP_AND_BOM.md`](schematics/PIN_MAP_AND_BOM.md).

---

## 3. Dual-Kit Hardware Pin Maps (`AGRI-1001` & `AGRI-1002`)

Both controller variants share identical calibration constants (`SOIL_DRY_ADC = 3100`, `SOIL_WET_ADC = 1300`, `HYSTERESIS = 5%`, `20 s` dry-run window) and ADC1-safe analog assignments so Wi-Fi operation never interferes with soil or rain sensing.

| Module / Actuator | Signal Pin | `AGRI-1001` (ESP32) | `AGRI-1002` (ESP32-S3-N16R8) | Power Rail | Notes |
| :--- | :--- | :---: | :---: | :---: | :--- |
| **Capacitive Soil Moisture (`P1`)** | `SIG` | `GPIO 34` | `GPIO 4` | `3.3V` / `GND` | ADC1 analog input |
| **Raindrop Sensor Module (`U7`+`U9`)** | `AO` | `GPIO 35` | `GPIO 5` | `3.3V` / `GND` | ADC1 analog input |
| **DHT22 Air Temp & Humidity (`U10`)** | `DATA` | `GPIO 4` | `GPIO 6` | `3.3V` / `GND` | Single-bus digital |
| **DS18B20 Waterproof Probe (`U11`)** | `DQ` | `GPIO 27` | `GPIO 7` | `3.3V` / `GND` | `4.7 kΩ` pull-up (`R1`) to `3.3V` |
| **BH1750 FVI Light Sensor (`U12`)** | `SDA` / `SCL` | `GPIO 21` / `GPIO 22` | `GPIO 8` / `GPIO 9` | `3.3V` / `GND` | I2C digital lux bus |
| **1-Channel 5V Relay Module (`U6`)** | `SIG` | `GPIO 26` | `GPIO 16` | `5V` / `GND` | Switches `5V` (`COM` -> `NO`) |
| **DC Submersible Pump + `1N4007`** | `+` / `-` | Relay `NO` / `GND` | Relay `NO` / `GND` | `5V` | Reverse-biased flyback diode `D1` |

---

## 4. Verified Experimental Results (Chapter IV — Table 4.9)

All performance claims are bounded strictly to documented bench and software verification trials.

| Objective | Target Specification | Verified Outcome | Assessment & Scope Boundary |
| :--- | :--- | :--- | :--- |
| **O1** | Solar field unit with 5 sensor modules and automatic interlocks | All 5 sensors and relay pump operational; 5-point switching band, rain/12-hour forecast holds, and 20 s dry-run stop with alert verified. | Functional check met. Physical pipe flow unverified. |
| **O2** | Six shared environmental readings and `0.01 L` water estimate precision | 6/6 environmental indications match across serial, Firebase, and UI; run-time water estimate (`7.90 L` capture) reproduced with `0.00 L` difference. | Met for recorded capture set. |
| **O3** | Two kit identities, pairing access control, and latency comparison | `50/50` valid pairings accepted and `50/50` invalid attempts rejected; two-way latency `4.5 s` (weak network) vs `1.8 s` (4G/Wi-Fi). | Met across `AGRI-1001` & `AGRI-1002`. |
| **O4** | Bilingual farmer–buyer PWA and ledger sales reconciliation | Five accepted offers totalling `BDT 82,370` reconciled with seasonal farm ledger to `BDT 0` difference. | Arithmetic met. Buyer testing partial; AI crop advice unvalidated against agronomic ground truth. |

---

## 5. Repository Structure

```text
agrivision-ai-smart-farming/
├── README.md                                        # Engineering overview, schematics & test results
├── SECURITY.md                                      # Secret hygiene & credential exclusion policy
├── LICENSE                                          # MIT License
├── .gitignore                                       # Blocks .env*, secrets.h, keys & build artifacts
├── schematics/
│   ├── Schematic_AgriVision-AI_2026-12-24_clean.svg # Audited & cleaned EasyEDA vector schematic
│   ├── Schematic_AgriVision-AI_2026-12-24_original.svg # Original EasyEDA export snapshot
│   └── PIN_MAP_AND_BOM.md                           # Dual-kit pin maps, power rail diagram & BOM
├── firmware/
│   ├── README.md                                    # Arduino IDE board & library setup instructions
│   ├── secrets_example.h                            # Sanitized Wi-Fi & Firebase credential template
│   ├── AGRI_1001_ESP32/
│   │   └── AGRI_1001_ESP32.ino                      # Sanitized ESP32 firmware (GPIO 34/35/4/27/21/22/26)
│   └── AGRI_1002_ESP32_S3/
│       └── AGRI_1002_ESP32_S3.ino                   # Sanitized ESP32-S3 firmware (GPIO 4/5/6/7/8/9/16)
├── firebase/
│   ├── README.md                                    # RTDB & Firestore setup instructions
│   ├── rtdb_schema_template.json                    # Sanitized schema for AGRI-1001 & AGRI-1002
│   ├── database.rules.example.json                  # Sanitized RTDB access rules
│   └── firestore.rules.example                      # Sanitized Firestore access rules
├── web-app/
│   ├── README.md                                    # PWA architecture, live URL & Vercel setup
│   └── .env.example                                 # Sanitized environment variable template
└── docs/
    └── APPENDIX_B2_REFERENCE.md                     # Thesis Appendix B.2 & Table B.1 archive record
```

---

## 6. Reproducibility & Local Setup

### A. Evaluate Live Web Application
Open [https://agrivisionai-project.vercel.app](https://agrivisionai-project.vercel.app) in any desktop or mobile browser. No local build is required to inspect the bilingual UI and farmer/buyer workflows.

### B. Build & Flash Firmware (`AGRI-1001` or `AGRI-1002`)
1. Open the target sketch in Arduino IDE (`firmware/AGRI_1001_ESP32/AGRI_1001_ESP32.ino` or `firmware/AGRI_1002_ESP32_S3/AGRI_1002_ESP32_S3.ino`).
2. Copy `firmware/secrets_example.h` into the same sketch folder as `secrets.h` (automatically ignored by `.gitignore`) and enter your local Wi-Fi and Firebase RTDB credentials.
3. Install the libraries listed in [`firmware/README.md`](firmware/README.md), select **ESP32 Dev Module** or **ESP32S3 Dev Module**, and upload.

### C. Security Notice
Per [`SECURITY.md`](SECURITY.md), live API keys, Wi-Fi passwords, Firebase service keys, and real pairing PINs are intentionally excluded from version control.

---

## 7. Citation

```bibtex
@misc{sukontho2026agrivision,
  author       = {Sukontho and Roy, Dipok Chandra},
  title        = {Design and Implementation of a Solar-Powered IoT and AI-Based Smart Farming System with a Mobile Application},
  howpublished = {Undergraduate Thesis (EEE 4000), Department of Electrical and Electronic Engineering, Dhaka University of Engineering \& Technology (DUET), Gazipur, Bangladesh},
  year         = {2026},
  url          = {https://github.com/sukonthosarker-cmd/agrivision-ai-smart-farming},
  note         = {Release v1.0-thesis}
}
```
