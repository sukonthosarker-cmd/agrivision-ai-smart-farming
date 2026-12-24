# Appendix B.2 — Repository Links and Access

The source code, microcontroller firmware, hardware schematics, cloud configuration templates, and live web deployment developed for this thesis are archived in the public repositories listed below. To preserve account and device security, live API keys, Wi-Fi credentials, pairing PINs, and private database secrets are excluded from public version control and replaced by template configuration files (`web-app/.env.example` and `firmware/secrets_example.h`). The thesis submission snapshot corresponds to release tag `v1.0-thesis`.

| Artifact | Platform | Link / Identifier | Access Type & Notes |
| :--- | :--- | :--- | :--- |
| **Complete Thesis & Portfolio Repository** | GitHub | `https://github.com/sukonthosarker-cmd/agrivision-ai-smart-farming` | Public (`main` branch; release tag `v1.0-thesis`). |
| **Microcontroller Firmware (`AGRI-1001` & `AGRI-1002`)** | GitHub | `https://github.com/sukonthosarker-cmd/agrivision-ai-smart-farming/tree/main/firmware` | Public. Sanitized ESP32 and ESP32-S3 Arduino sketches with `secrets_example.h`. |
| **Hardware Schematics & Pin Maps** | GitHub | `https://github.com/sukonthosarker-cmd/agrivision-ai-smart-farming/tree/main/schematics` | Public. EasyEDA vector schematics (`.svg`), dual-kit pin maps, and BOM. |
| **Firebase Rules & Schema Templates** | GitHub | `https://github.com/sukonthosarker-cmd/agrivision-ai-smart-farming/tree/main/firebase` | Public. Sanitized RTDB schema and RTDB/Firestore security rule templates. |
| **Web Application Configuration Template** | GitHub | `https://github.com/sukonthosarker-cmd/agrivision-ai-smart-farming/tree/main/web-app` | Public. Environment template (`.env.example`) and deployment documentation. |
| **Live Web Application (PWA)** | Vercel | `https://agrivisionai-project.vercel.app` | Public web access (mobile and desktop browsers) for live evaluation. |
