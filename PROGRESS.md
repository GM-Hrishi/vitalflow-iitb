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
