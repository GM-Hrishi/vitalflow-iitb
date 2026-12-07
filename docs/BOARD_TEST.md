# Board test checklist (Phases 2-6)

Every phase below was verified **only** with PC tests and a compile (2026-12-03). Nothing has run on the board, and nothing in Phase 4 has touched the real Firebase database. Test in this order, one commit at a time, and stop at the first phase that fails: later phases build on earlier ones.

| Order | Phase | Commit | What it adds |
|---|---|---|---|
| 1 | 2 | `43aa76c` | Infusion timer, dose fields, scrolling menu, long OK = Back, Home footer |
| 2 | 3 | `a5cc570` | Wi-Fi screen, several saved networks, faster boot with no Wi-Fi |
| 3 | 4 | `b16c7a4` | Sync with the website (`control/<bed>` -> device, infusion in `beds/<bed>`) |
| 4 | 5 | `0d0a988` | Vitals on/off |
| 5 | 6 | `53d60c5` | Unusual flow events. **Also moves the flow estimator into `flow_estimate.h`** |

## How to flash one phase

Your real `secrets.h` is git-ignored, so it stays in `firmware/vitalflow_v4/` across checkouts. For Phases 3-6 it needs the new format (`SECRETS_HAS_WIFI_NETS`, `WIFI_NETS`, `DATABASE_URL`; see `secrets.example.h`). For the Phase 3 tests, list at least two networks, for example the ward router and a phone hotspot.

**First copy this checklist out of the repo**: checking out an older commit removes `docs/BOARD_TEST.md` from the folder.

```
git show finale/firmware:docs/BOARD_TEST.md > ../BOARD_TEST.md
```

In Git Bash, from the repo root (the working tree must be clean):

```
git checkout 43aa76c          # the commit from the table
"$LOCALAPPDATA/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe" compile --upload -p COM3 \
  --fqbn "esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,CDCOnBoot=default,UploadMode=default" \
  --config-file "C:\Users\G M HRISHI\.arduinoIDE\arduino-cli.yaml" firmware/vitalflow_v4
git checkout finale/firmware  # when done
```

Serial monitor: COM3, 115200 baud, line ending "Newline". The Arduino IDE serial monitor works.

**Buttons.** UP = GPIO4, DOWN = GPIO42, OK = SELECT (GPIO2).
- A **short OK** (under 1.5 s) acts when you **release** it.
- **Holding OK** fires at 1.5 s while you are still holding it:
  - on Home it opens the menu;
  - inside the menu it is **Back**, and any value being edited is thrown away.

**Menu order.** 0 Rate mL/hr, 1 Tolerance, 2 Low volume, 3 Bottle, 4 Infusion, 5 Wi-Fi, 6 Vitals, 7 BP estimate (exp), 8 Events, 9 Show IP, 10 Speaker test, 11 LED test, 12 Factory defaults, 13 Exit. Eight rows fit on the screen, so the list scrolls. "DOWN x4" below means four short presses of DOWN from Rate.

---

## 1. Phase 2: infusion timer and TFT screens (`43aa76c`)

Wi-Fi is not needed.

1. **Boot.**
   - Serial shows `Infusion loaded: state=idle elapsed=0s dose=100mL doses=0/1 rev=0 startedAt=0`.
   - The Home footer (the grey line above the banner) shows `T 00:00:00  D 0/1`. The IP is no longer there.
2. **Open and scroll the menu.**
   - Hold OK for 1.5 s: the menu opens on Rate.
   - Press DOWN 8 times: the list scrolls one row per press after the 8th row.
   - Keep pressing DOWN past Exit: it wraps to Rate.
   - Press UP on Rate: it jumps to Exit.
3. **Back throws an edit away.**
   - Go to Rate and short OK (the row turns yellow). Press UP twice, then hold OK.
   - Expect: back on the list, the old value is kept, and serial prints no `Setting saved` line.
   - Hold OK on the list: you are back on Home.
4. **Short OK on release.** Open Rate with a short OK. Nothing happens while you hold the button; the edit opens when you let go.
5. **Infusion screen.**
   - Open the menu, DOWN x4 (Infusion), short OK. The top line shows `idle  00:00:00`.
   - Short OK on Start: the line turns green and counts. Serial prints `Infusion saved: state=running ...`.
   - Short OK again: Pause (yellow), and serial prints `state=paused`.
