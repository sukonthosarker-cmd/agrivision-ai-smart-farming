# Firebase Configuration Templates (RTDB & Firestore)

These sanitized templates document the real-time telemetry tree and security rule patterns used by **AgriVision AI** without exposing live credentials or production user records.

1. Import `rtdb_schema_template.json` into a clean Firebase Realtime Database and replace default `pairingPin` values.
2. Apply `database.rules.example.json` under **Realtime Database -> Rules**.
3. Apply `firestore.rules.example` under **Cloud Firestore -> Rules**.
