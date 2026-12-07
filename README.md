# VitalFlow

**A watchful eye on every drip.**

VitalFlow is a low-cost bedside add-on for ordinary gravity IV drips. A load cell weighs the bag, the unit works out how much fluid is left and how fast it is flowing, and it alerts the nurse on its own screen and speaker **before the bag runs dry**. Every alarm is decided on the device itself, so it keeps working with no Wi-Fi. A ward dashboard is optional.

Built by a student team from R.M.K. Engineering College, Chennai, for the IITB-Honeywell Sustainability Hackathon 2026 Grand Finale (idea SHI2026-0056).

> [!WARNING]
> **Research prototype (TRL 4). Not a certified medical device.** Do not use it on patients or to make clinical decisions. Heart rate and SpO2 readings are not validated.

---

## Contents

1. [Why it exists](#why-it-exists)
2. [How it works](#how-it-works)
3. [Features](#features)
4. [Hardware](#hardware)
5. [Build and flash the firmware](#build-and-flash-the-firmware)
6. [First run and calibration](#first-run-and-calibration)
7. [Using the unit](#using-the-unit)
8. [Alarms](#alarms)
9. [Working offline](#working-offline)
10. [Ward dashboard](#ward-dashboard)
11. [Data contract](#data-contract)
12. [Tests](#tests)
13. [Measured results](#measured-results)
14. [Known limitations](#known-limitations)
15. [Roadmap](#roadmap)
16. [Open design, certified product](#open-design-certified-product)
17. [Repository layout](#repository-layout)
18. [Team, credits and disclosure](#team-credits-and-disclosure)

---

## Why it exists

Most hospital wards in India run IV fluids on gravity drips. A gravity drip has no alarm: the only sensor is the nurse walking past. India has about 2.6 registered nurses per 1,000 people (Dec 2025) against the WHO benchmark of 3, and one volumetric infusion pump costs roughly ₹18,000 to ₹46,500, so most beds will never get one.

When a bag runs dry unnoticed, the line stops, blood can back up the tube and the cannula can clot. The patient then needs a new needle and the dose is delayed. VitalFlow tells the nurse which drip needs her, before that happens.

## How it works

```mermaid
flowchart LR
    LC[Load cell + HX711<br/>bag weight, ~11 readings/s] --> MCU
    PO[MAX30102<br/>heart rate, SpO2<br/>optional add-on] --> MCU
    BTN[3 buttons<br/>menu and settings] --> MCU
    MCU[ESP32-S3<br/>rules decided on the device] --> TFT[1.8 in screen<br/>status and banners]
    MCU --> SPK[Speaker<br/>alarm tones]
    MCU --> LOG[Flash log<br/>1 record per second]
    MCU --> AP[Own hotspot<br/>bedside web page]
    MCU -. when Wi-Fi is up .-> FB[(Firebase<br/>Realtime Database)]
    FB -.-> WEB[Ward dashboard]
    WEB -. settings and infusion control .-> FB
```

1. **Sense.** The bag hangs from a load cell. Weight minus the empty-bottle weight gives the fluid left (saline is about 1.005 g/mL). Flow rate is the least-squares slope of fluid weight over the last 60 s.
2. **Decide.** Alarm rules run on the ESP32 itself, so the unit never needs the network to raise an alarm.
3. **Alert.** The screen shows a coloured banner and the speaker sounds. When Wi-Fi is available, the same data goes to the ward dashboard.

## Features

**Bedside unit**
- Fluid left (mL and %), flow rate (mL/hr) and flow against the doctor's prescribed rate.
- Low-bag, empty-bag, flow-stopped and flow-off-order alarms (see [Alarms](#alarms)).
- Unusual-flow events: fast, slow, stalled or a sudden jump, kept in an on-device log.
- Infusion timer with dose volume and dose count.
- On-device settings menu, opened by a long press on SELECT. No app or login needed.
- Up to 6 saved Wi-Fi networks, chosen from a list on the screen (2.4 GHz only).
- Read-only bedside web page served by the unit's own hotspot, with no internet needed.
- A 1 Hz log in flash, uploaded to the cloud when the network returns.
- Settings survive reboots (stored in NVS).
- Optional heart rate and SpO2 (MAX30102), which can be switched off. Experimental, not validated.
- Load-cell and pulse-sensor unplug detection.

**Ward dashboard** (React + Vite + Firebase)
- Ward overview with the worst alarm first, bed detail with a flow chart, an events log and settings.
- Infusion controls and settings that sync to the unit. The last write wins, and a change is held while a nurse is editing on the unit.
- Light and night themes, built for phones at 360 px up to desktop.
- A demo mode with labelled simulated beds when no Firebase project is configured.

## Hardware

### Prototype parts

| Part | Role |
| --- | --- |
| ESP32-S3-WROOM-1 N16R8 dev board (16 MB flash, 8 MB octal PSRAM) | Controller, Wi-Fi |
| HX711 module + 10 kg bar load cell | Bag weight |
| 1.8 in ST7735S TFT, 128 x 160, used in landscape | Bedside display |
| MAX98357A I2S amplifier + small speaker | Alarm sound |
| 3 push buttons (UP, DOWN, SELECT) | Menu |
| MAX30102 pulse oximeter (optional) | Heart rate and SpO2 add-on |
| Perfboard with female headers | Every module plugs in and swaps without soldering |
| PVC IV stand with a hook on the load cell | Demo rig |

### Wiring

| Part | Part pin | ESP32-S3 pin / rail |
| --- | --- | --- |
| TFT | CS / CLK (SCLK) / DIN (MOSI) | GPIO10 / GPIO12 / GPIO11 |
| TFT | DC / RST | GPIO6 / GPIO5 |
| TFT | BL, VCC / GND | 3V3 / GND |
| HX711 | DT / SCK | GPIO40 / GPIO41 |
| HX711 | VCC / GND | 3V3 / GND |
| Load cell | Red / Black / White / Green | E+ / E- / A+ / A- |
| MAX30102 | SDA / SCL | GPIO38 / GPIO39 |
| MAX30102 | VIN / GND | 3V3 / GND |
| MAX98357A | BCLK / LRC / DIN | GPIO20 / GPIO21 / GPIO47 |
| MAX98357A | VIN, SD / GAIN / GND | 5V (or 3V3, quieter) / GND / GND |
| Buttons | UP / DOWN / SELECT, other leg to GND | GPIO4 / GPIO42 / GPIO2 (internal pull-up) |

- Leave GPIO35 to 37 unwired: the octal PSRAM uses them.
- If the weight moves the wrong way when you press on the hook, swap the white and green load-cell wires.
- The pin defines in `firmware/vitalflow_v4/vitalflow_v4.ino` are the source of truth.

## Build and flash the firmware

**Toolchain used:** Arduino IDE 2.3.x with the ESP32 Arduino core 3.3.12.

**Libraries**

| Library | Version used |
| --- | --- |
| HX711 by Rob Tillaart | 0.6.5 |
| SparkFun MAX3010x Pulse and Proximity Sensor Library | 1.1.2 |
| Adafruit ST7735 and ST7789 Library | 1.11.0 |
| Adafruit GFX Library | 1.12.6 |

**Board settings**

| Setting | Value |
| --- | --- |
| Board | ESP32S3 Dev Module |
| PSRAM | OPI PSRAM |
| Flash size | 16 MB |
| Partition scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| USB CDC On Boot | Disabled (keeps GPIO20 free for I2S) |
| Upload mode | UART0 |

**Steps**
1. Copy `firmware/vitalflow_v4/secrets.example.h` to `secrets.h` in the same folder. Fill in your Wi-Fi networks, database URL and secret, and a hotspot password of at least 8 characters. `secrets.h` is git-ignored: never commit it.
2. Open `firmware/vitalflow_v4/vitalflow_v4.ino`.
3. Connect the board's **UART** USB port, not the native USB port, and upload.
4. Open the Serial Monitor at 115200 baud. You should see `VitalFlow firmware v4 starting`, then `Tare OK` once the hook settles.

**Stand-alone test sketches** (in `firmware/`): `tft_bringup`, `button_tft_test`, `all_hw_test`, `hw_menu_test`, `speaker_test`, `hx711_calibration`, `voice_alerts_test`. Each tests one part with the same pin map.

## First run and calibration

1. **Power on with the hook empty.** The unit zeroes (tares) itself at every boot. Wait for `Tare OK` on the screen.
2. **Counts-per-gram factor** (only for a new or replaced load cell). Flash `firmware/hx711_calibration/`, zero it with `z`, hang a known mass and send `m <grams>`. Then put the factor into `HX_COUNTS_PER_GRAM` in `vitalflow_v4.ino` and into `src/lib/constants.js`. The current value is −246.6 counts/g, measured on 7 Dec 2026.
3. **Bottle capacity** (two-point, stored in flash). Hang the empty bottle and tube and send `cal empty`. Hang the full bottle and send `cal full`. `cal show` prints the result.
4. **Let it settle.** Load-cell readings creep a few grams after a heavy bag goes on, so hang it 20 to 30 minutes before you rely on the numbers.

**Proposed upkeep (plan, not yet validated in a ward):** automatic zero at every power-on, a 30-second check-weight test monthly, and a full two-point calibration yearly.

## Using the unit

- **Home screen:** fluid left, flow, the vitals rows (when switched on) and a status banner.
- **Settings menu:** long-press SELECT, move with UP and DOWN, confirm with SELECT. Settings include the prescribed rate (0 to 999 mL/hr), the allowed deviation (5 to 80%), the low-bag alert level (1 to 50%), bottle volume (50 to 5000 mL), the infusion timer and doses, Wi-Fi, vitals on or off, and the events list.

**Serial commands** (115200 baud, mainly for testing)

| Command | What it does |
| --- | --- |
| `cal empty`, `cal full`, `cal show` | Two-point bottle calibration and its readout |
| `raw on`, `raw off` | Stream raw pulse-sensor samples (IR, red, beat, motion) |
| `inf show` | Print the infusion state |
| `events show` | Print the unusual-flow event log |
| `sync status` | Print website sync state and timestamps |
| `vitals on`, `vitals off` | Switch the pulse sensor on or off |
| `mute on`, `mute off` | Silence alarm sound while testing |
| `flow sim fast`, `slow`, `stall`, `jump`, `off` | Inject simulated flow for testing; always label as simulated |
| `sim regular`, `irregular`, `unresponsive`, `off` | Simulated vitals for testing |
| `baseline reset` | Reset the patient vitals baseline |

## Alarms

Defaults come from `firmware/vitalflow_v4/rules.h`. The web dashboard mirrors the same rules.

| Alarm | When it fires (default) |
| --- | --- |
| Bag low | Fluid at or below the low-alert level (10% by default, adjustable) |
| Bag empty | Fluid at or near empty, held for about 3 s; repeats until someone acts |
| Flow above or below order | Flow outside the prescribed rate ± the allowed deviation (30% by default) |
| Flow stopped | Infusion running, bottle not empty, flow under 1 mL/hr after a 60 s grace period |
| Unusual flow event | Fast, slow, stalled, or a sudden jump in weight; logged with a timestamp |
| Heart rate low or high | Under 50 or over 120 bpm (only with vitals switched on) |
| Sensor offline | Load cell or pulse sensor unplugged or not answering |

## Working offline

- Alarms, the screen and the speaker never depend on the network.
- The unit runs its own hotspot alongside the ward Wi-Fi. Join it from a phone and open `http://192.168.4.1` to see a read-only bedside page with no internet. On the ward network, the same page is at the unit's LAN IP.
- Readings are logged to flash once a second and uploaded with their real times when Wi-Fi returns, so the dashboard has no gap.
- Unusual-flow events raised offline are kept on the unit and uploaded later.
- "Wi-Fi connected" and "Cloud OK" are shown separately. A captive-portal network can connect with no internet.

## Ward dashboard

```bash
npm ci
cp .env.example .env.local   # fill in your Firebase web config; leave it out for demo mode
npm run dev                  # local dev server
npm test                     # unit tests (Node's built-in test runner)
npm run build                # production build into dist/
```

- Routes: `/` ward, `/bed/:id` bed detail, `/events` event log, `/settings` settings.
- Without `.env.local` the site runs in **demo mode** with simulated beds, marked by a badge.
- Database rules are in `firebase/`. The web writes only `control/<bed>/...`, and the unit owns `beds/<bed>`.
- Firebase Hosting is configured in `firebase.json`.

## Data contract

The full contract is in [`docs/CONTRACT.md`](docs/CONTRACT.md).

| Path | Written by | Holds |
| --- | --- | --- |
| `beds/<bed>` | Unit, once a second | Live state: fluid, flow, alarms, vitals, infusion, Wi-Fi |
| `control/<bed>` | Dashboard | Infusion control and settings; the unit applies newer copies |
| `history/<bed>` | Unit | Per-second log, including offline backfill |
| `events/<bed>` | Unit | Unusual-flow events |

The unit pushes nothing until its clock has synced over NTP. Every timestamp is epoch milliseconds, and estimated times carry `approxTime: true`.

## Tests

**Firmware logic** (runs on a PC, no board needed), in `firmware/vitalflow_v4/tests/`:

```bash
g++ -std=c++17 -Wall -Wextra -o rules_test rules_test.cpp && ./rules_test rules_cases.json
g++ -std=c++17 -Wall -Wextra -o flow_events_test flow_events_test.cpp && ./flow_events_test
g++ -std=c++17 -Wall -Wextra -o infusion_test infusion_test.cpp && ./infusion_test
g++ -std=c++17 -Wall -Wextra -o menu_test menu_test.cpp && ./menu_test
g++ -std=c++17 -Wall -Wextra -o sync_merge_test sync_merge_test.cpp && ./sync_merge_test
```

`wifi_select_test.cpp` is built the same way.

**Dashboard:** `npm test`. Board-level test steps are in [`docs/BOARD_TEST.md`](docs/BOARD_TEST.md).

## Measured results

| What | Result | When |
| --- | --- | --- |
| Load-cell factor | −246.6 counts/g from a 206 g reference mass, repeatable within 0.1% | 7 Dec 2026, soldered unit |
| Weight noise | about 0.2 g (standard deviation) with a 100 mL bottle; 0.7 to 0.8 g with a 500 mL bottle | 7 Dec 2026 |
| Settling | readings creep a few grams after a heavy bag goes on; allow 20 to 30 min | 7 Dec 2026 |
| Reading rate | about 11 weight readings a second | 8 Oct 2026 |
| Unplug detection | sensor unplug caught in about 90 ms | 8 Oct 2026, breadboard |
| Heart rate vs a smartwatch | best run within 4 bpm; averages read 6 to 15 bpm high | 8 Oct 2026, breadboard |

Raw notes are in [`docs/hardware/DRIPTRACE_FACTS.md`](docs/hardware/DRIPTRACE_FACTS.md).

## Known limitations

- Alert-only: it does **not** stop or regulate the flow and does not prevent backflow. A flow stop is future scope.
- Not tested in a real ward or over a full shift. The 500 mL linearity check was inconclusive.
- SpO2 accuracy has not been measured, and heart rate reads high. Vitals are a trend at best.
- No backup battery yet, so a power cut stops the unit.
- The speaker currently runs from 3V3 and is quieter than intended.
- The hotspot name still uses the earlier project prefix (`DripTrace-<bed>`).
- Wi-Fi is 2.4 GHz only and cannot join WPA2-Enterprise networks.

## Roadmap

| Stage | Months (from funding) | Goal |
| --- | --- | --- |
| TRL 4, now | done | Soldered prototype, bench-tested; alarms work with Wi-Fi off |
| TRL 5 | 1 to 3 | Ward-like tests: 500 mL bags, real IV sets, 24-hour runs |
| TRL 6 | 4 to 6 | Product unit: custom PCB, moulded case, backup battery, 5 kg load cell |
| TRL 7 | 7 to 10 | Pilot in 3 hospitals with ethics approval |
| TRL 8 | 11 to 15 | IEC 60601 safety and EMC tests, ISO 13485 quality system, CDSCO licence |
| TRL 9 | 16 to 18 | First production batch and first orders |

The first product is planned as fluid-only. Vitals would follow as an add-on after their own certification. All dates are plans.

## Open design, certified product

The firmware, dashboard, test data and documentation in this repository are open under the [Apache License 2.0](LICENSE), so anyone can check and build on our work.

What hospitals will buy is different: a licensed, certified and serviced unit, with manufacture under a medical-device licence, a quality system, safety testing, calibration and support. The production board, enclosure tooling and quality documents are not in this repository. Please don't use the name "VitalFlow" for your own builds.

## Repository layout

```
firmware/vitalflow_v4/   bedside unit firmware (rules, menu, infusion, Wi-Fi, sync, offline log, bedside page) and PC tests
firmware/*/              stand-alone hardware test and calibration sketches
src/                     ward dashboard (React + Vite): routes, components, styles, data layer
firebase/                Realtime Database and Firestore rules
docs/                    data contract, board tests, TFT bring-up, design system, hardware measurements
tools/                   diagnostic sketch, contrast checker, screenshot tool
AGENT_BOARD.md           handoff notes between AI coding agents (kept for transparency)
PROGRESS.md              checkpoint log for resuming interrupted build runs
```

## Team, credits and disclosure

**Team:** Hrishi (firmware and hardware), Lingaeshvar (research and clinical use cases) and Akash (testing and validation), R.M.K. Engineering College, Chennai.

**Open-source libraries:** Adafruit GFX and Adafruit ST7735 (display), HX711 by Rob Tillaart (load cell), SparkFun MAX3010x (pulse sensor), React, Vite, Firebase and Recharts (dashboard).

**AI disclosure:** we used Claude and Gemini CLI to help draft code and documentation. The design decisions, wiring, soldering, calibration and testing are our own work, and every change was reviewed by the team.

**Licence:** Apache License 2.0. See [LICENSE](LICENSE).
