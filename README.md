# VitalFlow IITB

Bedside IV monitor (ESP32-S3: load cell, MAX30102, TFT, speaker) plus a ward dashboard, built for the IITB-Honeywell Sustainability Hackathon Grand Finale, 8-9 Dec 2026.

## Layout
- `firmware/vitalflow_v4/` bedside unit firmware (TFT menu, NVS settings, offline log, local web page, alarm rules) and PC tests in `tests/`.
- `firmware/tft_bringup/` display bring-up sketch. `docs/TFT_BRINGUP.md` is its checklist.
- `firebase/` Realtime Database and Firestore rules.
- `src/lib/`, `src/config/` dashboard data layer (no UI yet; the new UI arrives from the design step).
- `docs/UI_DESIGN_BRIEF.md` the brief for designing the new website.
- `tools/diag/` diagnostic sketch with no Firebase writes.
- `AGENT_BOARD.md` handoff notes between agents. `PROGRESS.md` checkpoint for resuming an interrupted run.

## Secrets
Copy `firmware/vitalflow_v4/secrets.example.h` to `secrets.h` and `.env.example` to `.env.local`. Both are git-ignored. Never commit filled-in copies.

## Not copied from the old repo
Old website components, pages and styles, the Android apps, the nurse web app, ML training tools and the earlier firmware v3.
