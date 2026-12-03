# VitalFlow IITB

Bedside IV monitor (ESP32-S3: load cell, MAX30102, TFT, speaker) plus a ward dashboard, built for the IITB-Honeywell Sustainability Hackathon Grand Finale, 8-9 Dec 2026.

## Layout
- `firmware/vitalflow_v4/` bedside unit firmware (TFT menu, NVS settings, offline log, local web page, alarm rules) and PC tests in `tests/`.
- `firmware/tft_bringup/` display bring-up sketch. `docs/TFT_BRINGUP.md` is its checklist.
- `firebase/` Realtime Database and Firestore rules.
- `src/` the ward dashboard (React, Vite): `routes/` pages, `components/`, `styles/` (design tokens), `lib/` data layer and write rules. `tests/` its unit tests.
- `docs/design/VitalFlow/` the design system; `docs/design/screens-built/` screenshots of the built site (360, 768, 1280 px, light and night, demo data).
- `docs/CONTRACT.md` the device and web data contract. `docs/WEB_PLAN.md` the web build plan. `docs/WEB_TEST.md` the checklist to run against real data.
- `docs/UI_DESIGN_BRIEF.md` the brief for designing the new website.
- `tools/diag/` diagnostic sketch with no Firebase writes.
- `AGENT_BOARD.md` handoff notes between agents. `PROGRESS.md` checkpoint for resuming an interrupted run.

## Web dashboard
```
npm ci
npm run dev      # local dev server; without .env.local it shows demo data, marked by a badge
npm test         # unit tests (node built-in runner)
npm run build    # production build into dist/
node tools/contrast/check-contrast.mjs   # text contrast of the design tokens, both themes
```
The web only writes `control/<bed>/...`; `beds/` belongs to the unit. Routes: `/` ward, `/bed/:id`, `/events`, `/settings`. Firebase Hosting is configured in `firebase.json` but nothing is deployed from this repo by the build agent.

## Secrets
Copy `firmware/vitalflow_v4/secrets.example.h` to `secrets.h` and `.env.example` to `.env.local`. Both are git-ignored. Never commit filled-in copies.

## Not copied from the old repo
Old website components, pages and styles, the Android apps, the nurse web app, ML training tools and the earlier firmware v3.
