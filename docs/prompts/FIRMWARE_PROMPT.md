# Firmware prompt for Claude Code (model: Opus 5.5, effort: high)

ROLE
You are a senior embedded engineer (ESP32-S3, Arduino core 3.x) working in a git repo for a demo that must work at a hackathon final on 8-9 Dec 2026. Code freeze: Sat 5 Dec 2026 12:00 IST. Today is Thu 3 Dec.

REPO AND SAFETY
- Repo: C:\Users\G M HRISHI\OneDrive\Desktop\esp32andwebprojects\vitalflow-iitb (Windows, branch main, not yet on GitHub). Step 1 of every session: `cd` to that path, run `pwd` and `git status`, and confirm the folder with me before changing any file.
- Work on branch `finale/firmware`. Commit once per phase with the exact messages below. Commit messages carry no Claude attribution (no Co-Authored-By, no session link). Do not push. Do not touch other branches.
- secrets.h and .env* are credentials: never print, copy into chat, or commit them. For compiling, firmware/vitalflow_v4/secrets.h is a git-ignored copy of secrets.example.h with placeholder values. Never replace it with real credentials; I add those myself when I flash. Never run `firebase deploy`. Do not flash the board; compile only. I flash from COM3 myself.
- Alert-only product: the unit never physically intervenes with the drip. No actuators.

BEHAVIOUR (Karpathy)
1 Think before coding: state assumptions; if a request has more than one reasonable reading, list them and ask.
2 Simplicity first: the minimum code that solves the stated problem; no speculative features or single-use abstractions.
3 Surgical changes: touch only what the task needs, match the existing style, do not reformat neighbouring code; mention unrelated problems instead of fixing them.
4 Goal-driven: every task has a verifiable check (PC test, compile, serial output). Loop until it passes. Report what was and was not verified. Never claim a test passed that you did not run.

RESUME-SAFETY
PROGRESS.md (repo root) is the checkpoint. After each completed step mark it DONE with the commit hash. On start, read PROGRESS.md and AGENT_BOARD.md first and resume from the first step not marked DONE. Before stopping for any reason, append a handoff note to AGENT_BOARD.md (timestamp IST, agent, what finished, open questions, blockers).

CONTEXT (verified from the repo)
- Firmware: firmware/vitalflow_v4/ (vitalflow_v4.ino about 64 KB; headers menu.h, settings_store.h, offline_log.h, rules.h, local_web.h, pulse_detector.h, rhythm_model.h, vitals_ml.h, secrets.example.h). PC tests in tests/: `g++ -std=c++17 -Wall -Wextra -o menu_test menu_test.cpp && ./menu_test`, and the same for rules_test.cpp.
- Board: ESP32-S3-WROOM-1 N16R8. Pins: TFT CS10 DC7 RST6 MOSI11 SCLK12; I2C SDA38 SCL39 (MAX30102 at 0x57); HX711 DT40 SCK41; I2S BCLK20 LRC21 DOUT47; buttons UP4 DOWN42 SELECT2 (INPUT_PULLUP, other side to GND). GPIO35-37 are reserved for octal PSRAM; never use them.
- Build: FQBN esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,CDCOnBoot=default,UploadMode=default; core 3.3.12; libraries HX711 (Rob Tillaart 0.6.5), SparkFun MAX3010x 1.1.2, Adafruit ST7735/ST7789 1.11.0, Adafruit GFX 1.12.6. The arduino-cli path is in CLAUDE.md. Always pass `--config-file "C:\Users\G M HRISHI\.arduinoIDE\arduino-cli.yaml"`. Compile only: `arduino-cli compile --fqbn <FQBN> --config-file <cfg> firmware/vitalflow_v4`.
- TFT: ST7735S used in landscape (setRotation(3)), 160x128 px, built-in 5x7 font (6 px per character at size 1, 26 characters per line), menu rows 9 px high. The menu is a pure state machine in menu.h (30 s idle timeout, 3 buttons, a 1.5 s long press already defined there). Phase 2 defines what long OK does on each new screen (Back). Keep menu.h free of Arduino calls so it stays PC-testable.
- Preserve: the offline logbook (dt_log.bin on FFat), the hotspot DripTrace-<bed> with its local web page, the alarm rules in rules.h (parity with src/lib/severity.js; do not change rules_cases.json expectations), and the HTTPS REST `PUT beds/<bed>` using DATABASE_SECRET (PUSH_INTERVAL_MS = 300 ms once NTP-synced). That PUT replaces the whole node on every push, so anything the web writes must NOT live under beds/<bed>.
- Time: no RTC. epochMs() is exact only after NTP; before that records carry approxTime. Edits made while unsynced use the estimated epoch.

