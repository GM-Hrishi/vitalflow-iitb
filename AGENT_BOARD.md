# Agent board

Read this first. Append a block per session: timestamp (IST), agent, what finished, open questions or blockers. Write a handoff note before stopping.

## 2026-12-03 - setup
- Repo seeded from committed HEAD of branch r2-cleanup of the earlier VitalFlow repo (13 uncommitted changes there were not copied). No history carried over.
- Open: UI design pending (separate design chat). Firmware and dashboard feature prompts not run yet.
- Open: decide whether to keep Firebase project vitalflow-r2-demo or create a new one. Do not deploy database rules until the owner says so.

## 2026-12-03 13:24 IST - firmware agent (Claude Code), Phase 0
Prompt: `docs/prompts/FIRMWARE_PROMPT.md` (with the owner's amendments below). Branch `finale/firmware`. Commit messages carry no attribution; no push, no deploy, no flashing.

### Findings (read-only)
1. PC tests live in `firmware/vitalflow_v4/tests/` (menu_test.cpp, rules_test.cpp, rules_cases.json), not top-level `tests/`. New tests go there.
2. The TFT is landscape 160x128 (`setRotation(3)`), not portrait: 26 chars per line. Menu rows y 12..85 at 9 px = 8 visible rows; banner y 92..126 stays live under the menu.
3. The live PUT runs every 300 ms (`PUSH_INTERVAL_MS`) plus at once on a >3 g change, not 1 Hz. Kept as is. netTask pushes nothing until NTP has synced.
4. "Long OK = Back" is not implemented in menu.h yet (long press only opens the menu).
5. `DATABASE_URL` is hard-coded in the .ino; `WIFI_SSID`/`WIFI_PASSWORD` are used in netTask and setupWiFiAndTime. local_web.h depends on `LIVE_JSON_CAP` and `buildLiveJson()`.
6. Before NTP `epochMs()` is uptime-based. `OfflineLog::anchor()`/`bootEpoch()` give exact or estimated epochs.
7. Device writes use DATABASE_SECRET, which bypasses RTDB rules; the new validators bind only web (auth) writes.
8. `FIRMWARE_QUESTIONS.md` is referenced in rules.h and the .ino but is not in this repo. Not fixed (out of scope).

### Owner decisions
- Web may set infusion `state`, `doseVolumeMl`, `dosesTotal`, `dosesDone`. `elapsedSec`/`startedAt` are device-owned; web `state:"idle"` (Reset) zeroes elapsed.
- Dose +1 reaching `dosesTotal` sets `state=done` and freezes the timer. Reset starts a new course.
- Home footer shows `T hh:mm:ss  D n/m` instead of the IP; IP stays in Show IP and the NO WIFI banner.

### Assumptions (approved)
- A1 secrets.example.h defines `SECRETS_HAS_WIFI_NETS`, `DATABASE_URL`, `WIFI_NETS[]`, `WIFI_NETS_COUNT`. Without the macro the sketch falls back to today's URL and `{{WIFI_SSID, WIFI_PASSWORD}}`.
- A2 Device edits store millis + boot id; `updatedAt = epochAtBoot + millis` once synced; pre-NTP edits are restamped at sync (bootEpoch estimate for an earlier unsynced boot).
- A3 `rev` per sub-object; device bumps it on local change; web writes mirrored rev + 1; ties on updatedAt -> higher rev, then device wins.
- A4 Web cfg goes through `configSet()` validation, then `configSaveField()`.
- A5 Elapsed = total course time; after reboot restored as paused with "Press Start"; `startedAt` = first Start of the course or 0.
- A6 Boot: see amendment 4.
- A7 Events file `/ffat/dt_events.bin`, fixed records, NVS upload index (offline_log.h pattern). Band check: see amendment 3.
- A8 New headers (infusion.h, wifi_select.h, sync_merge.h, flow_events.h) are pure; NVS/WiFi glue in the .ino or thin `*_store.h`.
- A9 `LIVE_JSON_CAP` 1024 -> 1536; `buildLiveJson` clamps `len` after every append.
- A10 One owner per state: netTask owns all WiFi scan/connect and HTTP, parses control sub-objects into a mutex-guarded inbox; loop() owns menu, infusion and NVS writes and applies the inbox (holds while an edit screen is open). The Wi-Fi screen only sets request flags and reads results.
- Menu order (keeps existing menu_test unchanged): Rate, Tolerance, Low volume, Bottle, Infusion, Wi-Fi, Vitals, BP estimate (exp), Events, Show IP, Factory defaults, Exit; 8 visible rows, scrolling.
- Press model: short OK fires on release (< 1.5 s); long OK fires at 1.5 s while held = Back, discarding an edit; a press already used as a long press never fires on release.
- control/<bed> parser matches braces per sub-object before reading `updatedAt`/`rev`; PC-tested with missing and null sub-objects.
- Secrets: in-repo compile uses the owner's secrets.h untouched (never opened); the new format is compiled from a scratchpad copy with secrets.example.h as secrets.h.

### Owner amendments (binding)
1. Phase 6 stalled: no raw "<1 g in 180 s" test. Use the existing regression flow estimate (FLOW_WINDOW_S) and the flow-stopped threshold: stalled = infusion running, bottle present and not empty, estimated flow below the stopped threshold for the hold time (`// TUNE on rig`). Tests: 11 g p-p wander with real flow -> no stall; real stop -> stall.
2. Phase 6 jump: never fire on a bottle-present change (hung, lifted, removed, swapped); re-arm after the bottle is stable for 10 s. Tests: bottle swap -> no jump; bump with bottle present -> jump.
3. rules.h stays byte-identical. The fast/slow band ratio lives in flow_events.h with a comment pointing to rules.h. Confirm rules_test passes unchanged and `git diff` shows no rules.h change.
4. Boot: no slower than today to reach Home and start sensors when no saved network is in range. 15 s total limit including the scan; no saved network found -> skip the connect wait, go to Home, background scan every 30 s. Fully usable with no Wi-Fi.
5. Board-test stops after Phase 2 and after Phase 4: list exact button steps and serial commands, wait for "board test passed". Phases 3 and 4 never run back to back past that stop. 5, 6, 7 may follow each other once Phase 4 passed on the board.
6. Phase 7: `ENABLE_BP_ESTIMATE` stays 0 until Phases 2-6 pass. Post the model here and stop for OK. Label it a trend indicator in comments and on screen.
7. Priority if time runs short: 2, then 3+4, then 5, then 6, then 7. Freeze Sat 5 Dec 2026 12:00 IST; anything not passing by then is switched off. Report remaining plan at every stop.
8. All other plan decisions stand (A1-A5, A8-A10, the three answers, menu order, press model, LIVE_JSON_CAP 1536, per-sub-object parser, buildLiveJson clamp).

### Plan and stops
Step 0 baseline (stop for "go") -> Phase 1 -> Phase 2 (board-test stop) -> Phase 3 -> Phase 4 (board-test stop) -> Phase 5 -> Phase 6 -> Phase 7 (stop for BP model OK). Full plan: the owner's prompt plus this block.

### Step 0 baseline (2026-12-03 13:30 IST) - done, waiting for owner "go"
- Branch `finale/firmware` created from main 62e6dad. Board/progress edits are uncommitted; they go in with the Phase 1 commit.
- menu_test: 29 passed, 0 failed. rules_test: 55 passed, 0 failed. g++ 14.2.0 (MinGW-w64), -std=c++17 -Wall -Wextra, no warnings; binaries built in the session scratchpad, not in the repo.
- Compile (arduino-cli 1.5.1, FQBN + config file): OK. Sketch 1,186,211 B (37 % of 3,145,728); globals 56,300 B (17 %), 271,380 B free.
- Open: FIRMWARE_QUESTIONS.md missing; Firebase project choice (AGENT_BOARD setup note) still open. No blockers.

### Phase 1 (2026-12-03 13:35 IST) - firmware agent, done
- docs/CONTRACT.md: beds/<bed> additions (infusion, vitalsOn, bpOn, bpEst, wifiSsid, rssi, signal "off"), control/<bed> (infusion, cfg, vitalsOn, bpOn, bpCal), events/<bed>, conflict rule, offline behaviour, Wi-Fi/hotspot notes. Web reads this.
- secrets.example.h: `SECRETS_HAS_WIFI_NETS`, `WIFI_NETS[]` (<= 6, static_assert), `DATABASE_URL`. The sketch defines `struct WifiNet` before the include; without the marker it falls back to today's URL and `{{WIFI_SSID, WIFI_PASSWORD}}`. WiFi.begin uses `WIFI_NETS[0]` until Phase 3's connection manager.
- firebase/database.rules.json (NOT deployed): validators as listed; control/$bedId read/write `auth != null`; events/$bedId device-write like history.
- Contract choices made in Phase 1 (within the approved plan): `rev` only on infusion (other sub-objects: tie keeps the device copy); control infusion state accepts idle|running|paused (`done` device-only); control `updatedAt <= now` (the rules reference documents `<= now`; exact `== now` for ServerValue.TIMESTAMP is unverified, so not used); bpEst/bpCal mmHg ranges sys 60-250/dia 30-150 (est), sys 70-250 > dia 40-150 (cuff); rssi -127..0.
- Verified: menu_test 29/0, rules_test 55/0; compile OK with the in-repo secrets.h (1,186,223 B) and with a scratchpad copy using secrets.example.h (1,186,199 B); rules JSON parses.
- Board-only: nothing new to see on the TFT; with the new secrets.h format, boot should join WIFI_NETS[0] exactly as before.
- Owner action: to use the new format, add the marker, WIFI_NETS and DATABASE_URL to your real secrets.h (see secrets.example.h). The old format keeps working.
- Open: as before (FIRMWARE_QUESTIONS.md missing, Firebase project choice). Next: Phase 2, waiting for owner instruction.

- Correction (13:40 IST): finale/firmware branched from main at c8d9137 (owner docs fix: landscape TFT, 300 ms push), not 62e6dad as written above. Phase 1 commit b867d56. A stray empty root-level vitalflow_v4.ino made by a failed shell command was deleted (never committed).

### Phase 2 (2026-12-03 IST) - firmware agent, done; STOP for board test
- New `infusion.h` (pure state machine + 32-byte NVS record), `infusion_store.h` (NVS "vfinf", key "course"). Saved on every change and every 30 s while running; NVS failure backs off 5 s and sets the NVS! flag. Reboot restores a running course as paused with "Press Start" (footer alternates every 2 s with "Paused - Press Start"). startedAt from a Start before NTP is back-filled at sync.
- `menu.h`: 12 items in the approved order, 8 visible, scrolling (`top`). Press model: short OK on release (< 1.5 s), long OK at 1.5 s while held = Back (list -> Home, edit -> discard, Infusion edit/reset-confirm -> Infusion screen); one hold fires once. Infusion screen: status line (state + elapsed), rows Start/Pause/Resume, Dose done +1, Dose volume (1-2000, step 10, default 100 mL), Doses done (0..total), Doses total (1-99), Reset course (No/Yes confirm), Back. Wi-Fi, Vitals, BP estimate, Events open read-only info screens until Phases 3/5/6/7.
- Home footer: `T hh:mm:ss  D n/m` (IP moved to Show IP and the NO WIFI banner). Serial `inf show`.
- docs/CONTRACT.md: one line on editing count/total (clamp, done, reopen as paused/idle) so the web matches the device.
- Not in this phase: infusion in the live PUT (Phase 4), Factory defaults does not touch the course (by design).
- Verified: menu_test 67/0 (29 original unchanged + 38 new), infusion_test 41/0, rules_test 55/0; rules.h and rules_cases.json unchanged; compile OK with in-repo secrets.h (1,191,891 B, globals 56,420 B) and with secrets.example.h in a scratchpad copy (1,191,863 B). No new warnings in our files.
- Board-only (owner): TFT layout/scrolling, button feel, NVS persistence across reset, footer alternation. Steps in the session report.
- Next: Phase 3 only after owner says "board test passed". Remaining: 3, 4 (board stop), 5, 6, 7 (BP model stop). Freeze Sat 5 Dec 12:00 IST.
- Phase 2 commit 43aa76c (hash recorded after the commit; this line and the PROGRESS.md hash are uncommitted).

### Owner amendment 5 revised (2026-12-03, binding)
No hardware tonight: no board-test stops after Phase 2 or 4. Run Phases 3, 4, 5, 6 in order on PC tests + compile only; one commit per phase with the exact prompt messages, each compiling on its own. Phase 2 behaviour only added to (a Phase 2 board bug gets its own small commit). Phase 4 is PC-tested only and has never touched real Firebase. Phase 6 amendments stand. Stop after Phase 6 (no Phase 7). End with docs/BOARD_TEST.md (per-phase checklist, flash order 2, 3, 4, 5, 6). Priority and freeze unchanged; two failures = stop and report.

### Phase 3 (2026-12-03 IST) - firmware agent, done (PC + compile only)
- New `wifi_select.h` (pure; now owns `struct WifiNet`, included before secrets.h): display list (hidden dropped, one row per SSID at its strongest AP, saved first then RSSI, max 16, a full list keeps saved networks), auto pick (preferred SSID if joinable, else strongest saved; open unsaved never auto-joined), 4-level bars (-55/-65/-75 dBm), join rule. `tests/wifi_select_test.cpp` 16/0.
- netTask owns scan/connect (A10): `serviceWifiManager()` replaces the fixed 30 s `WiFi.begin(WIFI_NETS[0])`: while disconnected, an async scan every 30 s, then join the manual pick (until reboot) or last good (NVS `vfwifi`/`last`, written by loop() only on change) or strongest saved; nothing saved visible -> blind begin of the preferred saved network (keeps hidden-SSID support and the old behaviour). WIFI_AP_STA kept.
- Boot (amendment 4): one blocking scan, then connect wait only if a saved network is in range; 15 s total incl. the scan; none in range -> straight on (blind begin in background).
- Wi-Fi screen (menu: new `MENU_WIFI`; the Phase 2 Wi-Fi info placeholder is replaced, the Vitals/BP/Events placeholders are unchanged): opening it requests a scan; line 1 Wi-Fi state + SSID + dBm, line 2 Cloud OK (a PUT got 200 in the last 10 s) / no reply / waiting for time / offline; 6 network rows with ">" connected mark, tick if saved, lock if secured, 4 bars; last row "Scan again". OK on a joinable row asks netTask to join; on a secured unsaved row shows "Not saved - add in / secrets.h and reflash" for 4 s.
- State gains `wifiSsid`, `rssi`, `cloudOkMs` (pushed in Phase 4). CONTRACT.md Wi-Fi notes updated; secrets.example.h comment updated.
- Verified: wifi_select 16/0, menu 74/0 (one Phase 2 loop no longer includes ITEM_WIFI, since that placeholder is now the real screen; 7 new Wi-Fi cases), infusion 41/0, rules 55/0; compile OK both secrets variants (1,197,867 B / 1,197,887 B); clean build shows only the pre-existing volatile warning.
- Board-only: real scan results, joining, hotspot stall during scans, captive portal "Cloud: no reply", boot time with no saved network in range.

### Phase 4 (2026-12-03 IST) - firmware agent, done (PC + compile only)
- **Nothing in Phase 4 has touched real Firebase.** The GET of control/<bed>, the parser on real replies, the apply path on the board, and the new fields in the live PUT have never run against the database. Only the parser and merge rules are tested, on the PC.
- New `sync_merge.h` (pure): bounded JSON reader; `parseControl()` finds each sub-object (infusion, cfg, vitalsOn) by matching its braces, then reads its own fields only; invalid or missing fields -> sub-object ignored (logged once per updatedAt). `remoteIsNewer()` (updatedAt; infusion tie -> higher rev; other ties and pending local stamps keep the device). `SyncMeta` (16 B) with pending (boot id + millis) restamp at NTP (A2; earlier boot -> logbook.bootEpoch estimate; no base -> now). `infApplyRemote()` goes through the Phase 2 state machine (idle = Reset; done is never a request), then takes the web rev.
- New `sync_store.h`: stamps in NVS `vfsync` (keys inf, cfg; vit in Phase 5).
- Sketch: netTask GETs control/<bed> every 4 s (only once Wi-Fi and NTP are up, like the PUT) into a LOCKed inbox; loop() `serviceSync()` restamps, applies newer copies unless `menu.isEditing()` (edit value, Infusion edit, Factory defaults or Reset confirm), and mirrors the course into `g.infSnap`. TFT/serial changes stamp locally; a web apply or the startedAt fill at clock sync does not. LIVE_JSON_CAP 1536; buildLiveJson now uses a clamping `jsonAppend()` and adds `infusion{...}`, `wifiSsid` (escaped), `rssi`. Serial `sync status`.
- CONTRACT.md: infusion `updatedAt` may be 0 (never changed).
- Verified: sync_merge_test 38/0, menu 75/0 (+1 hold-while-editing case), infusion 41/0, wifi_select 16/0, rules 55/0; compile OK both secrets variants (1,211,247 B / 1,211,235 B).
- Board/database-only: everything in the first bullet, plus hold-while-editing on the TFT and the "about 5 s" round trip.

### Phase 5 (2026-12-03 IST) - firmware agent, done (PC + compile only)
- `State.vitalsOn` (NVS `vfvit`/`on`, default true), separate from `maxConnected` so "off" never looks like a fault. Off: vitalsTask calls `particleSensor.shutDown()`, clears finger/HR/SpO2 and keeps `maxConnected` false, so every existing vitals alarm, the rules engine inputs, history HR/SpO2 and the ML fields are gated off by the code already in place; rows read grey "off"; no PULSE-OX OFFLINE banner; live JSON `vitalsOn:false`, `signal:"off"`, `finger:false`, no HR fields. On again: `wakeUp()` then the normal `maxStart()` retry.
- TFT: Vitals item shows on/off; OK opens "Turn vitals OFF?/ON?" (No preselected, long OK cancels; counts as an edit screen for hold-while-editing). The Phase 2 Vitals info placeholder is replaced (menu_test loop adjusted, +4 cases).
- Web: control/<bed>/vitalsOn {v, updatedAt} through the Phase 4 merge (stamp key `vit`). Serial `vitals on|off`; `sync status` prints the vitals stamps. Changes are stamped only when the value really changes.
- `sim regular|irregular|unresponsive` do nothing while vitals are off (the task is parked).
- Verified: menu 78/0, sync_merge 38/0 (vitalsOn parsing was already covered), infusion 41/0, wifi_select 16/0, rules 55/0; compile OK both secrets variants (1,213,415 B / 1,213,447 B).
- Board-only: real sensor shutdown/wake on I2C, the TFT rows, web toggle round trip.

### Phase 6 (2026-12-03 IST) - firmware agent, done (PC + compile only)
- **This commit touches the flow-alarm input.** The regression flow estimator (slopeOver, adaptiveFlowMlPerHr, unused flowSlope, FLOW_WINDOW_S / MIN_POINTS / MIN_DROP_G / HOLD_MS) moved verbatim from the .ino into `flow_estimate.h` (`FlowEstimator`) so the PC test can run it. A whitespace-ignoring diff shows only: statics -> members (still not cleared by resetFlow), millis() -> `now` (called with millis()), density as a parameter, constrain() spelled out. If flow readings or FLOW STOPPED/ABOVE/BELOW behave differently on the board after flashing Phase 6, look here first.
- New `flow_events.h` (pure): fast/slow (rules.h band ratio copied, rules.h byte-identical), stalled per amendment 1 (running, present, not empty, estimate <= 1 mL/hr for 180 s; episode ends only after 30 s of flow back, or at once on pause/removal/empty), jump per amendment 2 (> 20 g within 2 s, armed only after 10 s stable presence, decided 3 s later: a step up >= 15 g that stays = new bottle, no event). All thresholds `// TUNE on rig`.
- New `events_log.h`: 16-byte records in `/ffat/dt_events.bin` (ring of 4096), NVS `dtevt` w/u, last 16 in RAM; netTask PATCHes events/<bed> (8 at a time, keyed by start epoch via the offline log's boot table, approxTime when estimated).
- Sketch: `serviceFlowEvents()` 1 Hz; banner "Unusual flow: <type>" for 60 s (after the critical/vitals banners, before FLOW ABOVE/BELOW ORDER); two 900 Hz tones; Events screen (newest first, IST hh:mm, `~` = estimated time, scrolls); serial `flow sim fast|slow|stall|jump|off` (replaces only the detector input; fast/slow need a Rate order), `events show`.
- Verified: flow_events_test 31/0 incl. through the real estimator: 300 and 60 mL/hr with 11 g p-p wander (sine, 60 s) + +/-1 g noise for 20 min -> no stall; 60 mL/hr noise only from hanging -> no stall (first flow reading 28 s after hanging); real stop at 300 mL/hr, noise only -> one stall 461 s after the stop (estimator window lag ~280 s + 180 s hold). INFO (reported, not asserted): real stop with 11 g p-p wander is NOT detected in 15 min (wander reads as flow; the FLOW STOPPED alarm shares this limit); 40 mL/hr noise only gives 1 false stall in 20 min. menu 83/0, others unchanged; compile OK both secrets variants (1,219,083 B / 1,219,087 B).
- Honest note on rule 7: the stall-through-estimator check failed three runs before passing: (1) my first bound ignored the estimator's window lag (test fix), (2) a noise blip re-armed the episode and logged a second stall (real defect: added the 30 s clear debounce), (3) off-by-one sample count in the new debounce test (test fix).
- Board-only: real HX711 wander vs the stalled rule, jump on a real bump vs a real bottle change, sound, FFat file, upload.

### Handoff (2026-12-03 IST) - firmware agent, stopped after Phase 6 as instructed
- Phase commits on finale/firmware (not pushed): 2 `43aa76c`, 3 `a5cc570`, 4 `b16c7a4`, 5 `0d0a988`, 6 `53d60c5`. Phase 7 (BP) not started.
- docs/BOARD_TEST.md: numbered board checklist per phase in flash order 2, 3, 4, 5, 6, with button steps, serial commands and curl/console data for Phase 4/5 (delete `control/bed-01` before flashing Phase 4).
- **Nothing has run on the board. Nothing in Phase 4 has touched real Firebase.**
- Open / risks for the owner:
  1. Phase 6 moved the flow estimator (verbatim, diff checked); check flow readings first after flashing Phase 6.
  2. Stalled is slow after a real stop (~7.5 min at 300 mL/hr) and may not fire at all under 11 g p-p wander; 40 mL/hr gave one false stall in a 20 min PC run. Tunables: FE_STALL_HOLD_MS, FE_STALL_CLEAR_MS (flow_events.h).
  3. Fresh units have zero sync stamps, so an existing control/<bed> entry wins on first poll (by design; documented).
  4. Still open from earlier: FIRMWARE_QUESTIONS.md missing; Firebase project choice; database rules not deployed.
- Next: owner board test (docs/BOARD_TEST.md). Freeze Sat 5 Dec 2026 12:00 IST; anything failing then gets switched off.
- Per-commit check (clean `git worktree` checkout of each commit, secrets.example.h as secrets.h): `43aa76c` PC tests pass and compile OK (1,191,863 B); `a5cc570` PC tests pass, compile **not finished**: Claude Code stopped the job because the PC ran low on memory. `b16c7a4`, `0d0a988`, `53d60c5` not checked this way. Each of them did compile in the main tree right before its commit, with exactly the files that were committed. If a checkout fails to build, report the commit.

## 2026-12-04 18:50 · Claude (chat)
- Buttons moved: DOWN GPIO16 -> GPIO42, OK/SELECT GPIO9 -> GPIO2 (UP stays GPIO4). Changed the BTN_ defines in firmware/vitalflow_v4/vitalflow_v4.ino and the pin lists in docs/BOARD_TEST.md, docs/prompts/FIRMWARE_PROMPT.md, docs/TFT_BRINGUP.md. GPIO 2 and 42 were unused. Not compiled or flashed yet.

## 2026-12-04 18:55 · Claude (chat)
- Added firmware/button_tft_test/button_tft_test.ino: standalone test that shows UP (GPIO4), DOWN (GPIO42) and OK (GPIO2) live on the TFT (INITR_BLACKTAB, rotation 3), counts presses, shows the 1.5 s long-OK bar, warns if a pin reads LOW at boot, and logs to Serial 115200. Checked with g++ against stub headers only; not built with the ESP32 core or flashed yet.

## 2026-12-05 16:20 · Claude (chat)
- Added firmware/all_hw_test/all_hw_test.ino: one standalone sketch that tests TFT, UP/DOWN/SELECT (GPIO4/42/2), HX711 (DT40/SCK41, no library), MAX30102 (0x57, part ID then live IR/RED) and the MAX98357A amp (beep at boot and on SELECT) with the current pin map (TFT RST5, DC6). Checked with g++ against stub headers only (compiles, no warnings); not built with the ESP32 core or flashed yet.

## 2026-12-03 22:15 IST - web agent (Claude Code), Step 0 done, owner said go
Branch `finale/web` (worktree vitalflow-iitb-web). Plan: `docs/WEB_PLAN.md`. No push, no deploy, no firmware/ or firebase/ edits.
- Baseline: `npm ci` OK; `npm run build` fails with UNRESOLVED_ENTRY index.html (repo has no app entry, only src/lib and src/config). Phase 1 adds it.
- Owner decisions: firmware alarm tiers mirrored (High: patient-unresponsive, hr-low, bottle-empty, flow-stopped; Medium: hr-high, irregular-rhythm, hr-out-of-range, flow-high, flow-low, low-volume; web adds Offline and Weight-sensor-offline). Bed list discovered from `beds/` keys, no patient ID. A1 to A10 approved. Only new dependency: `@fontsource/ibm-plex-sans` (design system font, self-hosted).
- Contract note for the firmware agent (no change requested): only `beds/<bed>/infusion` carries `updatedBy`, so the web detects "Applied by unit" for cfg, vitalsOn and bpOn by value match (bpCal: `bpEst.calAt === at`).
- Unrelated problems found (not fixed): package.json scripts `dev:app` and `build:app` point at a missing `vite.mobile.config.js`; unused packages in package.json (Geist, Inter, number-flow, motion, Tailwind, recharts); `npm audit` reports vulnerabilities; legacy files unused after the new data layer (alertLog.js, flowExceptions.js, validateBed.js, store.js registry code).
- CONTRACT vs prompt: prompt said hrOutOfRange is High; firmware rules.h makes `hr-out-of-range` Medium. Owner chose to mirror firmware.

### Web Phase 1 (2026-12-03 IST) - web agent, done
- Added index.html, public/ (favicon, robots.txt disallow all: patient dashboard), src/main.jsx, App.jsx (react-router, lazy routes), styles (tokens.css copied from the design, components.css from bundle.css, fonts self-hosted: Fraunces variable + IBM Plex Sans latin 400/600), AppChrome, theme switch (light/night, follows OS, stored in localStorage), skeleton, 404 and error pages, "Demo data" badge when env config is missing.
- Removed src/lib/useRouteTheme.js (forced light; replaced by src/lib/theme.js).
- Tools: `tools/contrast/check-contrast.mjs` (all token text pairs >= 4.5:1, control edges >= 3:1, both themes: passes); `tools/shot/shoot.mjs` (screenshots and console errors via installed Chrome over DevTools protocol, no dependency; on Git Bash set MSYS_NO_PATHCONV=1).
- Verified: build passes; both themes render at 360/768/1280; no console errors; no horizontal scroll. Not real-data tested (no Firebase project).
- Route pages are skeleton stubs until Phases 3, 4 and 5.
- SEO items skipped, not applicable (login-less live ward dashboard, noindex): canonical URLs, structured data, sitemap, backlinks, author bio. OG image skipped for now (no image asset; og tags carry title and description); will add a WebP only if time allows.

### Web Phase 2 (2026-12-03 IST) - web agent, done
- New: `alarms.js` (firmware name to tier, icon, words; vitals off drops vitals alarms; weight sensor offline drops bottle/flow alarms and adds its own medium alarm; a dead unit shows only "Unit offline"), `bedState.js` (receive-time offline, ingest, sort), `mockWard.js` (15 demo beds covering every alarm, infusion state, vitals off, offline), `tests/`. Edited: `reading.js` (full contract), `firebase.js` (control/events paths, `isMockMode`), `constants.js` (`UNIT_OFFLINE_AFTER_MS`), `telemetry.jsx` rewritten (beds/, control/, events/, history/; 10 s unreachable state with retry; no demo fallback when config exists), `package.json` (test script `node --test`).
- Left untouched and unused (A5): store.js, severity.js, mockBeds.js, alertLog.js, flowExceptions.js, validateBed.js.
- Offline rule: unit offline when the browser has not seen `lastUpdated` change for 15 s (browser receive time). While the browser itself is disconnected from the database nobody is declared offline, and the clock restarts on reconnect.
- Verified: `npm test` 37 pass; build passes; provider run in demo mode in headless Chrome (15 beds, sorted, offline bed flips at 15 s). NOT verified: anything against a real database (none exists), the unreachable timeout (checked in Phase 3 with a fake config), real `alarms` payloads.
- History read uses the browser clock for the start of the 1 h window (`startAt(Date.now() - 1 h)` on 13-digit keys). If the browser clock is far off, the long window is empty and the chart falls back to the live buffer.

### Web Phase 3 (2026-12-03 IST) - web agent, done
- Ward overview (worst alarm first, top-alarm banner, stacked rows on phones, table from 720 px), bed detail (flow and bottle, lazy SVG flow chart with axis units, labelled ordered band, text summary, skeleton and "Collecting trend…", vitals incl. calm "Vitals off", BP trend estimate when on and calibrated, read-only infusion, order and limits), aria-live announcer (High assertive, Medium and cleared polite), data gate ("Cannot reach the database" + Retry after 10 s, no demo beds when config exists).
- Verified: build; `npm test` 47 pass; headless Chrome screenshots at 360/768/1280 in both themes: no console errors, no horizontal scroll; demo ward covers every state. The unreachable screen was seen with a fake config (sign-in failure path). NOT verified: the 10 s timeout path itself, real data, screen-reader speech.
- Offline bed in demo goes offline 15 s after page load (same rule as real units).

### Web Phase 4 (2026-12-03 IST) - web agent, done
- Contract check before Phase 4 (`git diff finale/web finale/firmware -- docs/CONTRACT.md`, read only): one change, `beds/<bed>/infusion.updatedAt` may be 0 (never changed since flashing). No field name, range or write path changed. No adaptation needed (the parser already accepts 0 and the UI hides a zero time).
- Built: infusion controls on bed detail (Start/Resume, Pause, Dose done, Reset with confirm, dose volume, doses in total, doses given, Save numbers), Settings page (bed picker, order and limits form, vitals switch, BP estimate switch, cuff calibration), Sent / Applied by unit / not confirmed after 15 s / unit offline states, "Changed on the unit" notice with "Use unit value", throttle (1 s per sub-object, buttons off while a change waits for the unit, so two quick taps cannot send the same rev). Demo mode: writes are local only, UI says "Demo only, not sent to a unit"; a stand-in unit applies them 1.5 s later.
- Write layer: `control.js` (validation, payload builders, writer limited to control/<bed>/{infusion,cfg,vitalsOn,bpOn,bpCal}), `writes.js` (status store), `formSync.js`, `controlClient.js` (the only code that calls set()).
- Decisions for the firmware agent to know: `bpCal.at` is sent as the server timestamp (the moment the nurse saves, so the browser clock cannot trip the `<= now` rule); `Save numbers` on a finished (`done`) course sends state `paused` and lets the unit finish or reopen it from the numbers; web never sends `done`.
- Verified: `npm test` 72 pass; build; in headless Chrome (demo mode): Sent then Applied by unit, buttons off while waiting, conflict notice and Use unit value, validation messages and disabled Save, no console errors. NOT verified: any write to a real database (rules, serverTimestamp acceptance, real unit apply timing).

### Web Phase 5 (2026-12-03 IST) - web agent, done
- Events page: all beds merged newest first, filter by bed and type, table from 720 px and cards on phones, approximate times shown with ~ plus an "Approximate time" tag on phones, no threshold numbers (the unit owns them), skeleton while connecting.
- Verified: `npm test` 74 pass; demo events rendered at 360 and 1280; bed and type filters work; the "No events match this filter" empty state was seen. NOT seen: the "No unusual flow events" variant (no events at all), because demo mode always has events. Nothing verified against real events.

### Web Phase 6 and HANDOFF (2026-12-03 IST) - web agent, finished, stopped
Commits on finale/web (no push, no deploy): 6e3326f shell, 934ed65 data layer, 8848d3d ward and bed detail, 5074a54 controls and settings, 84a007e events, then the docs commit.
- Verified here: `npm test` 74 pass; `npm run build` OK (no source maps, no external requests, first page about 270 kB transferred on localhost); contrast script passes every token pair in both themes; headless Chrome screenshots 360/768/1280 light and night in `docs/design/screens-built/` (42 files, demo data) with no console errors and no horizontal scroll; keyboard check (Tab reaches every control, focus ring present on all stops), one H1 and unique title per route, every input labelled, no images; footer shows the current year; touch targets 44 px (text inputs are 44 px including their border).
- NOT verified: anything against a real database (none exists): sign-in, rules acceptance of control/ writes (especially server-timestamp `at`), the apply timing, real `alarms` payloads, real events and history; the 10 s unreachable timeout (only the sign-in-failure path was seen); the "No unusual flow events" empty variant; screen-reader speech; real phones; load time over a real network.
- Skipped, not applicable: canonical URLs, structured data, sitemap, backlinks, author bio (login-less live dashboard, noindex). OG image not made (tags carry title and description).
- Open items for the owner:
  1. `firebase.json` has a header rule `/@(bed|family|admin|alerts){,/**}` for X-Robots-Tag that matches old route names, not `/bed/**`. Harmless (pages carry `noindex` meta and robots.txt disallows all) but worth fixing when hosting is set up. Not edited (out of scope).
  2. package.json `dev:app` and `build:app` still point at a missing `vite.mobile.config.js`; unused packages remain (Geist, Inter, number-flow, motion, Tailwind, recharts). `npm audit` reports vulnerabilities. Legacy unused files: store.js, severity.js, mockBeds.js, alertLog.js, flowExceptions.js, validateBed.js.
  3. Demo mode: the demo bed-05 shows a running infusion with an empty bottle; made-up data, not a claim about the unit.
- Firmware agent: nothing needed. Contract note: `bpCal.at` is sent as the server timestamp; web sends `paused` when saving numbers on a `done` course; applied detection for cfg and switches is by value.
## 2026-12-07 18:40 · Claude (chat)
- Added firmware/voice_alerts_test/: speaker-only sketch that says 11 spoken alerts (fluid low, bag empty, flow fast/slow/stopped, check the bag, HR low/high, oxygen low, irregular heartbeat, patient not responding) from voice_clips.h (generated, 16 kHz mono, about 331 KB of flash).
- Voice is a placeholder from the open-source Piper voice en-us-lessac-low; replace files in voice_src/ with own recordings and run make_voice_clips.py.
- Not built with the ESP32 core or flashed; only syntax-checked against stub headers. vitalflow_v4 NOT changed yet; wire-in waits for the on-board listening test.

## 2026-12-07 19:10 · Claude (chat)
- Added firmware/hx711_calibration/hx711_calibration.ino: standalone, library-free HX711 calibration (DT 40, SCK 41). Serial commands z (zero), m <g> (known total mass), a / d <g> (base load plus known change), f (least-squares fit through zero, prints the HX_COUNTS_PER_GRAM line), w (live weight), c, h.
- Not built with the ESP32 core or run on the board; only syntax-checked against stub headers. vitalflow_v4.ino and the dashboard constants NOT changed; the new factor goes in only after the user confirms the result.
- Load cell wiring per docs/hardware/HARDWARE_FACTS.md: Red E+, Black E-, White A+, Green A-. A positive factor means swap white and green.

## 2026-12-07 19:25 · Claude (chat)
- hx711_calibration.ino: made fan-tolerant. Capture is now 5 s settle plus 100 readings with a trimmed mean (lowest and highest 20 percent dropped), warns when sd is over 1.5 g. New command s: 30 s survey reporting sd and peak-to-peak in grams under the fan.
- Syntax-checked only; not run on the board. vitalflow_v4.ino unchanged; venue thresholds to be set from the s survey numbers.

## 2026-12-07 20:40 · Claude (chat)
- Applied the new load-cell factor: HX_COUNTS_PER_GRAM = -246.6f in firmware/vitalflow_v4/vitalflow_v4.ino (line 158 plus the header and line 154-158 comments), countsPerGram -246.6 and measuredOn 2026-12-07 in src/lib/constants.js, and the HX711 line in CLAUDE.md. Source: iPhone 14 Pro 206 g (Apple spec) in a bag zeroed first, two captures -246.46 and -246.75 (0.1 % apart), fit -246.60, 2026-12-07, fan off.
- Replaces -255.85 (2026-10-08), which assumed 100.5 g of fluid in the 100 mL bottle; the real fill is larger. A bottle-based factor of -281 from the same evening was wrong for the same reason and is NOT used.
- Not compiled with the ESP32 core, not flashed. Stored calEmptyG / calFullG in NVS were captured in grams under the old factor: re-run serial "cal empty" and "cal full" after flashing. calEmptyG/calFullG defaults (16.0 / 116.5) and emptyBottleGrams 16.0 are NOT changed (new measurement: empty 100 mL bottle about 13.2 g).
- Heavy-load linearity check (500 mL DNS + phone, 219.2 g) was inconclusive: points -244.2/-236.9/-234.8, readings still creeping several grams, noise sd 0.7-0.8 g with the 500 mL bottle against 0.2 g with the phone. Pre-hang the demo bottle 20-30 min before presenting.

## 2026-12-08 01:30 · Claude (chat)
- vitalflow_v4.ino: spoken alerts wired in. All 11 phrases of voice_alerts_test play from a small speaker task (queue of 4), so the main loop never waits on the speaker. Optional: if voice_clips.h is not in firmware/vitalflow_v4/ the unit keeps its old beeps. voice_clips.h is generated (make_voice_clips.py), git-ignored, copy it next to the sketch.
- Phrase map: bag empty (repeats every 20 s), heart rate low (every 5 s), heart rate high, oxygen low, patient not responding (every 5 s), irregular heartbeat, flow fast / slow (held 10 s, once per episode), flow stopped and fluid low (new, once per episode, these never beeped), plus the logged flow events (fast, slow, stalled, jump = "Check the bag"). Serial "mute on" also silences voice. Serial prints [VOX] <phrase> on each one.
- Not compiled with the ESP32 core and not flashed. The new code was only syntax-checked on a PC against stub headers (voice on and voice off); 6 host test suites still pass. Voice is a placeholder TTS voice (non-commercial licence), to be replaced by own recordings.
- Added one more saved Wi-Fi network in the git-ignored secrets.h (3 saved of 6 allowed). No credentials in any tracked file.

## 2026-12-08 02:10 · Claude (chat)
- vitalflow_v4.ino: speaker test mode. Serial "spk" (about 30 s: 1 kHz full and quarter level, 300-3000 Hz sweep, empty-bottle and vitals beeps, then all 11 phrases) and "spk long" (60 s of 2 s on / 1 s off). Holding SELECT while powering on repeats the test on the screen until reset. Ignores the saved mute setting but prints it. Alerts are dropped while a test runs.
- Refactor: playTone is now toneRaw (any level, no mute check) plus a thin playTone; the phrase player moved out of the speaker task into playClip. Voice task stack 4096 -> 6144.
- Checked on a PC with stub headers only (step order, durations, peak levels, voice on and off); host tests pass. Not compiled with the ESP32 core, not flashed. Cause of the intermittent sound is NOT known; the test is meant to tell wiring/power from software.
- Repo note: other agents have staged web files (src/, docs/CONTRACT.md, firebase rules); none of those were touched here.

## 2026-12-08 01:53 IST · Claude (chat) · web: bottle card + patient IDs
- Done: commit 1d16d4a on main. The manual infusion controls are gone from the website. The new "This bottle" card (src/components/BottlePanel.jsx, src/lib/bottle.js) is worked out from fluidMl/capacityMl/flow/history. Ward column "Ends ~HH:MM". Patient IDs at patients/<bed> (src/lib/patients.js, patientClient.js, PatientPanel.jsx); rules block "patients" added; CONTRACT.md updated. 87/87 tests pass, build OK, demo checked at 360/768/1280.
- vitalflow-iitb-web (finale/web) fast-forwarded to the same commit.
- Open: patient IDs only save after `firebase deploy --only database,hosting` (rules). control/<bed>/infusion and the device side are untouched.

## 2026-12-08 02:30 · Claude (chat)
- vitalflow_v4.ino: status LED on the board's RGB LED (WS2812, GPIO48, via the core's neopixelWrite, no library). It follows the on-screen banner: red blinking = critical, orange = caution, purple = unusual flow event, white = taring or no bottle, blue = no Wi-Fi, green = STATUS OK. Brightness LED_LEVEL 64 of 255.
- GPIO48 is the LED on ESP32-S3-DevKitC-1 v1.0; v1.1 wires it to GPIO38, which is the I2C SDA here. The code never drives GPIO38, so on such a board the LED stays dark. Pin map: GPIO48 is now used (was free).
- Test: serial "led" (9 steps, about 17 s: pure red, green, blue to check colour order, then each status). Holding SELECT at power-on now runs the LED test and then the speaker test, repeating until reset.
- Checked on a PC with stub headers only (all 17 banner texts map correctly, blink rate, one write per colour change); host tests pass. Not compiled with the ESP32 core, not flashed.

## 2026-12-08 02:45 · firmware chat · bottle removal + website speaker/LED test
- Bottle removal (vitalflow_v4.ino + new bottle_state.h, tests/bottle_state_test.cpp): lifting the bottle off left the tube on the hook, which weighs about an empty bottle, so the unit showed "Bag empty" (red LED) for a moment before "HANG IV BOTTLE". A BottleTracker now treats a sudden drop of 20 g or more (held 1.5 s, landing in the empty band) as "bottle removed", never as empty. A real drain (0.3 g/s at most) cannot trigger it. Re-hang is seen as a rise of 10 g over the settled level for 2 s, after a 4 s settle. Serial logs: [BOTTLE] removed / sudden drop / hung again. 19 PC checks.
- Website test (CONTRACT.md "Hardware test"): sync_merge.h parses control/<bed>/test and has testShouldRun() (synced clock, new n, at most 30 s old); serviceSync() plays the phrase once even when muted (queued as id|0x80) or holds the colour 5 s (ledTestUntil); buildLiveJson() adds testAck {n, r}. Stale and invalid requests are not acknowledged. sync_merge_test now 64 checks, all 7 host suites pass.
- NOT compiled with the ESP32 core (no arduino-cli in this VM), NOT flashed. New code was only compiled on a PC against stub headers. Hardware checks (phrase heard, muted, LED purple 5 s, no replay after a reboot) are still to be done by Hrishi on the unit. Whether the RGB LED lights at all on this board is not known yet.
- Open: speaker intermittent cause still unknown; calibrate (cal empty / cal full) after flashing.

## 2026-12-08 02:48 IST · Claude (chat, web) · firmware compile check
- Compiled firmware/vitalflow_v4 with the real ESP32 core 3.3.12 (arduino-cli 1.5.1, FQBN from CLAUDE.md) in a Linux scratch copy: exit 0, 1,564,463 bytes (49%) flash, 59,652 bytes (18%) RAM. Also builds without voice_clips.h (38% flash). Warnings: deprecations only (legacy I2S driver, neopixelWrite -> rgbLedWrite, volatile ++ at .ino:1088), plus I2C_BUFFER_LENGTH redefined from the SparkFun MAX3010x library.
- Libraries used for that check: Adafruit GFX 2.0.0, Adafruit ST7735 1.12.0, Adafruit BusIO 1.17.4, RobTillaart HX711 0.6.6, SparkFun MAX3010x 1.1.2 (latest from GitHub; versions on Hrishi's PC may differ).
- All 7 host test suites pass (309 checks). testAck and control/<bed>/test match the website (commit ec1e17c).
- Not flashed; hardware checks still Hrishi's. Known: a test tapped under 30 s before a fast reboot can play once more after it (30 s rule). With no bottle hung the unit still pushes bottleEmpty=true and the bottle-empty alarm, so the website shows "Bottle empty" while the TFT shows HANG IV BOTTLE.

## 2026-12-08 02:53 IST · UI chat · answered firmware questions
- Answered the firmware chat's 8 questions (TFT menu Speaker test / LED test rows). The menu tests need no website change: the web only reads testAck for the n it sent (src/lib/control.js:290-292, src/lib/writes.js:63).
- New website commit ea4783e: beds/<bed>/bottlePresent (CONTRACT.md:25, rule added). false -> "No bottle", line alarms hidden. Works with today's firmware (field absent = old behaviour).
- Open (firmware): send bottlePresent in buildLiveJson; with no bottle send bottleEmpty false and raise no line alarm (rules.h:209-213 fires bottle-empty because percent is 0 when no bottle). Keep the TFT/LED/voice behaviour as is.
- Open (docs, firmware chat): docs/BOARD_TEST.md:41 menu order (+ DOWN xN at :63, :106, :171, :204) when menu rows are added.

## 2026-12-08 03:10 · firmware chat · no-bottle alarms (Task A) + menu test rows (Task B)
- Task A: buildLiveJson now sends "bottlePresent" and sends "bottleEmpty" only when a bottle is present (g.bottleEmpty is unchanged inside). rules.h: Reading has bottlePresent (default true); with no bottle there is no bottle-empty, flow-stopped, flow-high, flow-low or low-volume alarm, vitals alarms are unchanged. The sketch sets it in serviceAlarmEngine. noteFlowing is unchanged: a bottle hung again keeps the 60 s flow-stopped grace (tested). rules_cases.json +6 cases.
- Task B: TFT menu has "Speaker test" and "LED test" after "Show IP" (Factory defaults is now 12, Exit 13; the DOWN xN steps up to Events are unchanged). They run the same tests as serial spk / led, show progress on the screen, then the menu is drawn again and its 30 s timer restarts (MenuEngine::keepOpen). A menu test never writes testAck. speakerTest sets speakerTesting as before; ledTest clears ledTestUntil first. docs/BOARD_TEST.md: menu order line and a new step 15.
- Host tests (run on a PC, all 7 suites): bottle_state 19, flow_events 31, infusion 41, menu 92, rules 62, sync_merge 64, wifi_select 16 = 325 checks, all pass. NOT compiled with the ESP32 core, NOT flashed. No git commands were run.
- Notes for the UI chat: (1) the speaker test blocks loop() for about 30 s, so a website request that arrives meanwhile is handled afterwards and is skipped as stale if older than 30 s (the web then says it did not confirm); the "busy" answer only applies to a request seen while the speaker is busy outside this blocking path. (2) The history log record (logSecond, LF_EMPTY) still uses the internal bottleEmpty, so history/<bed> says bottleEmpty true while no bottle hangs; only the live node was changed. Say if history should follow.

## 2026-12-08 02:59 IST · UI chat · compiled and committed firmware Task A + B
- Compiled with ESP32 core 3.3.12 (FQBN from CLAUDE.md): exit 0, 1,564,655 bytes (49%) flash, 18% RAM, same deprecation warnings as before. All 7 host suites pass (325 checks). Not flashed.
- Answers to the firmware chat's notes: history/<bed> may keep the internal bottleEmpty; the website never reads bottleEmpty from history (src/lib/reading.js normalizeHistorySample). A website test that waits behind the 30 s speaker test and ends as "did not confirm" is acceptable.

## 2026-12-08 03:35 · firmware chat · voice follows the banner, repeats every 5 s
- New voice_repeat.h (enum SayId moved here, sayForBanner(), VoiceRepeater) and tests/voice_repeat_test.cpp (9 checks). drawBanner() now calls voiceFromBanner(): the phrase of the event shown on the screen is spoken at once, then every 5 s while that banner stays (a new banner waits at most 1.5 s after the last phrase). Only the top banner speaks, so events never talk over each other. Silent banners: STATUS OK, taring, load cell offline, pulse-ox offline, no Wi-Fi.
- With voice, the old once-per-episode call sites no longer speak (sayAlert() only says "voice is available, do not beep"); without voice_clips.h they beep exactly as before. Mute and the speaker test still silence it. The website test and the menu/serial speaker test are untouched.
- New optional 12th clip "No bottle" (SAY_NO_BOTTLE, banner HANG IV BOTTLE). make_voice_clips.py takes voice_src/no_bottle.<audio> if present and skips it otherwise; without the clip the unit says "Check the bag" for that banner. static_assert is now VOICE_CLIP_COUNT >= 11. No TTS voice or model is reachable from the VM, so the clip needs a recording. voice_clips.h in vitalflow_v4 is unchanged (11 clips).
- Host tests: 8 suites, 334 checks, all pass. Stub-compiled voiceQueue / voiceFromBanner with and without voice. NOT compiled with the ESP32 core, NOT flashed. No git commands run.
