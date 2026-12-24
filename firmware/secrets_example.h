#ifndef SECRETS_H
#define SECRETS_H

// ============================================================
// AgriVision AI Firmware - Local Credentials Template
// ============================================================
// 1. Copy this file to `secrets.h` inside either:
//      firmware/AGRI_1001_ESP32/secrets.h
//      firmware/AGRI_1002_ESP32_S3/secrets.h
// 2. Replace placeholders below with your own local credentials.
// 3. NEVER commit `secrets.h` (blocked automatically by .gitignore).

#define WIFI_SSID           "YOUR_WIFI_SSID"
#define WIFI_PASSWORD       "YOUR_WIFI_PASSWORD"

// Firebase Realtime Database URL (no trailing slash)
#define FIREBASE_RTDB_URL   "https://your-project-id-default-rtdb.region.firebasedatabase.app"
#define FIREBASE_AUTH_TOKEN "YOUR_FIREBASE_DATABASE_SECRET_OR_TOKEN"

// Device Kit Identity ("AGRI-1001" for ESP32 or "AGRI-1002" for ESP32-S3)
#define DEVICE_KIT_ID       "AGRI-1002"
#define DEVICE_PAIRING_PIN  "0000"

#endif
