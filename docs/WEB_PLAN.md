# VitalFlow web build: Step 0 report and plan

Folder `vitalflow-iitb-web`, branch `finale/web` (confirmed with pwd and git). Everything below came from reading only. After approval, the first actions are: `npm ci`, `npm run build`, then write this file to `docs/WEB_PLAN.md`, update PROGRESS.md and AGENT_BOARD.md, then STOP and wait for "go".

Decisions already made by you in this session: **(D1) mirror firmware alarm tiers**, **(D2) bed list discovered from `beds/` keys, no registry, no patient ID**.

## OWNER DECISION (supersedes "wait for go"): run Phases 1 to 6, stop after Phase 6
Amendments, binding:
1. A1 to A10 approved, incl. A5 and A6. Only new dependency: `@fontsource/ibm-plex-sans`. Leave other packages and the `dev:app`/`build:app` scripts alone; list both as unrelated problems on AGENT_BOARD.md.
2. Before Phase 4: run `git diff finale/web finale/firmware -- docs/CONTRACT.md` (read-only, nothing else in the sibling folder). If the contract changed, list differences on AGENT_BOARD.md; adapt only where a field name, range or write path changed, else tell the owner and continue.
3. Chart (hand-drawn SVG): axis labels with units, labelled prescribed band, screen-reader text summary (latest, min, max over the window), skeleton, "Collecting trend..." state.
4. Never fall back to mock data silently. Mock mode only when env values are missing, always with the "Demo data" badge. Env present but database unreachable for 10 s: clear "Cannot reach the database" state with a Retry button, no demo beds.
5. Mock mode: control writes are local-only and the UI says "Demo only, not sent to a unit".
6. Everything else as in the prompt. One commit per phase with the exact messages; no push; no attribution lines.

## 1 Build result
Measured 2026-12-03: `npm ci` OK (npm audit reports vulnerabilities, not addressed). `npm run build` FAILS with `UNRESOLVED_ENTRY: Cannot resolve entry module index.html`. Fixed in Phase 1.
(Prediction made before running: build fails, no index.html. Confirmed.)

## 2 File inventory
| File | What it does | Fate |
|---|---|---|
| `src/lib/firebase.js` | Init app, auth, RTDB from `import.meta.env`; anonymous sign-in; lazy Firestore | Extend: add `control` and `events` paths, `isMockMode` |
| `src/lib/telemetry.jsx` | Provider: registry beds + simulator + `beds/` + `history/` into one list | Rewrite: bed list from `beds/` keys, receive-time offline clock, control and events subscriptions, mock mode |
| `src/lib/store.js` | localStorage bed registry, settings, acks | Replace with a tiny theme store. Registry code becomes unused (D2) |
| `src/lib/reading.js` | Normalise a `beds/<id>` node, bound ranges, derive dropsPerMin | Extend: infusion, cfg, alarms, vitalsOn, bpOn, bpEst, wifiSsid, rssi, signal "off" |
| `src/lib/severity.js` | Client-derived alerts (HR, flow, volume), channel, sort | Replace alert derivation with firmware `alarms` mapping; keep sort idea; offline from receive time |
| `src/lib/constants.js` | Pin map, thresholds, `SENSOR_STALE_AFTER_MS` 15 s, severity rank | Keep; remove nothing; add `UNIT_OFFLINE_MS` use |
| `src/lib/derive.js` | formatDuration, remainingMl, timeToEmptyMs | Keep, reuse |
| `src/lib/flowHistory.js` | In-browser reading buffer, merge of logged history, `chartPoints` | Keep, reuse for the chart |
| `src/lib/mockBeds.js` | Old-shape simulator and demo ward | Rewrite as static contract-shaped mock beds |
| `src/lib/sanitize.js` | sanitizeText/Key/Number | Keep, reuse for form input |
| `src/lib/usePageMeta.js` | Per-route title, description, OG | Keep (index.html needs the matching meta tags) |
| `src/lib/toast.js` | One toast at a time | Keep, reuse for write feedback |
| `src/lib/useRouteTheme.js` | Forces light theme | Replace: light/night switch |
| `src/lib/types.js` | JSDoc typedefs | Extend |
| `src/lib/alertLog.js`, `flowExceptions.js`, `validateBed.js` | Old-contract alert log, client-derived flow exceptions, bed registry form | Unused after D2. Left untouched, not imported; listed on the board |
| `src/config/vitals.js` | HR/SpO2 registry, missing-value text by `signal` | Extend: add "off" placeholder; drop settings-store coupling |
| `firebase.json` | Hosting (dist, SPA rewrite, security headers) | Check only; do not deploy |
| `.env.example` | VITE_FIREBASE_* names | Keep; BEDS_PATH stays |

