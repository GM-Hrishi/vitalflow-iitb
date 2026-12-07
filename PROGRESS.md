# Progress checkpoint

Resume from the last line marked DONE. Update after each completed step.

- DONE 2026-12-03 repo scaffold and snapshot committed locally.
- NEXT firmware: Wi-Fi menu with multiple saved networks; infusion fields and timer; vitals toggle; unusual-flow detection; experimental BP estimate (off by default).
- NEXT web: apply the delivered UI design on top of `src/lib`; infusion fields; sync with device (last write wins); unusual-flow report.
- Cut line: Sat 5 Dec noon. Anything failing its test is switched off, not shipped half-working.

## Firmware (branch finale/firmware; amendments in AGENT_BOARD.md 2026-12-03 13:24 IST are binding)
- DONE Step 0 baseline 2026-12-03 (no commit; base c8d9137): menu_test 29/0, rules_test 55/0, compile OK 1,186,211 B / 56,300 B. Waiting for owner "go".
- DONE Phase 1 contract and secrets 2026-12-03, commit b867d56.
- DONE Phase 2 infusion timer, dose fields, TFT screens 2026-12-03 (PC tests + compile), commit 43aa76c. Board test deferred (amendment 5 revised): see docs/BOARD_TEST.md.
- DONE Phase 3 Wi-Fi list with saved networks 2026-12-03 (PC tests + compile, not on board), commit a5cc570.
- DONE Phase 4 two-way sync 2026-12-03 (PC tests + compile only; NEVER run against real Firebase), commit b16c7a4.
- DONE Phase 5 vitals toggle 2026-12-03 (PC tests + compile only), commit 0d0a988.
- DONE Phase 6 unusual flow events 2026-12-03 (PC tests + compile only), commit 53d60c5.
- NOT STARTED Phase 7 BP estimate (owner: stop after Phase 6; flag 0 until 2-6 pass on the board; STOP for model OK).
- Priority if short on time: 2, 3+4, 5, 6, 7.
- DONE docs/BOARD_TEST.md: per-phase board checklist (flash order 2, 3, 4, 5, 6). NEXT: owner board test; then Phase 7 only on owner OK.

## Web (branch finale/web; plan in docs/WEB_PLAN.md)
- DONE Step 0 2026-12-03 22:15 IST: baseline `npm ci` OK, `npm run build` fails (no index.html). Owner said go for Phases 1 to 6.
- DONE Phase 1 app shell 2026-12-03 (build OK, contrast script passes both themes, headless Chrome screenshots 360/768/1280 light+night, no console errors). Commit 6e3326f.
- DONE Phase 2 live data layer 2026-12-03 (build OK; npm test 37 pass: every alarm tier, vitals off, offline at 15 s on browser receive time, stale data, clock skew, browser disconnected, ingest, demo ward). Demo mode checked in headless Chrome. Not tested against real Firebase. Commit 934ed65.
- DONE Phase 3 ward overview and bed detail 2026-12-03 (build OK, npm test 47 pass, demo beds cover idle/running/paused/done, every alarm, vitals off, offline; screenshots 360/768/1280 light+night, no console errors; unreachable state checked with a fake config). Commit 8848d3d.
- DONE Phase 4 controls 2026-12-03 (npm test 72 pass: every range edge, write payloads only under control/, whole sub-objects, rev+1, updatedBy web, throttle, sent/applied logic, typing conflict; controls driven in headless Chrome in demo mode). Commit 5074a54.
- DONE Phase 5 events log 2026-12-03 (npm test 74 pass; demo events render in table and cards, approximate time ~ shown, filter-empty state seen). Commit 84a007e.
- DONE Phase 6 docs and handoff 2026-12-03 (screenshots 42 files in docs/design/screens-built, keyboard/touch/semantics script, docs/WEB_TEST.md, README). Commit hash: git log (message "docs: web test checklist and handoff").
- NEXT: nothing queued. Owner: create the Firebase project, then run docs/WEB_TEST.md.
## Hardware bring-up (branch finale/firmware)
- DONE 2026-12-05 pins matched to the built stripboard (TFT RST 5 / DC 6, buttons UP 4 / DOWN 42 / SELECT 2), commit 867674e. Hardware test sketches: all_hw_test, button_tft_test, hw_menu_test, commits 0a0ffb2 and adda0f6.
- DONE 2026-12-07 second saved Wi-Fi network (iPhone hotspot) in the git-ignored secrets.h. Not committed: credentials stay out of the repo.
- DONE 2026-12-07 speaker_test (I2S, MAX98357A on 20/21/47): works on the board per the owner.
- DONE 2026-12-07 voice_alerts_test: 11 spoken alerts, placeholder Piper voice (en-us-lessac-low), syntax-checked only. NOT yet approved after listening on the board; vitalflow_v4 does NOT use it yet.
- DONE 2026-12-07 hx711_calibration sketch, run on the board with the load cell attached (white = A+, green = A-): known-mass factor -246.6 counts/g (iPhone 14 Pro 206 g in a bag, 0.1 % between captures). Applied to vitalflow_v4.ino line 158 and src/lib/constants.js. Details in docs/hardware/DRIPTRACE_FACTS.md section 7.
- NEXT flash vitalflow_v4 with the new factor (not compiled with the ESP32 core or flashed since the change), then serial `cal empty` / `cal full` with the demo bottle: the stored NVS values date from the old factor.
- NEXT pre-hang the demo bottle 20-30 min before presenting (readings creep several grams after a load goes on). Check flow_estimate.h against the 500 mL bottle's noise (sd 0.7-0.8 g, 3-4 g peak-to-peak with the phone beside it).
- NEXT only if approved after listening: wire the spoken alerts into vitalflow_v4 (about 331 KB flash; playback blocks the loop for up to about 1.4 s).