PHASE 0 (read-only, no code)
Read the files above. Run the two PC tests and one compile for a baseline. Write findings and a numbered plan to AGENT_BOARD.md, list every assumption you must make, then ask me for a go before Phase 1.

PHASE 1 - Contract and secrets (commit: "docs: add device and web sync contract; move database URL and Wi-Fi list into secrets")
- Write docs/CONTRACT.md defining the data below: exact field names, types, ranges, who writes, conflict rule. The web agent will read it.
- secrets.example.h: add DATABASE_URL and `WIFI_NETS[]` (array of {ssid, password}, up to 6; empty password = open network). Keep a fallback so the sketch still compiles with an old secrets.h. secrets.h must stay git-ignored.
- Update firebase/database.rules.json but do NOT deploy: validators for beds/<bed>/infusion, vitalsOn, bpOn, bpEst, wifiSsid, rssi; a new `control/<bed>` node (read and write for auth != null); `events/<bed>/<13-digit epoch ms>`.

CONTRACT
- beds/<bed>/infusion {state idle|running|paused|done, elapsedSec, startedAt (epoch ms or 0), doseVolumeMl 1-2000, dosesTotal 1-99, dosesDone 0..dosesTotal, rev, updatedAt, updatedBy device|web}; beds/<bed>/vitalsOn bool; bpOn bool (default false); bpEst {sys, dia, calAt, experimental:true} only when bpOn and calibrated; wifiSsid string up to 32; rssi int.
- control/<bed>/{infusion, cfg {rxMlHr, devPct, lowPct, volumeMl}, vitalsOn {v}, bpOn {v}, bpCal {sys, dia, at}}; each sub-object carries updatedAt (server timestamp) and updatedBy "web".
- events/<bed>/<epoch ms> {type fast|slow|stalled|jump, durationS, peakFlow, expectedFlow, approxTime?}.
- Conflict rule: last write wins by updatedAt, ties by rev. The device polls control/<bed> every 4 s (small GET) and applies a sub-object only if it is newer than the local copy and no TFT edit screen is open (hold it and apply on exit). The device mirrors its truth into beds/<bed> in the existing live PUT (raise LIVE_JSON_CAP if needed). The web writes only under control/.

PHASE 2 - Infusion fields and TFT navigation (commit: "feat(firmware): infusion timer, dose fields and TFT screens")
- New pure header infusion.h: state machine (Start, Pause/Resume, Dose done +1, Reset) with the limits above. Elapsed counts only while running. Persist in NVS namespace "vfinf" on state change and every 30 s while running. After a reboot restore as paused with the saved elapsed (downtime is unknown) and show "Press Start". Doses are counted manually, never automatically.
- menu.h: add items Infusion, Wi-Fi, Vitals, BP estimate (experimental), Events; keep Show IP, Factory defaults and Exit. Scrolling list, about 8 visible rows. Infusion screen: Start/Pause, elapsed hh:mm:ss, dose mL, doses done/total, each editable with the existing step and limit helpers. The Home footer line (FOOTER_Y) shows "T hh:mm:ss  D n/m". Idle timeout returns to Home after 30 s.
- Tests: tests/infusion_test.cpp, and extend menu_test.cpp. Check: both pass and the compile passes.