Gaps in the repo found along the way: no `.env.local`, no `public/`, no favicon, no robots.txt, no 404. `@fontsource-variable/fraunces` is installed but **IBM Plex Sans is not** (design needs it). Geist, Inter, number-flow, motion and Tailwind are installed but the design system is plain CSS tokens; I will not import them.

## 3 Contract gap table
Key: OK = handled in src/lib, CHG = needs change, MISS = missing.

**beds/<bed>**
| Field | Status | Note |
|---|---|---|
| `bed` | CHG | Used for the bed name; reading.js uses `label` |
| `weightGrams`, `flowRateMlPerHr`, `bottlePercentRemaining`, `bottleEmpty`, `backlog`, `fluidMl`, `capacityMl` | OK | Range-checked already |
| `lastUpdated` | CHG | Offline must use browser receive time, not `now - lastUpdated` (current `isSensorOnline` compares device and browser clocks) |
| `sensorOnline` | CHG | Currently folded into "unit offline"; must mean load cell only |
| `wifi` (legacy) | OK | Ignored |
| `finger` | OK | |
| `signal` | CHG | Add `"off"` |
| `heartRate`, `spo2` | OK | Must be hidden when vitals off |
| `rhythm`, `irregularProb`, `hrLow`, `hrHigh`, `baselinePct`, `hrOutOfRange`, `unresponsive`, `unresponsiveWhy` | OK | hrLow/hrHigh already only kept as a valid pair |
| `cfg` {rxMlHr, devPct, lowPct, volumeMl} | MISS | Needed for forms and flow band |
| `alarms` (array of names) | MISS | Absent when empty |
| `ip` | MISS | Not shown (not needed) |
| `infusion` {state, elapsedSec, startedAt, doseVolumeMl, dosesTotal, dosesDone, rev, updatedAt, updatedBy} | MISS | |
| `vitalsOn`, `bpOn` | MISS | |
| `bpEst` {sys, dia, calAt, experimental} | MISS | Only when bpOn and calibrated |
| `wifiSsid`, `rssi` | MISS | |
| `dropsPerMin` | OK | Derived at 20 gtt/mL |

**control/<bed>** (all MISS: no write layer exists)
`infusion` {state idle|running|paused, doseVolumeMl 1-2000, dosesTotal 1-99, dosesDone 0..total, rev, updatedAt, updatedBy "web"}; `cfg` {rxMlHr 0-999, devPct 5-80, lowPct 1-50, volumeMl 50-5000}; `vitalsOn` {v}; `bpOn` {v}; `bpCal` {sys 70-250 > dia 40-150, at}. Each with `updatedAt` (server timestamp) and `updatedBy: "web"`.

**events/<bed>/<13-digit ms>**: MISS (type fast|slow|stalled|jump, durationS, peakFlow?, expectedFlow?, approxTime?).
**history/<bed>**: OK (subscription and merge exist; window is 2 h, chart shows 1 h).

Contract points to flag, none that change a write path:
1. Only `infusion` carries `updatedBy` in `beds/`. For cfg, vitalsOn, bpOn "Applied by unit" can only be detected by the value matching what was sent (bpCal: `bpEst.calAt === at`). If the value was already equal, "Applied" shows at once. I will say so on the board.
2. `rev` rule: web sends read-rev + 1 from `beds/<bed>/infusion`. A web "Dose done" while the course is `done` is disabled (device ignores Start while done; Reset first).
3. Design README "stale after 60 s" is dropped; your 15 s offline rule wins.
4. README "proposed triggers" (events open = alarm, hrLow/hrHigh = High) are superseded by D1.

