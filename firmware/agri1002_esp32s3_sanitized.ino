/*
 * AgriVision AI - Sanitized Firmware (Public GitHub Release)
 * Features: Decoupled Local Safety (5% Hysteresis, 20s Dry-Run Cutoff,
 *           Local Rain Hold, 12h Stale Forecast Expiry), Dual-Kit Telemetry,
 *           Captive Portal Wi-Fi Setup, Daily Water Metering & HIL Simulation.
 *
 * IMPORTANT: Replace placeholder Firebase credentials and DEVICE_PIN below
 *            before flashing to hardware. Do NOT commit real secrets.
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <BH1750.h>
#include <DHT.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <math.h>
#include <time.h>

// ================= FIREBASE & DEVICE 2 CONFIG (SANITIZED) =================
const String FIREBASE_API_KEY = "YOUR_FIREBASE_WEB_API_KEY";
const String FIREBASE_DB_URL  = "https://YOUR_PROJECT_ID-default-rtdb.asia-southeast1.firebasedatabase.app";
const String DEVICE_ID        = "AGRI-1002";
const String DEVICE_EMAIL     = "YOUR_DEVICE_2_AUTH_EMAIL";    // e.g., agri1002@device.example.com
const String DEVICE_PASS      = "YOUR_DEVICE_2_AUTH_PASSWORD";
const String DEVICE_PIN       = "YOUR_8_CHAR_PORTAL_PIN";      // Wi-Fi Setup Portal AP password (min 8 chars)

// ================= ESP32-S3 N16R8 SAFE PIN DEFINITIONS =================
#define SOIL_PIN         4     // ADC1_CH3 (Capacitive Soil Moisture Sensor)
#define RAIN_PIN         5     // ADC1_CH4 (Rain Sensor Analog)
#define DHT_PIN          6     // DHT22 data pin
#define DS18B20_PIN      7     // Soil temperature (OneWire + 4.7k pull-up to 3.3V)
#define SDA_PIN          8     // I2C SDA (BH1750)
#define SCL_PIN          9     // I2C SCL (BH1750)
#define RELAY_PIN        16    // Safe GPIO right below pin 15
#define STATUS_LED_PIN   48    // Onboard RGB LED on ESP32-S3 N16R8
#define WIFI_RESET_BTN   0     // Onboard BOOT button
#define RELAY_ACTIVE_LOW false // Jumper Cap 'H' = false | Jumper Cap 'L' = true

// ================= CALIBRATION & THRESHOLDS =================
const int   SOIL_DRY_ADC             = 3100;
const int   SOIL_WET_ADC             = 1300;
const int   SOIL_HYSTERESIS          = 5;
const int   RAIN_PROB_HOLD_THRESHOLD = 60;
const float RAIN_MM_HOLD_THRESHOLD   = 1.5f;
const long  GMT_OFFSET_SEC           = 6 * 3600; // Bangladesh Standard Time (UTC+6)

// ================= TIMING CONSTANTS =================
const unsigned long CONTROL_INTERVAL_MS     = 500UL;      // Fast control, HIL & calibration polling (0.5s)
const unsigned long TELEMETRY_INTERVAL_MS   = 3000UL;     // Live telemetry sync (3s)
const unsigned long WATERLOG_RUNNING_MS     = 30000UL;    // Sync waterLog every 30s while pump runs
const unsigned long WATERLOG_IDLE_MS        = 300000UL;   // Sync daily weather/soil averages every 5 min
const unsigned long WEATHER_INTERVAL_MS     = 1800000UL;  // Open-Meteo forecast every 30 mins
const unsigned long WEATHER_MAX_AGE_MS      = 43200000UL; // Expire stale forecast after 12 hours offline
const unsigned long TOKEN_REFRESH_MS        = 2700000UL;  // Firebase token refresh every 45 mins
const unsigned long WIFI_RETRY_MS           = 8000UL;     // Wi-Fi reconnect retry (8s)

// ================= OBJECTS =================
DHT dht(DHT_PIN, DHT22);
BH1750 lightMeter;
OneWire oneWire(DS18B20_PIN);
DallasTemperature ds18b20(&oneWire);
Preferences prefs;
WiFiClientSecure rtdbClient;
HTTPClient rtdbHttp;
WebServer webServer(80);
DNSServer dnsServer;

// ================= SYSTEM STATE VARIABLES =================
bool portalMode = false;
unsigned long pendingRestartAt = 0;
String cachedScanOptions = "";
String savedSsid = "", savedPass = "", idToken = "";

bool bh1750Ready = false, blinkState = false, hasResetNonce = false;
bool firstBootSync = true;
bool forceTelemetryNow = false;
bool ntpConfigured = false;
uint64_t lastResetNonce = 0;
unsigned long tokenFetchedAt = 0, lastControlMs = 0, lastTelemetryMs = 0, lastWiFiRetry = 0;
unsigned long bootBtnHeldSince = 0, lastBlinkTime = 0, lastWeatherCheckMs = 0;
unsigned long lastWaterLogPushMs = 0;

// ================= CONTROL, PROFILE & PUMP STATE =================
bool   manualPumpCmd         = false;
bool   smartWeatherEnabled   = true;
bool   demoRainAlert         = false;
bool   isCalibrating         = false;
bool   weatherNeedRefresh    = true;
String currentMode           = "auto";
int    soilThreshold         = 35;
float  farmLat               = 23.9999f; // Default coordinates (Gazipur, Bangladesh); updated from Firebase
float  farmLon               = 90.4203f;

// Calibrated Virtual Flow Meter & Active Season Profile
float  pumpFlowLpm           = 1.00f;
String activeCropName        = "";
String activeSeasonId        = "";
String activePlantingDate    = "";

bool   currentPumpOn         = false;
bool   currentSafetyCutoff   = false;
bool   currentWeatherHold    = false;
String currentDecisionReason = "Initializing...";

// ================= CLOSED-LOOP DRY-RUN PROTECTION (CAPACITIVE SOIL SENSOR: LIVE + SIM) =================
const unsigned long DRY_RUN_CHECK_MS      = 20000UL; // 20 seconds dry-run cutoff window
const unsigned long DRY_RUN_STABILIZE_MS  = 2000UL;  // 2s delay to ignore pump startup voltage drop
const int           DRY_RUN_MIN_GAIN      = 5;       // Requires at least +5% soil moisture gain
bool                dryRunAlert           = false;
unsigned long       autoPumpStartMs       = 0;
int                 autoPumpStartSoil     = 0;
bool                dryRunBaselineLocked  = false;

// ================= EDGE DAILY WATER METERING (REAL FARM ONLY) =================
String        todayDateKey       = "";
unsigned long todayRunSec        = 0;
unsigned int  todayCycles        = 0;
unsigned int  todayWeatherHolds  = 0;
unsigned int  todayRainCutoffs   = 0;

bool          realRunActive      = false;
unsigned long realRunStartMs     = 0;
bool          waterLogDirty      = false;

double        dailySoilSum       = 0.0;
unsigned long dailySoilCount     = 0;
double        dailyTempSum       = 0.0;
unsigned long dailyTempCount     = 0;
double        dailyHumSum        = 0.0;
unsigned long dailyHumCount      = 0;

// ================= REAL HARDWARE SENSOR READINGS =================
int    hwSoilRaw      = 2500;
int    hwSoilPct      = 50;
int    hwRainRaw      = 4095;
String hwRainStatus   = "Dry";
float  hwLux          = 0.0f;
float  hwHum          = NAN;
float  hwAirTemp      = NAN;
float  hwSoilTemp     = -127.0f;
int    hwForecastProb = 0;
float  hwForecastMm   = 0.0f;

// ================= HIL SIMULATION STATE (FROM FIREBASE) =================
bool   simEnabled       = false;
int    simSoilPct       = 50;
String simRainStatus    = "Dry";
int    simForecastProb  = 0;
float  simForecastMm    = 0.0f;
float  simAirTemp       = 26.0f;
float  simHum           = 65.0f;
float  simSoilTemp      = 22.0f;
float  simLux           = 25000.0f;

// Forward declarations
void pushPumpStatusNow();
void uploadDailyWaterLog(const String& dateKeyOverride = "");

// ================= FORECAST FRESHNESS HELPER =================
bool isWeatherForecastFresh() {
  return (lastWeatherCheckMs > 0) && ((millis() - lastWeatherCheckMs) <= WEATHER_MAX_AGE_MS);
}

// ================= TIME & DATE HELPERS =================
String getCurrentDateKey() {
  time_t nowEpoch = time(nullptr);
  if (nowEpoch < 1700000000) return "";
  struct tm tmNow;
  localtime_r(&nowEpoch, &tmNow);
  char buf[12];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02d",
           tmNow.tm_year + 1900, tmNow.tm_mon + 1, tmNow.tm_mday);
  return String(buf);
}

int computeCropAgeDays(const String& plantDate, const String& currDate) {
  if (plantDate.length() < 10 || currDate.length() < 10) return -1;
  struct tm pTm = {}, cTm = {};
  pTm.tm_year = plantDate.substring(0, 4).toInt() - 1900;
  pTm.tm_mon  = plantDate.substring(5, 7).toInt() - 1;
  pTm.tm_mday = plantDate.substring(8, 10).toInt();

  cTm.tm_year = currDate.substring(0, 4).toInt() - 1900;
  cTm.tm_mon  = currDate.substring(5, 7).toInt() - 1;
  cTm.tm_mday = currDate.substring(8, 10).toInt();

  time_t pEpoch = mktime(&pTm);
  time_t cEpoch = mktime(&cTm);
  if (pEpoch <= 0 || cEpoch <= 0) return -1;
  long diffDays = (long)((cEpoch - pEpoch) / 86400L);
  return (diffDays >= 0) ? (int)(diffDays + 1) : 0;
}

unsigned long getLiveTodayRunSec() {
  if (realRunActive) {
    return todayRunSec + ((millis() - realRunStartMs) / 1000UL);
  }
  return todayRunSec;
}

float getLiveTodayWaterLiters() {
  float liters = (getLiveTodayRunSec() / 60.0f) * pumpFlowLpm;
  return round(liters * 100.0f) / 100.0f;
}

void saveDailyCountersToNvs() {
  prefs.putString("wDate", todayDateKey);
  prefs.putULong("wSec", todayRunSec);
  prefs.putUInt("wCyc", todayCycles);
  prefs.putUInt("wHold", todayWeatherHolds);
  prefs.putUInt("wRain", todayRainCutoffs);
}

void checkDateRollover() {
  String nowDate = getCurrentDateKey();
  if (nowDate.isEmpty()) return;

  if (todayDateKey.isEmpty()) {
    todayDateKey = nowDate;
    saveDailyCountersToNvs();
    return;
  }

  if (nowDate != todayDateKey) {
    if (realRunActive) {
      unsigned long elapsed = (millis() - realRunStartMs) / 1000UL;
      todayRunSec += elapsed;
      realRunStartMs = millis();
    }
    if (todayRunSec > 0 || todayCycles > 0 || dailySoilCount > 0) {
      uploadDailyWaterLog(todayDateKey);
    }

    todayDateKey      = nowDate;
    todayRunSec       = 0;
    todayCycles       = realRunActive ? 1 : 0;
    todayWeatherHolds = 0;
    todayRainCutoffs  = 0;
    dailySoilSum      = 0.0; dailySoilCount = 0;
    dailyTempSum      = 0.0; dailyTempCount = 0;
    dailyHumSum       = 0.0; dailyHumCount  = 0;
    saveDailyCountersToNvs();
    waterLogDirty = true;
  }
}

void updateRealRunTimer(bool shouldCountRealRun) {
  if (shouldCountRealRun && !realRunActive) {
    realRunActive  = true;
    realRunStartMs = millis();
    todayCycles++;
    waterLogDirty  = true;
  } else if (!shouldCountRealRun && realRunActive) {
    unsigned long elapsed = (millis() - realRunStartMs) / 1000UL;
    if (elapsed == 0 && (millis() - realRunStartMs) >= 300UL) elapsed = 1;
    todayRunSec  += elapsed;
    realRunActive = false;
    saveDailyCountersToNvs();
    waterLogDirty = true;
  }
}

void recordEnvironmentalSample() {
  if (simEnabled) return;
  dailySoilSum += hwSoilPct;
  dailySoilCount++;
  if (!isnan(hwAirTemp)) {
    dailyTempSum += hwAirTemp;
    dailyTempCount++;
  }
  if (!isnan(hwHum)) {
    dailyHumSum += hwHum;
    dailyHumCount++;
  }
}

// ================= NATIVE ESP32-S3 RGB LED HELPER =================
void setStatusLed(bool on, uint8_t r = 0, uint8_t g = 50, uint8_t b = 0) {
  uint8_t red   = on ? r : 0;
  uint8_t green = on ? g : 0;
  uint8_t blue  = on ? b : 0;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  rgbLedWrite(STATUS_LED_PIN, red, green, blue);
#else
  neopixelWrite(STATUS_LED_PIN, red, green, blue);
#endif
}

void updateStatusLed() {
  if (portalMode) return;
  if (dryRunAlert) {
    setStatusLed(true, 60, 0, 0);        // Red: Dry-Run / No Water Alert
  } else if (isCalibrating) {
    setStatusLed(true, 0, 45, 55);       // Cyan: Pump Calibration active
  } else if (currentPumpOn) {
    setStatusLed(true, 0, 60, 0);        // Green: Pump ON
  } else if (currentSafetyCutoff || currentWeatherHold) {
    setStatusLed(true, 55, 25, 0);       // Amber: Rain Cutoff / Weather Hold
  } else if (simEnabled) {
    setStatusLed(true, 40, 0, 50);       // Purple: HIL Simulation Standby
  } else {
    setStatusLed(false);                 // Off: Normal Live Standby
  }
}

// ================= WEB PORTAL HELPERS =================
String escapeHtml(const String& input) {
  String out = "";
  out.reserve(input.length() + 16);
  for (size_t i = 0; i < input.length(); i++) {
    char c = input[i];
    if (c == '&')       out += "&amp;";
    else if (c == '<')  out += "&lt;";
    else if (c == '>')  out += "&gt;";
    else if (c == '"')  out += "&quot;";
    else if (c == '\'') out += "&#39;";
    else                out += c;
  }
  return out;
}

void scanWifiNetworks() {
  int n = WiFi.scanNetworks();
  cachedScanOptions = "";
  if (n <= 0) {
    cachedScanOptions = "<option value=''>No Wi-Fi found (type name below)</option>";
  } else {
    cachedScanOptions = "<option value=''>-- Tap to choose Wi-Fi --</option>";
    for (int i = 0; i < n; i++) {
      String ssid = WiFi.SSID(i);
      if (ssid.length() == 0) continue;
      String safeSsid = escapeHtml(ssid);
      String signal = (WiFi.RSSI(i) > -65) ? "Strong" : ((WiFi.RSSI(i) > -80) ? "Good" : "Weak");
      cachedScanOptions += "<option value='" + safeSsid + "'>" + safeSsid + " (" + signal + ")</option>";
    }
  }
  WiFi.scanDelete();
}

void handleRoot() {
  String html = "<!DOCTYPE html><html><head><meta charset='UTF-8'>"
                "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                "<title>AgriVision Wi-Fi Setup</title>"
                "<style>"
                "body{font-family:Arial,sans-serif;background:#eef5f0;margin:0;padding:18px;color:#1f2933;}"
                ".card{max-width:380px;margin:12px auto;background:#fff;padding:22px;border-radius:16px;box-shadow:0 4px 16px rgba(0,0,0,0.08);}"
                "h2{margin:0 0 6px;color:#1b7a3d;font-size:22px;}"
                ".sub{margin:0 0 12px;color:#52606d;font-size:14px;}"
                ".badge{display:inline-block;background:#e5f4ea;color:#1b7a3d;padding:5px 12px;border-radius:20px;font-size:12px;font-weight:bold;margin-bottom:14px;}"
                "label{display:block;font-size:14px;font-weight:bold;margin:14px 0 6px;}"
                "select,input[type=text],input[type=password]{width:100%;box-sizing:border-box;padding:12px;border:1px solid #cbd2d9;border-radius:10px;font-size:15px;background:#fff;}"
                ".check{margin-top:10px;font-size:14px;display:flex;align-items:center;gap:8px;}"
                ".btn{width:100%;margin-top:18px;padding:14px;border:none;border-radius:10px;background:#1b7a3d;color:#fff;font-size:16px;font-weight:bold;cursor:pointer;}"
                ".btn-sec{background:#edf2ee;color:#1b7a3d;margin-top:10px;padding:11px;font-size:14px;}"
                ".tip{font-size:12px;color:#616e7c;margin-top:14px;line-height:1.5;background:#f8faf9;padding:10px;border-radius:8px;}"
                "</style></head><body><div class='card'>"
                "<h2>AgriVision Setup</h2>"
                "<p class='sub'>Connect your smart farm box to Wi-Fi</p>"
                "<div class='badge'>Device: " + DEVICE_ID + "</div>"
                "<form method='POST' action='/save'>"
                "<label>Step 1: Choose Wi-Fi</label>"
                "<select onchange=\"if(this.value) document.getElementById('ssid').value=this.value;\">"
                + cachedScanOptions +
                "</select>"
                "<label>Wi-Fi Name</label>"
                "<input id='ssid' name='ssid' type='text' required placeholder='Select above or type Wi-Fi name'>"
                "<label>Step 2: Wi-Fi Password</label>"
                "<input id='pass' name='pass' type='password' placeholder='Type password (leave blank if none)'>"
                "<label class='check' style='font-weight:normal;'>"
                "<input type='checkbox' onclick=\"var p=document.getElementById('pass');p.type=this.checked?'text':'password';\"> Show Password"
                "</label>"
                "<button class='btn' type='submit'>Connect Now</button>"
                "</form>"
                "<form method='GET' action='/scan'>"
                "<button class='btn btn-sec' type='submit'>Refresh Wi-Fi List</button>"
                "</form>"
                "<div class='tip'>Tip: Use a normal 2.4 GHz router or phone hotspot.</div>"
                "</div></body></html>";

  webServer.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
  webServer.send(200, "text/html", html);
}

void handleScan() {
  scanWifiNetworks();
  webServer.sendHeader("Location", "/", true);
  webServer.send(302, "text/plain", "");
}

void handleSave() {
  String ssid = webServer.arg("ssid");
  String pass = webServer.arg("pass");
  ssid.trim();

  if (ssid.length() == 0) {
    webServer.send(400, "text/html",
      "<html><body style='font-family:Arial,sans-serif;text-align:center;padding:30px;'>"
      "<h3>Please enter a Wi-Fi name.</h3>"
      "<a href='/' style='font-size:16px;color:#1b7a3d;'>Go Back</a></body></html>");
    return;
  }

  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);

  String html = "<!DOCTYPE html><html><head><meta charset='UTF-8'>"
                "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                "<title>Connecting</title></head>"
                "<body style='font-family:Arial,sans-serif;text-align:center;padding:24px;background:#eef5f0;color:#1f2933;'>"
                "<div style='max-width:380px;margin:20px auto;background:#fff;padding:24px;border-radius:16px;box-shadow:0 4px 16px rgba(0,0,0,0.08);'>"
                "<h2 style='color:#1b7a3d;margin-top:0;'>Saved! Connecting...</h2>"
                "<p style='font-size:15px;'>Your device <b>" + DEVICE_ID + "</b> is now connecting to <b>" + escapeHtml(ssid) + "</b>.</p>"
                "<p style='font-size:14px;color:#52606d;'>You can close this page and open the <b>AgriVision App</b>.</p>"
                "</div></body></html>";

  webServer.send(200, "text/html", html);
  setStatusLed(true, 0, 50, 0);
  pendingRestartAt = millis();
}

void handleCaptiveRedirect() {
  webServer.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
  webServer.sendHeader("Pragma", "no-cache");
  webServer.sendHeader("Expires", "-1");
  webServer.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  webServer.send(302, "text/plain", "");
}

void startWebPortal() {
  portalMode = true;
  String apName = "AgriVision-" + DEVICE_ID;

  WiFi.mode(WIFI_AP_STA);
  WiFi.disconnect(false, true);
  delay(100);

  scanWifiNetworks();
  WiFi.softAP(apName.c_str(), DEVICE_PIN.c_str());
  delay(150);

  dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
  dnsServer.start(53, "*", WiFi.softAPIP());

  webServer.on("/", HTTP_GET, handleRoot);
  webServer.on("/scan", HTTP_GET, handleScan);
  webServer.on("/save", HTTP_POST, handleSave);
  webServer.on("/generate_204", HTTP_GET, handleCaptiveRedirect);
  webServer.on("/gen_204", HTTP_GET, handleCaptiveRedirect);
  webServer.on("/hotspot-detect.html", HTTP_GET, handleCaptiveRedirect);
  webServer.on("/library/test/success.html", HTTP_GET, handleCaptiveRedirect);
  webServer.on("/canonical.html", HTTP_GET, handleCaptiveRedirect);
  webServer.on("/success.txt", HTTP_GET, handleCaptiveRedirect);
  webServer.on("/connecttest.txt", HTTP_GET, handleCaptiveRedirect);
  webServer.on("/ncsi.txt", HTTP_GET, handleCaptiveRedirect);
  webServer.on("/redirect", HTTP_GET, handleCaptiveRedirect);
  webServer.on("/fwlink", HTTP_GET, handleCaptiveRedirect);
  webServer.onNotFound(handleCaptiveRedirect);

  webServer.begin();
  Serial.println("Wi-Fi Setup Portal Ready: " + apName);
}

// ================= HARDWARE & SENSOR HELPERS =================
int readAveragedADC(int pin) {
  long total = 0;
  for (int i = 0; i < 6; i++) {
    total += analogRead(pin);
  }
  return (int)(total / 6);
}

void readFastAnalogAndDigitalSensors() {
  hwSoilRaw = readAveragedADC(SOIL_PIN);
  hwSoilPct = constrain(map(hwSoilRaw, SOIL_DRY_ADC, SOIL_WET_ADC, 0, 100), 0, 100);

  hwRainRaw    = readAveragedADC(RAIN_PIN);
  hwRainStatus = (hwRainRaw < 1500) ? "Heavy Rain" : (hwRainRaw < 3000 ? "Light Rain" : "Dry");

  if (bh1750Ready) {
    float lux = lightMeter.readLightLevel();
    if (lux >= 0.0f) hwLux = lux;
  }
}

void readSlowTempHumiditySensors() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  if (!isnan(h)) hwHum = h;
  if (!isnan(t)) hwAirTemp = t;

  float st = ds18b20.getTempCByIndex(0);
  if (st > -50.0f && st < 125.0f && st != 85.0f) {
    hwSoilTemp = st;
  }
  ds18b20.requestTemperatures();
}

void applyRelayOutput(bool turnOn) {
  int pinLevel = RELAY_ACTIVE_LOW ? (turnOn ? LOW : HIGH) : (turnOn ? HIGH : LOW);
  digitalWrite(RELAY_PIN, pinLevel);
}

void clearWifiAndRestartToPortal() {
  updateRealRunTimer(false);
  currentPumpOn = false;
  applyRelayOutput(false);
  rtdbHttp.end();
  rtdbClient.stop();
  prefs.remove("ssid");
  prefs.remove("pass");
  prefs.end();
  delay(250);
  ESP.restart();
}

void checkRuntimeResetButton() {
  if (digitalRead(WIFI_RESET_BTN) == LOW) {
    if (bootBtnHeldSince == 0) {
      bootBtnHeldSince = millis();
    } else if (millis() - bootBtnHeldSince >= 5000UL) {
      clearWifiAndRestartToPortal();
    }
  } else {
    bootBtnHeldSince = 0;
  }
}

void connectSavedWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(savedSsid.c_str(), savedPass.c_str());

  Serial.print("Connecting to Wi-Fi (" + savedSsid + ")");
  for (int i = 0; WiFi.status() != WL_CONNECTED && i < 20; i++) {
    setStatusLed((i % 2 == 0), 0, 0, 40);
    Serial.print(".");
    delay(250);
  }
  setStatusLed(false);

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWi-Fi Connected! IP: " + WiFi.localIP().toString());
    configTime(GMT_OFFSET_SEC, 0, "pool.ntp.org", "time.google.com");
    ntpConfigured = true;
  } else {
    Serial.println("\nWi-Fi connect timed out; retrying in background.");
  }
}

// ================= CLOSED-LOOP CAPACITIVE SOIL DRY-RUN PROTECTION (20s, LIVE + SIM) =================
void evaluatePumpLogic(bool pushImmediatelyOnChange) {
  bool forecastFresh = isWeatherForecastFresh();
  if (!forecastFresh && lastWeatherCheckMs > 0) {
    // Expire stale forecast after 12h offline so pump is never stuck on Weather Hold
    hwForecastProb     = 0;
    hwForecastMm       = 0.0f;
    lastWeatherCheckMs = 0;
    weatherNeedRefresh = true;
  }

  int   liveForecastProb = demoRainAlert ? 85   : (forecastFresh ? hwForecastProb : 0);
  float liveForecastMm   = demoRainAlert ? 6.5f : (forecastFresh ? hwForecastMm   : 0.0f);

  int    effSoilPct      = simEnabled ? simSoilPct      : hwSoilPct;
  String effRainStatus   = simEnabled ? simRainStatus   : hwRainStatus;
  int    effForecastProb = simEnabled ? simForecastProb : liveForecastProb;
  float  effForecastMm   = simEnabled ? simForecastMm   : liveForecastMm;

  bool   prevDryRun      = dryRunAlert;
  bool   nextPumpOn      = currentPumpOn;
  bool   nextSafety      = false;
  bool   nextWeatherHold = false;
  String nextReason      = "";

  if (isCalibrating) {
    dryRunAlert          = false;
    autoPumpStartMs      = 0;
    dryRunBaselineLocked = false;
    nextPumpOn           = manualPumpCmd;
    nextSafety           = false;
    nextWeatherHold      = false;
    nextReason           = nextPumpOn ? "Calibration Run Active" : "Calibration Ready";
  } else if (currentMode == "manual") {
    dryRunAlert          = false; // Manual mode resets Dry-Run alert
    autoPumpStartMs      = 0;
    dryRunBaselineLocked = false;
    nextPumpOn           = manualPumpCmd;
    nextSafety           = false;
    nextWeatherHold      = false;
    nextReason           = nextPumpOn ? "Manual ON (User Override)" : "Manual OFF (Standby)";
  } else {
    bool isRaining = (effRainStatus != "Dry");
    bool rainForecastHold = smartWeatherEnabled &&
                            (demoRainAlert ||
                             (effForecastProb >= RAIN_PROB_HOLD_THRESHOLD) ||
                             (effForecastMm >= RAIN_MM_HOLD_THRESHOLD));

    if (dryRunAlert) {
      nextPumpOn           = false;
      nextSafety           = true;
      nextWeatherHold      = false;
      autoPumpStartMs      = 0;
      dryRunBaselineLocked = false;
      nextReason           = "Dry-Run Cutoff: No Water Detected!";
    } else if (isRaining) {
      nextPumpOn           = false;
      nextSafety           = true;
      nextWeatherHold      = false;
      autoPumpStartMs      = 0;
      dryRunBaselineLocked = false;
      nextReason           = "Auto Cutoff: " + effRainStatus + " Detected";
      if (!simEnabled && !currentSafetyCutoff) {
        todayRainCutoffs++;
        saveDailyCountersToNvs();
        waterLogDirty = true;
      }
    } else if (rainForecastHold) {
      nextPumpOn           = false;
      nextSafety           = false;
      nextWeatherHold      = true;
      autoPumpStartMs      = 0;
      dryRunBaselineLocked = false;
      nextReason           = "Weather Hold: Rain Forecast (" + String(effForecastProb) + "%)";
      if (!simEnabled && !currentWeatherHold && effSoilPct < soilThreshold) {
        todayWeatherHolds++;
        saveDailyCountersToNvs();
        waterLogDirty = true;
      }
    } else {
      nextSafety      = false;
      nextWeatherHold = false;
      if (!currentPumpOn && effSoilPct < soilThreshold) {
        nextPumpOn           = true;
        autoPumpStartMs      = millis();
        autoPumpStartSoil    = effSoilPct;
        dryRunBaselineLocked = false; // Lock baseline after 2s once voltage stabilizes
        nextReason           = "Auto ON: Soil Dry (" + String(effSoilPct) + "% < " + String(soilThreshold) + "%)";
      } else if (currentPumpOn && effSoilPct >= (soilThreshold + SOIL_HYSTERESIS)) {
        nextPumpOn           = false;
        autoPumpStartMs      = 0;
        dryRunBaselineLocked = false;
        nextReason           = "Auto OFF: Soil Optimal (" + String(effSoilPct) + "%)";
      } else {
        nextPumpOn = currentPumpOn;
        if (nextPumpOn) {
          if (autoPumpStartMs == 0) {
            autoPumpStartMs      = millis();
            autoPumpStartSoil    = effSoilPct;
            dryRunBaselineLocked = false;
          }
          // Lock baseline 2 seconds after pump starts to ignore initial voltage drop
          if (!dryRunBaselineLocked && (millis() - autoPumpStartMs >= DRY_RUN_STABILIZE_MS)) {
            autoPumpStartSoil    = effSoilPct;
            dryRunBaselineLocked = true;
          }
          // Rolling window: if moisture gained >= +5%, advance baseline to keep monitoring mid-run dry-out
          if (dryRunBaselineLocked && (effSoilPct - autoPumpStartSoil >= DRY_RUN_MIN_GAIN)) {
            autoPumpStartSoil = effSoilPct;
            autoPumpStartMs   = millis();
          }
          // Works in BOTH Live & HIL Simulation mode
          if (dryRunBaselineLocked && (millis() - autoPumpStartMs >= DRY_RUN_CHECK_MS) &&
              (effSoilPct - autoPumpStartSoil < DRY_RUN_MIN_GAIN)) {
            dryRunAlert          = true;
            nextPumpOn           = false;
            nextSafety           = true;
            autoPumpStartMs      = 0;
            dryRunBaselineLocked = false;
            nextReason           = "Dry-Run Cutoff: No Water Detected!";
          } else {
            nextReason = "Auto ON: Watering to " + String(soilThreshold + SOIL_HYSTERESIS) + "%";
          }
        } else {
          autoPumpStartMs      = 0;
          dryRunBaselineLocked = false;
          nextReason           = "Auto Standby: Soil OK (" + String(effSoilPct) + "%)";
        }
      }
    }
  }

  bool stateChanged = (nextPumpOn != currentPumpOn) ||
                      (nextSafety != currentSafetyCutoff) ||
                      (nextWeatherHold != currentWeatherHold) ||
                      (dryRunAlert != prevDryRun) ||
                      (nextReason != currentDecisionReason);

  currentPumpOn         = nextPumpOn;
  currentSafetyCutoff   = nextSafety;
  currentWeatherHold    = nextWeatherHold;
  currentDecisionReason = nextReason;

  applyRelayOutput(currentPumpOn);

  bool countAsRealWatering = currentPumpOn && !simEnabled && !isCalibrating;
  updateRealRunTimer(countAsRealWatering);

  updateStatusLed();

  if (stateChanged) {
    Serial.printf("[%s][%s] RELAY GPIO %d -> %s | Soil:%d%% | DryRun:%s | %s\n",
                  DEVICE_ID.c_str(),
                  isCalibrating ? "CALIB" : (simEnabled ? "HIL-SIM" : "LIVE"),
                  RELAY_PIN,
                  currentPumpOn ? "ON" : "OFF",
                  effSoilPct,
                  dryRunAlert ? "ALERT" : "OK",
                  currentDecisionReason.c_str());
    if (pushImmediatelyOnChange) {
      pushPumpStatusNow();
      if (waterLogDirty && !realRunActive) {
        uploadDailyWaterLog();
      }
    }
  }
}

// ================= NETWORK & FIREBASE =================
void fetchWeatherForecast() {
  if (WiFi.status() != WL_CONNECTED || simEnabled) return;

  WiFiClientSecure weatherClient;
  weatherClient.setInsecure();
  HTTPClient http;
  http.setReuse(false);
  http.setTimeout(3500);

  String url = "https://api.open-meteo.com/v1/forecast?latitude=" + String(farmLat, 4) +
               "&longitude=" + String(farmLon, 4) +
               "&hourly=precipitation_probability,precipitation&forecast_hours=12&timezone=auto";

  if (http.begin(weatherClient, url)) {
    if (http.GET() == HTTP_CODE_OK) {
      JsonDocument doc;
      if (!deserializeJson(doc, http.getString())) {
        int maxProb = 0;
        float totalMm = 0.0f;
        for (JsonVariant v : doc["hourly"]["precipitation_probability"].as<JsonArray>()) {
          if (v.as<int>() > maxProb) maxProb = v.as<int>();
        }
        for (JsonVariant v : doc["hourly"]["precipitation"].as<JsonArray>()) {
          totalMm += v.as<float>();
        }
        hwForecastProb     = maxProb;
        hwForecastMm       = round(totalMm * 10.0f) / 10.0f;
        lastWeatherCheckMs = millis();
        weatherNeedRefresh = false;
      }
    }
    http.end();
  }
}

bool refreshDeviceToken() {
  if (WiFi.status() != WL_CONNECTED) return false;

  WiFiClientSecure authClient;
  authClient.setInsecure();
  HTTPClient http;
  http.setReuse(false);
  http.setTimeout(3000);

  JsonDocument req;
  req["email"] = DEVICE_EMAIL;
  req["password"] = DEVICE_PASS;
  req["returnSecureToken"] = true;
  String body;
  serializeJson(req, body);

  if (http.begin(authClient, "https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=" + FIREBASE_API_KEY)) {
    http.addHeader("Content-Type", "application/json");
    if (http.POST(body) == HTTP_CODE_OK) {
      JsonDocument res;
      if (!deserializeJson(res, http.getString()) && !res["idToken"].isNull()) {
        idToken = res["idToken"].as<String>();
        tokenFetchedAt = millis();
        http.end();
        return true;
      }
    }
    http.end();
  }
  return false;
}

void pushPumpStatusNow() {
  if (WiFi.status() != WL_CONNECTED || idToken.isEmpty()) return;

  bool  forecastFresh    = isWeatherForecastFresh();
  int   liveForecastProb = demoRainAlert ? 85   : (forecastFresh ? hwForecastProb : 0);
  float liveForecastMm   = demoRainAlert ? 6.5f : (forecastFresh ? hwForecastMm   : 0.0f);

  JsonDocument doc;
  doc["pumpState"]         = currentPumpOn;
  doc["safetyCutoff"]      = currentSafetyCutoff;
  doc["dryRunAlert"]       = dryRunAlert;
  doc["weatherHoldActive"] = currentWeatherHold;
  doc["simActive"]         = simEnabled;
  doc["decisionReason"]    = currentDecisionReason;
  doc["forecastRainProb"]  = simEnabled ? simForecastProb : liveForecastProb;
  doc["forecastRainMm"]    = simEnabled ? simForecastMm   : liveForecastMm;
  doc["todayDate"]         = todayDateKey;
  doc["todayRunSec"]       = getLiveTodayRunSec();
  doc["todayCycles"]       = todayCycles;
  doc["todayWaterLiters"]  = getLiveTodayWaterLiters();
  doc["pumpFlowLpm"]       = round(pumpFlowLpm * 100.0f) / 100.0f;
  doc["lastSeen"][".sv"]   = "timestamp";

  String body;
  serializeJson(doc, body);

  String url = FIREBASE_DB_URL + "/devices/" + DEVICE_ID + "/status.json?auth=" + idToken;
  if (rtdbHttp.begin(rtdbClient, url)) {
    rtdbHttp.addHeader("Content-Type", "application/json");
    int code = rtdbHttp.PATCH(body);
    if (code > 0) rtdbHttp.getString();
    rtdbHttp.end();
    if (code == 401) idToken = "";
    else if (code <= 0) rtdbClient.stop();
  }
}

void uploadDailyWaterLog(const String& dateKeyOverride) {
  if (WiFi.status() != WL_CONNECTED || idToken.isEmpty()) return;

  String targetDate = dateKeyOverride.length() ? dateKeyOverride : todayDateKey;
  if (targetDate.isEmpty()) targetDate = getCurrentDateKey();
  if (targetDate.isEmpty()) return;

  unsigned long secToLog = dateKeyOverride.length() ? todayRunSec : getLiveTodayRunSec();
  float litersToLog = round(((secToLog / 60.0f) * pumpFlowLpm) * 100.0f) / 100.0f;

  JsonDocument doc;
  doc["date"]             = targetDate;
  doc["seasonId"]         = activeSeasonId;
  doc["cropName"]         = activeCropName;
  int ageDays = computeCropAgeDays(activePlantingDate, targetDate);
  if (ageDays >= 0) doc["cropAgeDays"] = ageDays;

  doc["runtimeSec"]       = secToLog;
  doc["cycles"]           = todayCycles;
  doc["flowRateLpm"]      = round(pumpFlowLpm * 100.0f) / 100.0f;
  doc["waterLiters"]      = litersToLog;
  doc["weatherHoldCount"] = todayWeatherHolds;
  doc["rainCutoffCount"]  = todayRainCutoffs;

  if (dailySoilCount > 0) doc["avgSoilMoisture"] = round((dailySoilSum / dailySoilCount) * 10.0) / 10.0;
  if (dailyTempCount > 0) doc["avgAirTemp"]      = round((dailyTempSum / dailyTempCount) * 10.0) / 10.0;
  if (dailyHumCount > 0)  doc["avgHumidity"]     = round((dailyHumSum / dailyHumCount) * 10.0) / 10.0;
  doc["updatedAt"][".sv"] = "timestamp";

  String body;
  serializeJson(doc, body);

  String url = FIREBASE_DB_URL + "/devices/" + DEVICE_ID + "/waterLogs/" + targetDate + ".json?auth=" + idToken;
  if (rtdbHttp.begin(rtdbClient, url)) {
    rtdbHttp.addHeader("Content-Type", "application/json");
    int code = rtdbHttp.PATCH(body);
    if (code > 0) rtdbHttp.getString();
    rtdbHttp.end();
    if (code == HTTP_CODE_OK) {
      waterLogDirty = false;
      lastWaterLogPushMs = millis();
    } else if (code == 401) {
      idToken = "";
    } else if (code <= 0) {
      rtdbClient.stop();
    }
  }
}

void fetchControlFromFirebase(bool evaluateImmediately) {
  if (WiFi.status() != WL_CONNECTED || idToken.isEmpty()) return;

  String url = FIREBASE_DB_URL + "/devices/" + DEVICE_ID + "/control.json?auth=" + idToken;
  if (rtdbHttp.begin(rtdbClient, url)) {
    int code = rtdbHttp.GET();
    if (code == HTTP_CODE_OK) {
      JsonDocument ctrl;
      if (!deserializeJson(ctrl, rtdbHttp.getString())) {
        if (!ctrl["wifiResetNonce"].isNull()) {
          uint64_t nonce = ctrl["wifiResetNonce"].as<uint64_t>();
          if (!hasResetNonce) {
            lastResetNonce = nonce;
            prefs.putULong64("rstNonce", nonce);
            hasResetNonce = true;
          } else if (nonce > lastResetNonce) {
            lastResetNonce = nonce;
            prefs.putULong64("rstNonce", nonce);
            rtdbHttp.end();
            clearWifiAndRestartToPortal();
          }
        }

        if (!ctrl["mode"].isNull()) {
          currentMode = ctrl["mode"].as<String>();
          currentMode.toLowerCase();
        }
        if (!ctrl["pumpCommand"].isNull())         manualPumpCmd       = ctrl["pumpCommand"].as<bool>();
        if (!ctrl["soilThreshold"].isNull())       soilThreshold       = constrain(ctrl["soilThreshold"].as<int>(), 15, 80);
        if (!ctrl["smartWeatherEnabled"].isNull()) smartWeatherEnabled = ctrl["smartWeatherEnabled"].as<bool>();
        if (!ctrl["demoRainAlert"].isNull())       demoRainAlert       = ctrl["demoRainAlert"].as<bool>();
        isCalibrating = !ctrl["calibrating"].isNull() ? ctrl["calibrating"].as<bool>() : false;

        if (!ctrl["pumpFlowLpm"].isNull()) {
          float newFlow = constrain(ctrl["pumpFlowLpm"].as<float>(), 0.05f, 50.0f);
          if (fabs(newFlow - pumpFlowLpm) > 0.005f) {
            pumpFlowLpm = newFlow;
            prefs.putFloat("flowLpm", pumpFlowLpm);
            waterLogDirty = true;
            forceTelemetryNow = true;
          }
        }
        if (!ctrl["cropName"].isNull())     activeCropName     = ctrl["cropName"].as<String>();
        if (!ctrl["seasonId"].isNull())     activeSeasonId     = ctrl["seasonId"].as<String>();
        if (!ctrl["plantingDate"].isNull()) activePlantingDate = ctrl["plantingDate"].as<String>();

        if (!ctrl["lat"].isNull() && !ctrl["lon"].isNull()) {
          float nLat = ctrl["lat"].as<float>();
          float nLon = ctrl["lon"].as<float>();
          if (fabs(nLat) > 0.01f && (fabs(nLat - farmLat) > 0.01f || fabs(nLon - farmLon) > 0.01f)) {
            farmLat = nLat;
            farmLon = nLon;
            weatherNeedRefresh = true;
          }
        }

        bool   prevSimEnabled   = simEnabled;
        int    prevSimSoil      = simSoilPct;
        String prevSimRain      = simRainStatus;
        int    prevSimProb      = simForecastProb;
        float  prevSimMm        = simForecastMm;
        float  prevSimAirTemp   = simAirTemp;
        float  prevSimHum       = simHum;
        float  prevSimSoilTemp  = simSoilTemp;
        float  prevSimLux       = simLux;

        if (ctrl["sim"].is<JsonObject>()) {
          JsonObject sim = ctrl["sim"].as<JsonObject>();
          simEnabled = !sim["enabled"].isNull() ? sim["enabled"].as<bool>() : false;
          if (!sim["soilMoisture"].isNull())     simSoilPct      = constrain(sim["soilMoisture"].as<int>(), 0, 100);
          if (!sim["rainStatus"].isNull())       simRainStatus   = sim["rainStatus"].as<String>();
          if (!sim["forecastRainProb"].isNull()) simForecastProb = constrain(sim["forecastRainProb"].as<int>(), 0, 100);
          if (!sim["forecastRainMm"].isNull())   simForecastMm   = constrain(sim["forecastRainMm"].as<float>(), 0.0f, 100.0f);
          if (!sim["airTemp"].isNull())          simAirTemp      = sim["airTemp"].as<float>();
          if (!sim["humidity"].isNull())         simHum          = constrain(sim["humidity"].as<float>(), 0.0f, 100.0f);
          if (!sim["soilTemp"].isNull())         simSoilTemp     = sim["soilTemp"].as<float>();
          if (!sim["lightLux"].isNull())         simLux          = constrain(sim["lightLux"].as<float>(), 0.0f, 120000.0f);
        } else {
          simEnabled = false;
        }

        bool simChanged = (simEnabled != prevSimEnabled) ||
                          (simEnabled && (simSoilPct != prevSimSoil ||
                                          simRainStatus != prevSimRain ||
                                          simForecastProb != prevSimProb ||
                                          fabs(simForecastMm - prevSimMm) > 0.05f ||
                                          fabs(simAirTemp - prevSimAirTemp) > 0.05f ||
                                          fabs(simHum - prevSimHum) > 0.05f ||
                                          fabs(simSoilTemp - prevSimSoilTemp) > 0.05f ||
                                          fabs(simLux - prevSimLux) > 1.0f));
        if (simChanged) {
          forceTelemetryNow = true;
          updateStatusLed();
        }

        if (prefs.getInt("thresh", 35) != soilThreshold) {
          prefs.putInt("thresh", soilThreshold);
        }
      }
      rtdbHttp.end();

      if (evaluateImmediately) {
        evaluatePumpLogic(true);
      }
      return;
    } else if (code > 0) {
      rtdbHttp.getString();
    }

    rtdbHttp.end();
    if (code == 401) idToken = "";
    else if (code <= 0) rtdbClient.stop();
  }
}

void uploadTelemetry() {
  if (WiFi.status() != WL_CONNECTED || idToken.isEmpty()) return;

  bool  forecastFresh    = isWeatherForecastFresh();
  int   liveForecastProb = demoRainAlert ? 85   : (forecastFresh ? hwForecastProb : 0);
  float liveForecastMm   = demoRainAlert ? 6.5f : (forecastFresh ? hwForecastMm   : 0.0f);

  int    outSoilPct      = simEnabled ? simSoilPct : hwSoilPct;
  int    outSoilRaw      = simEnabled ? map(simSoilPct, 0, 100, SOIL_DRY_ADC, SOIL_WET_ADC) : hwSoilRaw;
  String outRainStatus   = simEnabled ? simRainStatus : hwRainStatus;
  int    outRainRaw      = simEnabled ? (simRainStatus == "Heavy Rain" ? 800 : (simRainStatus == "Light Rain" ? 2200 : 4095)) : hwRainRaw;
  float  outLux          = simEnabled ? simLux : hwLux;
  float  outAirTemp      = simEnabled ? simAirTemp : hwAirTemp;
  float  outHum          = simEnabled ? simHum : hwHum;
  float  outSoilTemp     = simEnabled ? simSoilTemp : hwSoilTemp;
  int    outForecastProb = simEnabled ? simForecastProb : liveForecastProb;
  float  outForecastMm   = simEnabled ? simForecastMm   : liveForecastMm;

  JsonDocument doc;
  JsonObject s = doc["sensors"].to<JsonObject>();
  s["soilMoisture"] = outSoilPct;
  s["soilRaw"]      = outSoilRaw;
  s["rainStatus"]   = outRainStatus;
  s["rainRaw"]      = outRainRaw;
  s["lightLux"]     = round(outLux * 10.0f) / 10.0f;
  if (!isnan(outAirTemp))                           s["airTemp"]  = round(outAirTemp * 10.0f) / 10.0f;
  if (!isnan(outHum))                               s["humidity"] = round(outHum * 10.0f) / 10.0f;
  if (outSoilTemp > -50.0f && outSoilTemp < 125.0f) s["soilTemp"] = round(outSoilTemp * 10.0f) / 10.0f;

  JsonObject st = doc["status"].to<JsonObject>();
  st["pumpState"]         = currentPumpOn;
  st["wifiRssi"]          = WiFi.RSSI();
  st["safetyCutoff"]      = currentSafetyCutoff;
  st["dryRunAlert"]       = dryRunAlert;
  st["weatherHoldActive"] = currentWeatherHold;
  st["simActive"]         = simEnabled;
  st["decisionReason"]    = currentDecisionReason;
  st["forecastRainProb"]  = outForecastProb;
  st["forecastRainMm"]    = round(outForecastMm * 10.0f) / 10.0f;
  st["todayDate"]         = todayDateKey;
  st["todayRunSec"]       = getLiveTodayRunSec();
  st["todayCycles"]       = todayCycles;
  st["todayWaterLiters"]  = getLiveTodayWaterLiters();
  st["pumpFlowLpm"]       = round(pumpFlowLpm * 100.0f) / 100.0f;
  st["lastSeen"][".sv"]   = "timestamp";

  String body;
  serializeJson(doc, body);

  String url = FIREBASE_DB_URL + "/devices/" + DEVICE_ID + ".json?auth=" + idToken;
  if (rtdbHttp.begin(rtdbClient, url)) {
    rtdbHttp.addHeader("Content-Type", "application/json");
    int code = rtdbHttp.PATCH(body);
    if (code > 0) rtdbHttp.getString();
    rtdbHttp.end();
    if (code == 401) idToken = "";
    else if (code <= 0) rtdbClient.stop();

    Serial.printf("[%s][%s] HTTP:%d | Soil:%d%% (Raw:%d) | Pump:%s | DryRun:%s | Today:%lus (%.2fL)\n",
                  DEVICE_ID.c_str(),
                  isCalibrating ? "CALIB" : (simEnabled ? "HIL-SIM" : "LIVE"),
                  code,
                  outSoilPct,
                  outSoilRaw,
                  currentPumpOn ? "ON" : "OFF",
                  dryRunAlert ? "ALERT" : "OK",
                  getLiveTodayRunSec(),
                  getLiveTodayWaterLiters());
  }
}

// ================= SETUP & LOOP =================
void setup() {
  applyRelayOutput(false);
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(WIFI_RESET_BTN, INPUT_PULLUP);
  setStatusLed(false);

  Serial.begin(115200);
  delay(400);
  prefs.begin("agrivision", false);

  if (digitalRead(WIFI_RESET_BTN) == LOW) {
    delay(2000);
    if (digitalRead(WIFI_RESET_BTN) == LOW) {
      prefs.remove("ssid");
      prefs.remove("pass");
      Serial.println("Boot reset triggered: Wi-Fi credentials cleared.");
    }
  }

  savedSsid         = prefs.getString("ssid", "");
  savedPass         = prefs.getString("pass", "");
  soilThreshold     = prefs.getInt("thresh", 35);
  pumpFlowLpm       = prefs.getFloat("flowLpm", 1.00f);
  todayDateKey      = prefs.getString("wDate", "");
  todayRunSec       = prefs.getULong("wSec", 0);
  todayCycles       = prefs.getUInt("wCyc", 0);
  todayWeatherHolds = prefs.getUInt("wHold", 0);
  todayRainCutoffs  = prefs.getUInt("wRain", 0);
  hasResetNonce     = prefs.isKey("rstNonce");
  lastResetNonce    = hasResetNonce ? prefs.getULong64("rstNonce", 0) : 0;

  if (savedSsid.length() == 0) {
    startWebPortal();
    return;
  }

  rtdbClient.setInsecure();
  rtdbHttp.setReuse(true);
  rtdbHttp.setTimeout(1800);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  Wire.begin(SDA_PIN, SCL_PIN);
  dht.begin();
  ds18b20.begin();
  ds18b20.setResolution(10);
  ds18b20.setWaitForConversion(false);
  ds18b20.requestTemperatures();
  bh1750Ready = lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);

  readFastAnalogAndDigitalSensors();
  connectSavedWiFi();
  refreshDeviceToken();
}

void loop() {
  if (portalMode) {
    dnsServer.processNextRequest();
    webServer.handleClient();

    if (pendingRestartAt > 0) {
      if (millis() - pendingRestartAt >= 1000UL) {
        prefs.end();
        ESP.restart();
      }
      return;
    }

    if (millis() - lastBlinkTime >= 500UL) {
      lastBlinkTime = millis();
      blinkState = !blinkState;
      setStatusLed(blinkState, 0, 0, 50);
    }
    delay(5);
    return;
  }

  checkRuntimeResetButton();
  unsigned long now = millis();
  bool wifiConnected = (WiFi.status() == WL_CONNECTED);

  if (!wifiConnected) {
    rtdbClient.stop();
    if (now - lastWiFiRetry >= WIFI_RETRY_MS) {
      lastWiFiRetry = now;
      WiFi.begin(savedSsid.c_str(), savedPass.c_str());
    }
    if (!firstBootSync && (now - lastControlMs >= CONTROL_INTERVAL_MS)) {
      lastControlMs = now;
      readFastAnalogAndDigitalSensors();
      evaluatePumpLogic(false);
    }
  } else {
    if (!ntpConfigured) {
      configTime(GMT_OFFSET_SEC, 0, "pool.ntp.org", "time.google.com");
      ntpConfigured = true;
    }
    checkDateRollover();

    if (idToken.isEmpty() || (now - tokenFetchedAt > TOKEN_REFRESH_MS)) {
      refreshDeviceToken();
    }

    if (!firstBootSync && (now - lastControlMs >= CONTROL_INTERVAL_MS)) {
      lastControlMs = now;
      if (!simEnabled) {
        readFastAnalogAndDigitalSensors();
      }
      fetchControlFromFirebase(true);
    }
  }

  if (firstBootSync || forceTelemetryNow || (now - lastTelemetryMs >= TELEMETRY_INTERVAL_MS)) {
    forceTelemetryNow = false;
    lastTelemetryMs = now;

    if (!simEnabled) {
      readFastAnalogAndDigitalSensors();
      readSlowTempHumiditySensors();
      recordEnvironmentalSample();
    }

    if (wifiConnected) {
      if (firstBootSync) {
        fetchControlFromFirebase(false);
      }

      if (!simEnabled && (weatherNeedRefresh || lastWeatherCheckMs == 0 || (now - lastWeatherCheckMs >= WEATHER_INTERVAL_MS))) {
        fetchWeatherForecast();
      }

      evaluatePumpLogic(false);
      firstBootSync = false;
      uploadTelemetry();

      unsigned long logInterval = realRunActive ? WATERLOG_RUNNING_MS : WATERLOG_IDLE_MS;
      if (waterLogDirty || (now - lastWaterLogPushMs >= logInterval)) {
        if (todayRunSec > 0 || realRunActive || todayCycles > 0 || todayWeatherHolds > 0 || todayRainCutoffs > 0) {
          uploadDailyWaterLog();
        }
      }
    } else {
      firstBootSync = false;
      evaluatePumpLogic(false);
    }
  }

  delay(5);
}