6. **Doses.**
   - On Doses total, short OK, UP twice (3), short OK. Serial shows `doses=0/3`.
   - On "Dose done +1", short OK three times.
   - After the third press: state `done`, the timer stops, and the top row reads "Course done". Serial shows `state=done`.
7. **Reset.**
   - On Reset course, short OK. The screen asks with NO selected; short OK keeps the course unchanged.
   - Do it again, press UP to YES, short OK. Expect `idle  00:00:00`, and the footer shows `D 0/3`.
8. **Dose volume.**
   - On Dose volume, short OK, then hold UP: the value climbs in steps of 10. Short OK to save.
   - Serial shows `dose=<new>mL`.
9. **Reboot while running.**
   - Start the course, wait at least 40 s, press RST.
   - Serial shows `Infusion loaded: state=paused ... (restored paused: Press Start)`.
   - The Home footer alternates every 2 s between `T hh:mm:ss  D n/m` and `Paused - Press Start`.
   - The restored elapsed time is within 30 s of the real time.
10. **Reboot while paused.** Pause, then press RST at once. The elapsed time is exact (a state change is saved immediately).
11. **Timeout.**
    - Start the course, open the Infusion screen and touch nothing for 30 s.
    - The unit goes back to Home and the footer timer keeps counting.
12. **Factory defaults.** Run it with YES. The settings go back to defaults; `inf show` shows the course unchanged.
13. **Alarms stay live.**
    - With the menu open, type `sim regular`. The banner below the menu keeps updating, and a `STAT` line prints every 5 s.
    - Type `sim off`.
14. `inf show` prints the course state at any time.
15. **Speaker test and LED test rows.** Open the menu and press DOWN 10 times from Rate.
    - OK on Speaker test: the screen shows "SPEAKER TEST 1/16 ..." and steps through the beeps and the 11 phrases (about 30 s). The unit's own alarm sounds are paused meanwhile, so do not run it with a patient attached. Afterwards the menu is back with Speaker test selected. Serial prints `[SPK] ...`.
    - OK on LED test: the screen shows "LED TEST 1/9 ..." and the board LED goes red, green, blue, red blinking, orange, purple, white, blue, green (about 17 s). Afterwards the menu is back. Serial prints `[LED] ...`.
    - The menu does not close by itself right after a test (its 30 s timer restarts).
    - A test started here is never reported to the website (no `testAck`).

## 2. Phase 3: Wi-Fi list with saved networks (`a5cc570`)

Before you start: `secrets.h` in the new format with 2+ saved networks.

1. **Boot with a saved network in range.**
   - Serial shows these lines:
     - `WiFi: 2 saved network(s), last good ''`
     - `WiFi scan: N networks, M listed`
     - `WiFi: joining <ssid> (boot)`
     - `WiFi connected ...`
   - A few seconds later serial shows `WiFi: last good network is now <ssid>`.
2. **Boot with no saved network in range** (switch the router and the hotspot off).
   - Serial shows `WiFi: no saved network in range, trying <ssid> anyway`.
   - There is no 15 s wait: Home appears right after the scan. Time it; it should be faster than Phase 2.
   - Turn one network back on: within about 30 s serial shows `WiFi: joining <ssid> (auto)` and the device connects.
3. **Wi-Fi screen.** Menu, DOWN x5 (Wi-Fi), short OK.
   - Line 1 shows `WiFi <ssid> <rssi>dBm` (green).
   - Line 2 shows `Cloud OK` (green) when pushes succeed.
   - The rows show:
     - `>` on the network the device is joined to;
     - a tick on saved networks;
     - a lock on secured networks;
     - 1-4 signal bars.
   - Saved networks are listed first. The last row is "Scan again".
4. **Scan again.** The last row reads "Scanning..." and the list refreshes.
5. **Join a saved network.**
   - Short OK on the other saved network. Line 1 shows `Joining / <ssid>...`.
   - Serial shows `WiFi: joining <ssid> (manual pick)`, and within a few seconds the `>` moves to it.