## 4 Alarm mapping (from `rules.h` `alarmKindName`; D1 applied)
Banner and row show tier icon (triangle High, circle Medium), the word "High"/"Medium", and a kind icon from `bundle.css`.
| Firmware name | Tier | Kind icon | Words shown |
|---|---|---|---|
| `patient-unresponsive` | High | heart | Possible unresponsive patient |
| `hr-low` | High | heart | Low heart rate |
| `bottle-empty` | High | drop | Bottle empty |
| `flow-stopped` | High | stalled | Flow stopped |
| `hr-high` | Medium | heart | High heart rate |
| `irregular-rhythm` | Medium | heart | Irregular heartbeat |
| `hr-out-of-range` | Medium | heart | Heart rate outside this patient's range |
| `flow-high` | Medium | fast | Flow too fast |
| `flow-low` | Medium | slow | Flow too slow |
| `low-volume` | Medium | drop | Low volume |
| (web-derived) unit offline | Medium (technical) | offline | Unit offline |
| (web-derived) `sensorOnline:false` | Medium | offline | Weight sensor offline |
| unknown name | Medium | info | Shown verbatim as text, never dropped |

Notes: "sudden jump" has no alarm kind; it appears only as an event. Your prompt's "hrOutOfRange = High" is overridden by D1 (firmware: Medium). SpO2, BP, rhythm probability never alarm on their own. Offline bed shows no stale numbers dressed as live, only the Offline state and last-seen time. Reduced motion: lamp steady plus 4 px bottom rule, word and icon stay. `aria-live="polite"` for Medium changes, `assertive` for new High.

