# Microcontroller Firmware (`AGRI-1001` & `AGRI-1002`)

## Included Sanitized Sketches
- `AGRI_1001_ESP32/AGRI_1001_ESP32.ino` — ESP32 Dev Module (`GPIO 34, 35, 4, 27, 21, 22, 26`)
- `AGRI_1002_ESP32_S3/AGRI_1002_ESP32_S3.ino` — ESP32-S3-N16R8 (`GPIO 4, 5, 6, 7, 8, 9, 16`)
- `secrets_example.h` — Credential template (copy to `secrets.h` locally; ignored by Git)

## Arduino IDE Setup
1. **Board Package:** Install `esp32` by Espressif Systems via Boards Manager.
2. **Board Selection:** `ESP32 Dev Module` (`AGRI-1001`) or `ESP32S3 Dev Module` (`AGRI-1002`).
3. **Required Libraries:**
   - `DHT sensor library` by Adafruit (with `Adafruit Unified Sensor`)
   - `OneWire` by Paul Stoffregen
   - `DallasTemperature` by Miles Burton
   - `BH1750` by Christopher Laws
   - `ArduinoJson` by Benoit Blanchon (v7+)