6. **Unsaved secured network.** Short OK on one. The screen shows `Not saved - add in` / `secrets.h and reflash` for 4 s, and nothing changes.
7. **Unsaved open network** (if there is one, e.g. a phone hotspot with no password). Short OK on it: the device joins it.
8. **Captive portal or no internet** (optional: a hotspot with mobile data off). Line 1 stays green, and line 2 changes to `Cloud: no reply`.
9. **Remember the last good network.** Reboot. Serial shows `last good '<ssid>'`, and the device joins that network first if it is in range.
10. **Hotspot still works.** A phone on `VitalFlow-bed-01` can open http://192.168.4.1. During a scan the page may stall briefly; that is expected.

## 3. Phase 4: two-way sync (`b16c7a4`)

**Before flashing, delete `control/bed-01`** in the Firebase console (Realtime Database > Data). A freshly flashed unit has never stamped anything, so any old entry there wins on the first sync. A leftover `"state":"running"` would start a course by itself.

You can write test data with curl in Git Bash, using the database URL and secret from your `secrets.h`. `{".sv":"timestamp"}` asks Firebase to fill in the server time, like `ServerValue.TIMESTAMP` on the website.

```
DB="https://<your-db>.firebasedatabase.app"; S="<DATABASE_SECRET>"
curl -s "$DB/beds/bed-01/infusion.json?auth=$S"   # read rev first
curl -s -X PUT "$DB/control/bed-01/infusion.json?auth=$S" -d '{"state":"running","doseVolumeMl":250,"dosesTotal":3,"dosesDone":0,"rev":<rev+1>,"updatedAt":{".sv":"timestamp"},"updatedBy":"web"}'
curl -s -X PUT "$DB/control/bed-01/cfg.json?auth=$S" -d '{"rxMlHr":120,"devPct":20,"lowPct":15,"volumeMl":500,"updatedAt":{".sv":"timestamp"},"updatedBy":"web"}'
```

In the console instead: paste a whole object with a literal 13-digit `updatedAt`. Get one from `Date.now()` in any browser console.

1. **Mirror.**
   - `beds/bed-01` gains `infusion` {state, elapsedSec, startedAt, doseVolumeMl, dosesTotal, dosesDone, rev, updatedAt, updatedBy}, plus `wifiSsid` and `rssi`.
   - `elapsedSec` counts while running.
   - Serial shows `control GET -> 200`. Before the first web write it shows `-> 200` with a `null` body; that is fine.
2. **Web start.**
   - PUT the infusion object above. Within about 5 s:
     - serial shows `Infusion from web: state=running elapsed=0s dose=250mL doses=0/3 rev=<rev+1> ...`;
     - the TFT footer counts;
     - `beds/bed-01/infusion` shows `updatedBy:"web"` and the new rev.
3. **Device wins later.** Pause on the TFT. `beds` shows `paused`, `updatedBy:"device"`, and rev +1. The old control entry is **not** applied again.
4. **Web settings.**
   - PUT the cfg object. Serial shows `Setting from web: rxMlHr=120`, then `devPct`, `lowPct` and `volumeMl`.
   - Menu Rate shows 120.
5. **Hold while editing.**
   - Open Rate on the TFT, so its value is yellow, then PUT cfg with `rxMlHr:200`. Nothing changes while the edit is open.
   - Hold OK (Back): now 200 is applied.
   - Repeat, but this time confirm a new value on the TFT **after** the PUT: your TFT value wins.
6. **Reset from the web.** PUT infusion with `"state":"idle"` and rev+1. The course resets: idle, `00:00:00`, doses 0.
7. **Invalid data is ignored.**
   - PUT infusion with `"dosesTotal":500`. Serial shows `control/infusion ignored: missing or out-of-range field` once.
   - Nothing changes.
8. **`sync status`** prints the local and remote rev and updatedAt for the infusion, cfg (and vitals from Phase 5).
9. **Offline.**
   - Switch the Wi-Fi off. Change the dose on the TFT and start the course. While still offline, PUT a cfg change.
   - Switch the Wi-Fi back on. Within about 30 s plus 5 s:
     - `beds` shows the TFT changes;
     - the web cfg is applied.
10. **Reboot after a web change.** After step 2, press RST. The course comes back paused ("Press Start"). The old `control` entry is not applied again: `sync status` shows a local infusion updatedAt equal to or newer than the remote one.

## 4. Phase 5: vitals on/off (`0d0a988`)