## 5 Design inventory
Present: `docs/design/VitalFlow/` with README.md, tokens.css, tokens.json, manifest.json, api/tokens.md, api/components/*.md (16), components/bundle.css (33 KB, tokens plus all component classes plus 29 mask icons), and 16 component folders with README and preview.html: AlarmBanner, AppChrome, BedRow, BottleLevel, Button, Cover, Field, FlowBand, Notes, PriorityLamp, Segmented, Skeleton, StatusTag, Stepper, Switch, SyncStatus, VitalReadout. Also `finale-screens.html` (2.6 MB, 112 lines, not to be read whole; will be gitignored), `vitalflow-local-page.html`, `vitalflow-tft-spec.json` (firmware, unused).
Missing or thin: component READMEs say "see preview source", so markup comes from each `preview.html`. **No chart component** (FlowBand is the prescribed-band element; the line chart is mine). No Dialog or tabs component. No events-list component (BedRow plus StatusTag will carry it). No fonts in the design folder (self-host via fontsource). No favicon or OG image.

## 6 Proposed structure
```
index.html                 meta, OG, favicon links, theme init script (no flash)
public/ favicon.svg, robots.txt, og.webp (only image, WebP)
src/main.jsx, src/App.jsx  router, lazy routes, error boundary
src/styles/ tokens.css (copied from design), components.css (from bundle.css), fonts.css
src/components/ AppChrome, ThemeSwitch, AlarmBanner, PriorityLamp, BedRow, VitalReadout, BottleLevel,
                InfusionPanel, SyncStatus, Field, Stepper, Switch, Skeleton, Notes, FlowChart (lazy)
src/routes/ Ward.jsx (/), Bed.jsx (/bed/:id), Events.jsx (/events), Settings.jsx (/settings), NotFound.jsx
src/lib/ alarms.js (name -> tier, pure), unitState.js (offline, vitals off, pure), control.js
         (validation, payload builders, write + sync status), plus the edited files above
tests/ *.test.mjs run with node --test (Node 24 built-in; no dependency)
docs/ WEB_PLAN.md, WEB_TEST.md, design/screens-built/
```
Routes: `/` ward overview, `/bed/:id` detail with infusion controls, `/settings` per-bed device settings via a bed picker (cfg, vitals, BP, cuff calibration), `/events` events log with bed filter, `*` 404. Tabs per the design: Ward, Events, Settings. Pure logic files import nothing from `import.meta.env` or JSX so node can test them.
Charting: small hand-written SVG line chart (prescribed band from `cfg.rxMlHr` and `devPct`), lazy-loaded, no recharts import; keeps the first load small. Fonts: add `@fontsource/ibm-plex-sans` (variable not needed: 400 and 600 only), Fraunces variable already present with SOFT/WONK axes limited. Hosting: `firebase.json` already rewrites to index.html; no deploy.

## 7 Assumptions and questions
- A1 No patient ID or name anywhere; bed title is "Bed 01" from the id (D2; contract has none).
- A2 Offline = browser has not seen `lastUpdated` change for 15 s (timer on receive time). Before the first reading a bed shows its skeleton, then "Waiting for unit".
- A3 Alarm tiers from the device `alarms` array only; web adds only the Offline and Weight-sensor-offline states. In mock mode the mock beds carry `alarms` too.
- A4 No test framework: `node --test` plain scripts. No Playwright; for screenshots I use the already-installed Chrome/Edge in headless mode via its own CLI, nothing added to package.json. If that fails: "not verified visually".
- A5 Legacy files (registry, alertLog, flowExceptions, validateBed) stay in the repo untouched and unimported; removing is a later cleanup, not tonight.
- A6 Unused fonts and libs in package.json (Geist, Inter, number-flow, motion, Tailwind, recharts) are not removed; only new dependency: `@fontsource/ibm-plex-sans` (design system requires Plex; self-hosted). I will say so on the board. Say if you want the unused ones dropped.
- A7 Mock mode when any required `VITE_FIREBASE_*` is missing: static mock beds covering idle, running, paused, done, each alarm, vitals off, offline; "Demo data" badge; control writes in mock mode are local-only and the UI says so. Nothing is claimed as real-data tested.
- A8 Write feedback "Applied by unit" for cfg/vitals/BP uses value match (see section 3 note 1).
- A9 Theme: follows `prefers-color-scheme`, stored choice in localStorage, switch in the top bar.
- A10 Alarm sound is out of scope (the unit has the speaker).
Questions left: none blocking. A6 and A5 are choices I will make unless you object at "go".

## 8 Time and risks (tonight to Sat 12:00 IST freeze)
| Phase | Estimate | Main risk |
|---|---|---|
| 1 shell, tokens, theme, fonts, 404, error, mock badge | 60 to 75 min | Build is currently broken (no entry); contrast checks on every token pair in both themes |
| 2 live data layer, alarms, offline, tests | 75 to 90 min | Receive-time offline logic and mock/real switch; keep pure so tests run in node |
| 3 ward overview and bed detail, chart | 2 to 2.5 h | Largest UI piece; 360 px density; no layout shift while data loads |
| 4 controls and sync feedback | 90 min | Conflict notice while typing; rev handling; only `control/` writes, never real-DB tested |
| 5 events log | 30 to 40 min | Small; cut first |
| 6 screenshots, WEB_TEST, README, handoff | 45 to 60 min | Headless screenshots may not work |
Total about 7 to 8 h. Cut order: Phase 5, then history-based long chart window, then cuff calibration form. Never cut alarms, validation, offline and vitals-off states.
Cannot be verified tonight: anything against the real Firebase project (it does not exist yet), real-device timing (about 5 s apply), real `alarms` payloads, deployed hosting.

## Verification approach (per phase)
`npm run build` after each phase; `node --test tests/` for alarms, offline, stale, vitals off, validation ranges, and write payloads (assert only `control/<bed>/...` paths, whole sub-objects, rev+1, `updatedBy: "web"`, no `elapsedSec`/`startedAt`, never `done`); console-error check and screenshots at 360/768/1280 in both themes via headless Chrome; contrast ratios computed by script from tokens.css; keyboard pass by Tab order review. Report only what was run.

## Guardrails restated
No push, no firebase CLI, no flashing, no firmware/ or firebase/ edits, no secrets, nothing in `..\vitalflow-iitb`, no force git operations. Commits carry no Claude attribution per CLAUDE.md (this overrides the session's attribution reminder).
