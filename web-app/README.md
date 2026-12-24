# AgriVision AI Bilingual Web Application (PWA)

- **Live Production Deployment:** [https://agrivisionai-project.vercel.app](https://agrivisionai-project.vercel.app)
- **Hosting Platform:** Vercel (Progressive Web Application — installable on Android, iOS, and desktop browsers)
- **Backend Services:** Firebase Authentication, Firebase Realtime Database (live telemetry), Cloud Firestore (farmer/buyer listings, bids, Smart Tally Khata ledger)
- **External APIs:** Open-Meteo (12-hour rain forecast), OpenStreetMap Nominatim (manual privacy-first location lookup), Gemini API (AI-assisted crop advisory)

## Environment Configuration
All runtime secrets are injected through environment variables defined in `.env.example` (never committed in source control). To deploy your own instance on Vercel, add the keys from `.env.example` under **Project Settings -> Environment Variables**.
