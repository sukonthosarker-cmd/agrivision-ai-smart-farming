/*
 * AgriVision AI — Sanitized Reference Firmware (ESP32 Dev Module / AGRI-1001)
 * Thesis: Design and Implementation of a Solar-Powered IoT and AI-Based Smart Farming System
 * Authors: Sukontho, Dipok Chandra Roy (EEE 4000, Group 44, DUET)
 *
 * Verified Pin Assignments (ESP32 Dev Module):
 *   - GPIO 34 : Capacitive Soil Moisture Sensor (SIG, ADC1)
 *   - GPIO 35 : Raindrop Sensor Module (AO, ADC1)
 *   - GPIO 4  : DHT22 Air Temperature & Humidity (DATA)
 *   - GPIO 27 : DS18B20 Waterproof Soil Probe (DQ, 4.7 kOhm pull-up to 3.3V)
 *   - GPIO 21 : BH1750 FVI Light Sensor (SDA)
 *   - GPIO 22 : BH1750 FVI Light Sensor (SCL)
 *   - GPIO 26 : 1-Channel 5V Relay Module (SIG)
 *
 * Security: Copy ../secrets_example.h to ./secrets.h before compiling.
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <DHT.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <BH1750.h>
#include <ArduinoJson.h>
#include "secrets.h"

// ---------------- Verified Pin Definitions ----------------
#define PIN_SOIL_ADC     34
#define PIN_RAIN_ADC     35
#define PIN_DHT22        4
#define PIN_DS18B20      27
#define PIN_I2C_SDA      21
#define PIN_I2C_SCL      22
#define PIN_RELAY_SIG    26

// Set true for active-LOW opto-isolated relay modules
#define RELAY_ACTIVE_LOW true

// ---------------- Shared Calibration & Safety Constants ----------------
const int   SOIL_DRY_ADC           = 3100;   // Eq. (3.1) dry ADC calibration count
const int   SOIL_WET_ADC           = 1300;   // Eq. (3.1) wet ADC calibration count
const int   RAIN_ADC_THRESHOLD     = 2200;   // Below threshold = local rain detected
const int   SOIL_HYSTERESIS        = 5;      // 5-percentage-point switching band
const int   DRY_RUN_MIN_GAIN       = 5;      // Minimum >= 5% moisture gain in 20 s
const unsigned long DRY_RUN_LOCK_MS   = 2000;   // 2 s startup lock delay
const unsigned long DRY_RUN_WINDOW_MS = 20000;  // 20 s moisture-response window
const float PUMP_FLOW_L_PER_SEC    = 0.033f; // Nominal run-time volume factor (~2.0 L/min)
const unsigned long LOOP_INTERVAL_MS = 2000;

// ---------------- Sensor Objects ----------------
DHT dht(PIN_DHT22, DHT22);
OneWire oneWire(PIN_DS18B20);
DallasTemperature soilTempSensor(&oneWire);
BH1750 lightMeter;

// ---------------- Controller State ----------------
String controlMode        = "AUTO"; // "AUTO" or "MANUAL"
bool   manualPumpRequest  = false;
bool   forecastRainHold   = false;
int    moistureThreshold  = 42;     // Start below threshold; stop at threshold + 5

bool   pumpRunning        = false;
bool   dryRunLatched      = false;
bool   baselineLocked     = false;
int    baselineMoisture   = 0;

unsigned long pumpStartMillis     = 0;
unsigned long totalPumpRunSec     = 0;
unsigned long lastLoopMillis      = 0;
unsigned long lastSecTickMillis   = 0;

// ---------------- Helper Functions ----------------
int computeSoilMoistureIndex(int rawAdc) {
  int pct = (int)floor((100.0 * (SOIL_DRY_ADC - rawAdc)) / (SOIL_DRY_ADC - SOIL_WET_ADC));
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return pct;
}

void setPumpOutput(bool on) {
  if (on && !pumpRunning) {
    pumpStartMillis = millis();
    lastSecTickMillis = millis();
    baselineLocked = false;
  }
  pumpRunning = on;
  int level = RELAY_ACTIVE_LOW ? (on ? LOW : HIGH) : (on ? HIGH : LOW);
  digitalWrite(PIN_RELAY_SIG, level);
}

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(WiFi.status() == WL_CONNECTED ? " Connected!" : " Offline (local safety active)");
}

void syncWithFirebase(int rawAdc, int soilPct, float airT, float airH,
                      float soilT, float lux, bool rainLocal) {
  if (WiFi.status() != WL_CONNECTED) return;

  // 1. Fetch remote control settings
  {
    HTTPClient http;
    String url = String(FIREBASE_RTDB_URL) + "/devices/" + DEVICE_KIT_ID +
                 "/control.json?auth=" + FIREBASE_AUTH_TOKEN;
    http.begin(url);
    int code = http.GET();
    if (code == 200) {
      JsonDocument doc;
      if (!deserializeJson(doc, http.getString())) {
        if (!doc["mode"].isNull()) controlMode = doc["mode"].as<String>();
        if (!doc["threshold"].isNull()) moistureThreshold = doc["threshold"].as<int>();
        if (!doc["forecastRainHold"].isNull()) forecastRainHold = doc["forecastRainHold"].as<bool>();
        if (!doc["manualPump"].isNull()) manualPumpRequest = doc["manualPump"].as<bool>();
        if (!doc["clearDryRun"].isNull() && doc["clearDryRun"].as<bool>()) {
          dryRunLatched = false;
        }
      }
    }
    http.end();
  }

  // 2. Push telemetry snapshot
  {
    HTTPClient http;
    String url = String(FIREBASE_RTDB_URL) + "/devices/" + DEVICE_KIT_ID +
                 "/telemetry.json?auth=" + FIREBASE_AUTH_TOKEN;
    http.begin(url);
    http.addHeader("Content-Type", "application/json");

    JsonDocument out;
    out["soilRawAdc"]           = rawAdc;
    out["soilMoisture"]         = soilPct;
    out["airTemp"]              = isnan(airT) ? 0.0 : airT;
    out["humidity"]             = isnan(airH) ? 0.0 : airH;
    out["soilTemp"]             = (soilT == DEVICE_DISCONNECTED_C) ? 0.0 : soilT;
    out["lux"]                  = (lux < 0) ? 0 : (int)round(lux);
    out["rainDetected"]         = rainLocal;
    out["pumpState"]            = pumpRunning;
    out["dryRunAlert"]          = dryRunLatched;
    out["pumpRunSeconds"]       = totalPumpRunSec;
    out["estimatedWaterLiters"] = round(totalPumpRunSec * PUMP_FLOW_L_PER_SEC * 100.0) / 100.0;

    String payload;
    serializeJson(out, payload);
    http.PATCH(payload);
    http.end();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_RELAY_SIG, OUTPUT);
  setPumpOutput(false);

  analogReadResolution(12);
  dht.begin();
  soilTempSensor.begin();
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);

  connectWiFi();
  Serial.println("AgriVision AI Controller Ready (" DEVICE_KIT_ID ")");
}

void loop() {
  unsigned long now = millis();

  if (pumpRunning && (now - lastSecTickMillis >= 1000)) {
    totalPumpRunSec += (now - lastSecTickMillis) / 1000;
    lastSecTickMillis = now;
  }

  if (now - lastLoopMillis < LOOP_INTERVAL_MS) return;
  lastLoopMillis = now;

  int   rawSoil   = analogRead(PIN_SOIL_ADC);
  int   soilPct   = computeSoilMoistureIndex(rawSoil);
  int   rawRain   = analogRead(PIN_RAIN_ADC);
  bool  rainLocal = (rawRain < RAIN_ADC_THRESHOLD);
  float airT      = dht.readTemperature();
  float airH      = dht.readHumidity();
  soilTempSensor.requestTemperatures();
  float soilT     = soilTempSensor.getTempCByIndex(0);
  float lux       = lightMeter.readLightLevel();

  // Deterministic Local Irrigation & Safety Logic
  if (dryRunLatched) {
    setPumpOutput(false);
  } else if (controlMode == "MANUAL") {
    setPumpOutput(manualPumpRequest);
  } else {
    if (rainLocal || forecastRainHold) {
      setPumpOutput(false);
    } else if (!pumpRunning && soilPct < moistureThreshold) {
      setPumpOutput(true);
    } else if (pumpRunning && soilPct >= (moistureThreshold + SOIL_HYSTERESIS)) {
      setPumpOutput(false);
    }

    // 20 s moisture-gain dry-run interlock with 2 s startup lock delay
    if (pumpRunning) {
      unsigned long elapsed = now - pumpStartMillis;
      if (!baselineLocked && elapsed >= DRY_RUN_LOCK_MS) {
        baselineMoisture = soilPct;
        baselineLocked = true;
      }
      if (baselineLocked && elapsed >= (DRY_RUN_LOCK_MS + DRY_RUN_WINDOW_MS)) {
        if ((soilPct - baselineMoisture) < DRY_RUN_MIN_GAIN) {
          dryRunLatched = true;
          setPumpOutput(false);
          Serial.println("[ALERT] Dry-run cutoff latched: moisture gain < 5% over 20 s.");
        } else {
          pumpStartMillis = now;
          baselineLocked = false;
        }
      }
    }
  }

  float waterL = totalPumpRunSec * PUMP_FLOW_L_PER_SEC;
  Serial.printf("ADC=%d | Moisture=%d%% | AirT=%.1fC | Hum=%.1f%% | SoilT=%.1fC | Lux=%.0f | Rain=%d | Pump=%d | Water=%.2fL | DryRun=%d\n",
                rawSoil, soilPct, airT, airH, soilT, lux, rainLocal, pumpRunning, waterL, dryRunLatched);

  syncWithFirebase(rawSoil, soilPct, airT, airH, soilT, lux, rainLocal);
}
