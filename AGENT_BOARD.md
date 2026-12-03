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