1. **Switch off.** Menu, DOWN x6 (Vitals, shows `on`), short OK.
   - The screen asks "Turn vitals OFF?" with NO selected. UP to YES, short OK.
   - Serial shows `Vitals OFF (TFT)` and `MAX30102 switched off (vitals off).`
   - **The sensor's red LED goes dark.**
2. **While off.**
   - The HR and SpO2 rows show grey `off`, and there is no PULSE-OX OFFLINE banner.
   - `beds/bed-01` has `vitalsOn:false`, `signal:"off"`, `finger:false`, and no `heartRate` or `spo2`.
   - `sim regular|irregular|unresponsive` do nothing while vitals are off.
3. **Switch on.** Same steps: "Turn vitals ON?" > YES.
   - Serial shows `MAX30102 online.` and the LED lights again.
   - With a finger on the sensor, HR and SpO2 come back.
4. **Survives a reboot.** Switch off, then press RST. Serial shows `Vitals are OFF (...)` and the rows still read `off`.
5. **Serial.** `vitals on` / `vitals off` work the same way.
6. **Web.** This needs Phase 4 working.
   - `curl -s -X PUT "$DB/control/bed-01/vitalsOn.json?auth=$S" -d '{"v":false,"updatedAt":{".sv":"timestamp"},"updatedBy":"web"}'`
   - Within about 5 s serial shows `Vitals OFF (web)`.

## 5. Phase 6: unusual flow events (`53d60c5`)

**This build also moves the flow estimator** into `flow_estimate.h`. The code is unchanged, but check it first:

1. **Flow reading unchanged.** Drain the same bottle at the same clamp setting as with Phase 5. The Flow row (mL/min) and the FLOW STOPPED / ABOVE / BELOW alarms should behave as before. If not, stop and report: the move is the first suspect.
2. **Set an order.** Menu > Rate mL/hr: 100, short OK. fast/slow need an order.
3. **Fast.**
   - Type `flow sim fast`. Serial shows `flow sim fast: event after 60 s`.
   - After about 60 s:
     - serial shows `Unusual flow: fast (60s, flow 200.0 mL/hr, order 100) [simulated]`;
     - two mid beeps;
     - the banner reads `Unusual flow: fast` for 60 s, unless a more urgent banner is showing.
   - Type `flow sim off`.
4. **Slow.** `flow sim slow` gives the same, with `slow`, after 60 s. Then `flow sim off`.
5. **Stalled.** `flow sim stall` gives `stalled` after 180 s. Then `flow sim off`.
6. **Jump.** `flow sim jump` gives `jump` after about 15 s. The simulation switches itself off.
7. **Events screen.** Menu, DOWN x8 (Events), short OK.
   - The newest event is at the top, shown as `hh:mm type duration [flow]`.
   - The time is IST; `~` marks an estimated time, and `--:--` means the time is not known yet.
   - UP/DOWN scroll when there are more than 8 events. `events show` prints the same list on serial.
8. **Upload.**
   - With Wi-Fi and the clock synced, serial shows `Events PATCH -> 200, 0 still waiting`.
   - `events/bed-01/<13-digit ms>` holds `{type, durationS, expectedFlow, peakFlow (fast/slow only)}`.
9. **Offline events.**
   - Switch the Wi-Fi off and raise an event with `flow sim jump`.
   - Switch the Wi-Fi back on: it uploads.
   - Reboot before reconnecting: it is still uploaded, and the Events screen still lists it.
10. **Real jump.**
    - Hang a bottle and leave it still for 15 s. Then pull the line or tap the bottle hard enough to move the weight by more than 20 g for a moment.
    - About 3 s later: `Unusual flow: jump`.
11. **No jump on a bottle change.**
    - Lift the bottle off and hang it again: no event.
    - Hang a full bottle on the hook next to a nearly empty one, without removing anything first: no event either.
12. **Real stall** (slow test, optional).
    - Start the infusion (Infusion > Start) with the bottle draining, then clamp the line.
    - Expect `Unusual flow: stalled` after about 5-8 min. The flow estimate needs up to its 300 s window to reach zero, then the 180 s hold runs.
    - With heavy HX711 wander it may not fire at all; the PC test shows the same, and FLOW STOPPED shares this limit. Note what you see. All thresholds are marked `// TUNE on rig` in `flow_events.h`.

When everything above passes, tell the agent "board test passed" (or which step failed, with the serial output). A Phase 2 bug gets its own small fix commit.
