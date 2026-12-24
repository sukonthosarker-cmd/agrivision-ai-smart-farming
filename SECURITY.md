# Security & Secret Hygiene Policy

To protect user accounts, field hardware, and cloud API quotas, **no live credentials, private Firebase project identifiers, or production user records are stored in this public repository**.

## Excluded Secrets (Kept Local or Managed via Vercel / Firebase Console)

| Secret Category | Excluded Files / Values | Safe Replacement in Repository |
| :--- | :--- | :--- |
| **AI Advisory API** | Live Gemini API key in `.env` / `.env.local` | `web-app/.env.example` |
| **Wi-Fi & Device Auth** | Local Wi-Fi SSID, Wi-Fi password, real pairing PINs (`secrets.h`) | `firmware/secrets_example.h` |
| **Firebase Credentials** | Database Secret / Auth Token, `serviceAccountKey.json`, live project IDs | `firebase/rtdb_schema_template.json`, `firebase/database.rules.example.json`, `firebase/firestore.rules.example` |
| **User & Field Data** | Real farmer/buyer UIDs, phone numbers, trade chats, production DB dumps | Sanitized schema templates only |

## Local & Cloud Configuration Workflow
1. **Web Application (Local):** Copy `web-app/.env.example` to `web-app/.env.local` and supply your own Firebase Web configuration and Gemini API key.
2. **Web Application (Vercel):** Configure the keys listed in `web-app/.env.example` under **Project Settings -> Environment Variables**.
3. **Microcontroller Firmware:** Copy `firmware/secrets_example.h` to `secrets.h` inside the target sketch directory (`AGRI_1001_ESP32/` or `AGRI_1002_ESP32_S3/`). `.gitignore` prevents `secrets.h` from ever being committed.