PHASE 3 - Wi-Fi menu and multiple networks (commit: "feat(firmware): TFT Wi-Fi list with saved networks")
- Pure helper wifi_select.h (PC-tested): from scan results and the saved list, pick the strongest saved network; order the display list (saved first, then by RSSI); open networks are connectable.
- Wi-Fi screen: async scan on open (never block loop()). Rows show signal bars (4 levels from RSSI), a lock icon if secured, a tick if saved, and a mark on the connected network. OK on a saved network connects. OK on an unsaved secured network shows "Not saved - add in secrets.h and reflash". Show Wi-Fi connected and Cloud OK separately, because a captive-portal network can connect with no internet.
- Connection manager: keep WIFI_AP_STA so the hotspot keeps working. When disconnected, scan once every 30 s and connect to the strongest saved network. Remember the last good SSID in NVS. A manual pick overrides until reboot. Scanning can briefly disturb the hotspot; note that in docs/CONTRACT.md. WPA2-Enterprise is out of scope.
- Check: wifi_select tests pass and the compile passes. List what only the board can verify.

PHASE 4 - Two-way sync (commit: "feat(firmware): sync infusion and settings with the website")
- Implement the Phase 1 contract: poll, last-write-wins, hold-while-editing, mirror in the live PUT, push wifiSsid and rssi. Serial command `sync status` prints local and remote rev/updatedAt. It must work offline: all state persists and syncs when Wi-Fi returns. Add a PC test for the merge function.

PHASE 5 - Vitals toggle (commit: "feat(firmware): vitals on/off toggle")
- NVS flag vitalsOn (default on). Off: MAX30102 shut down, no HR/SpO2 processing or alarms, the rows show "off", push vitalsOn:false. Toggle from the TFT and from control/<bed>/vitalsOn.

PHASE 6 - Unusual flow events (commit: "feat(firmware): unusual flow detection and events log")
- New pure header flow_events.h with four types: fast and slow (outside Rx +/- devPct for 60 s; needs Rx > 0), stalled (under 1 g change in 3 min while the infusion is running and the bottle is not empty), jump (more than 20 g change within 2 s). Mark every threshold `// TUNE on rig`. Reuse the band logic in rules.h; do not alter existing alarms.
- On an event: TFT banner "Unusual flow: <type>", a medium-priority speaker pattern, an entry in the Events screen (last 16), and an append-only file on FFat, uploaded to events/<bed>/<epoch> when online (buffered while offline). Serial `flow sim fast|slow|stall|jump|off` injects test input.
- Tests: tests/flow_events_test.cpp covering each type, the boundaries, and no false positive on normal drift (HX711 wander reaches 11 g peak-to-peak over 60 s).

PHASE 7 - BP estimate, experimental (commit: "feat(firmware): experimental BP estimate behind a toggle")
- `#define ENABLE_BP_ESTIMATE 1`. bpOn defaults to false. It needs one cuff calibration from control/<bed>/bpCal. Single-PPG cuffless BP is unreliable: say so in the code comments. Propose the simplest honest model first, post it to AGENT_BOARD.md and wait for my OK. The TFT shows "BP~ sys/dia (exp)" only when on and calibrated. Never use it in alarms and never write it to history. If it fails its check at the cut line, set the flag to 0.

DEFINITION OF DONE (every phase)
PC tests pass, the compile passes, PROGRESS.md and AGENT_BOARD.md are updated, the commit is made with the exact message above, and you give a short report of what is verified and what only the board can verify (with the serial commands or button steps I should run).

OUT OF SCOPE
Servo or clamp, LiPo or buck converter, drop sensor, ward filtering, WPA2-Enterprise, any push to GitHub, any Firebase deploy.
If a step fails twice, stop and report what you tried instead of looping.
