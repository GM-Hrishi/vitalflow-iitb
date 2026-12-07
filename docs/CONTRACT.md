# Device and web sync contract

The data the bedside unit (firmware `firmware/vitalflow_v4/`) and the website exchange through the Firebase Realtime Database. Validators: `firebase/database.rules.json` (not deployed by the firmware work). `<bed>` is the device id, e.g. `bed-01`.

## Ground rules

1. **The device owns `beds/<bed>`.** It replaces the whole node with one HTTPS `PUT` every 300 ms (and at once when the weight jumps by more than 3 g). Anything else written under `beds/<bed>` is wiped within a second. **The web never writes under `beds/`.**
2. **The web writes only under `control/<bed>` and `patients/<bed>`.** The device reads `control/`; it never writes either.
3. The device also writes `history/<bed>` (unchanged, see CLAUDE.md) and `events/<bed>` (new). The web only reads these.
4. The device authenticates with the database secret, which bypasses the rules. The validators therefore bind the web's writes and document the device's.
5. The device pushes nothing to the cloud until its clock has synced over NTP (there is no RTC). Every timestamp it uploads is epoch milliseconds. A timestamp it could only estimate carries `approxTime: true`.

## Device to web: `beds/<bed>` (additions)

All existing fields stay as they are (CLAUDE.md "Live contract", plus `cfg`, `alarms`, `ip`, `fluidMl`, `capacityMl`). The device adds:

| Field | Type | Range / values | Notes |
|---|---|---|---|
| `infusion` | object | see below | Always present. The device's truth. |
| `vitalsOn` | bool | | `false`: pulse oximeter switched off. No `heartRate`, `spo2`, `rhythm`, `irregularProb`, `hrLow`, `hrHigh`, `hrOutOfRange`, `unresponsive`; `finger:false`, `signal:"off"`. |
| `bpOn` | bool | default `false` | Experimental BP estimate switched on. |
| `bpEst` | object | `{sys, dia, calAt, experimental:true}` | Only when `bpOn` is true **and** a cuff calibration exists. sys 60–250, dia 30–150 mmHg (integers); `calAt` = epoch ms of the cuff reading. A **trend indicator** from one PPG sensor, not a measurement: never use it for alarms, never store it in history. |
| `wifiSsid` | string | ≤ 32 chars | Network the unit is joined to. Absent when not connected. |
| `rssi` | int | −127..0 dBm | Signal of that network. Absent when not connected. |
| `bottlePresent` | bool | | `false`: no bottle on the hook (the unit shows HANG IV BOTTLE). Then also `bottleEmpty: false`, `fluidMl: 0`, `bottlePercentRemaining: 0`, `flowRateMlPerHr: 0`, and no line alarm (`bottle-empty`, `flow-stopped`, `flow-high`, `flow-low`, `low-volume`). `true`: a bottle is hung, and `bottleEmpty: true` then means it ran dry. Absent (older firmware): the website cannot tell "no bottle" from "empty". |
| `testAck` | object | `{n, r}` | The last website hardware test the unit acted on (see "Hardware test" below). `n` = that request's `n`; `r` = `done` \| `no-voice` \| `busy`. Absent until the first test. |

`signal` gains the value `"off"` (vitals switched off), in addition to `no-finger|acquiring|ok|motion|offline`.

### `beds/<bed>/infusion`

| Field | Type | Range / values | Written by |
|---|---|---|---|
| `state` | string | `idle` \| `running` \| `paused` \| `done` | device (web requests via control) |
| `elapsedSec` | int | ≥ 0 | device only. Counts only while `running`. Total for the course, not per dose. |
| `startedAt` | int | epoch ms, or 0 | device only. First Start of the current course; 0 while `idle`. |
| `doseVolumeMl` | int | 1–2000 | device or web |
| `dosesTotal` | int | 1–99 | device or web |
| `dosesDone` | int | 0..`dosesTotal` | device or web. Counted manually (nurse presses "Dose done"), never automatically. |
| `rev` | int | ≥ 0 | Bumped by every change to this object. |
| `updatedAt` | int | epoch ms, or 0 | Time of the last change, from whichever side made it. 0 = never changed since the unit was flashed. |
| `updatedBy` | string | `device` \| `web` | Who made the last change. |

State machine (on the device and from the web alike):

- **Start**: `idle` or `paused` → `running`. A Start while `done` is ignored; Reset first.
- **Pause**: `running` → `paused`. **Resume** = Start from `paused`.
- **Dose done**: `dosesDone + 1`. Reaching `dosesTotal` sets `state = done` and freezes `elapsedSec`.
- **Reset**: → `idle`, `elapsedSec = 0`, `startedAt = 0`, `dosesDone = 0` (dose volume and total are kept).
- **Editing the count or total**: Dose done also works while `idle` or `paused`. Setting `dosesDone` equal to `dosesTotal` (or lowering the total to the count) sets `done` the same way. Lowering `dosesTotal` below `dosesDone` clamps `dosesDone` to the new total. Raising the total or lowering the count on a `done` course reopens it as `paused` (`idle` if it never ran); Start resumes it.
- **After a reboot** the device restores the saved values as `paused` (the downtime is unknown) and shows "Press Start". Elapsed time is saved on every state change and every 30 s while running, so up to 30 s can be lost.

## Web to device: `control/<bed>`

The web may write any of these sub-objects. **Always write a whole sub-object** (`set`, not a partial update), and always include `updatedAt: ServerValue.TIMESTAMP` and `updatedBy: "web"`. Read and write: any signed-in user (`auth != null`).

| Sub-object | Fields | Ranges |
|---|---|---|
| `infusion` | `state`, `doseVolumeMl`, `dosesTotal`, `dosesDone`, `rev`, `updatedAt`, `updatedBy` | `state` `idle` \| `running` \| `paused` (`done` is set only by the device); other ranges as in `beds/<bed>/infusion`. No `elapsedSec` or `startedAt`: the device owns the timer. `state: "idle"` = Reset. `rev` = the `rev` read from `beds/<bed>/infusion` plus 1. |
| `cfg` | `rxMlHr`, `devPct`, `lowPct`, `volumeMl`, `updatedAt`, `updatedBy` | rxMlHr 0–999 (0 = no order), devPct 5–80, lowPct 1–50, volumeMl 50–5000. Same limits as the TFT menu (`rules.h`). |
| `vitalsOn` | `v` (bool), `updatedAt`, `updatedBy` | |
| `bpOn` | `v` (bool), `updatedAt`, `updatedBy` | |
| `bpCal` | `sys`, `dia`, `at`, `updatedAt`, `updatedBy` | One cuff reading: sys 70–250 > dia 40–150 mmHg; `at` = epoch ms when the cuff was read. |
| `test` | `kind`, `id`, `n`, `updatedAt`, `updatedBy` | One-shot hardware test, see "Hardware test" below. |

The rules check that `updatedAt <= now` (no future stamps); writing `ServerValue.TIMESTAMP` is the convention the device relies on.

To see whether the device took a change, read `beds/<bed>`: the infusion object shows the new `rev`, `updatedAt` and `updatedBy: "web"`; `cfg`, `vitalsOn` and `bpOn` show the new values. Expect up to about 5 s (4 s poll plus one push).

The website no longer shows the infusion timer or sends `control/<bed>/infusion` (since the Finale build, 8 Dec 2026). Its "This bottle" card is worked out from `fluidMl`, `capacityMl`, `flowRateMlPerHr` and `history/<bed>` instead. The device side of `infusion` is unchanged.

## Patient ID: `patients/<bed>` (web only)

The hospital patient ID for a bed. The device does not read or write it. Read and write: any signed-in user (`auth != null`). Clearing an ID removes the node.

| Field | Type | Range / values | Notes |
|---|---|---|---|
| `id` | string | `^[A-Za-z0-9-]{1,20}$` | Hospital ID only. No names are stored. |
| `updatedAt` | int | epoch ms, `<= now` | `ServerValue.TIMESTAMP`. |
| `updatedBy` | string | `web` | |

Any other key is rejected. Validator: `patients` in `firebase/database.rules.json`; the website checks the same pattern in `src/lib/patients.js`.

## Hardware test: `control/<bed>/test` (web) and `beds/<bed>/testAck` (device)

From the Settings page, staff can play one voice phrase or show one LED colour to check the hardware. It is a one-shot request, not a setting.

| Field | Values |
|---|---|
| `kind` | `say` \| `led` |
| `id` | `say`: `fluid_low`, `bag_empty`, `flow_fast`, `flow_slow`, `flow_stopped`, `bag_disturbed`, `hr_low`, `hr_high`, `spo2_low`, `irregular`, `unresponsive` (the phrase ids of `firmware/voice_alerts_test/make_voice_clips.py`, same order as `SayId`). `led`: `red`, `orange`, `purple`, `white`, `blue`, `green` (the status colours of `ledService()`). |
| `n` | int 1–2147483647, a new random number per tap. |
| `updatedAt`, `updatedBy` | `ServerValue.TIMESTAMP`, `"web"`. |

The device:

- acts on a request **once**: only when `n` differs from the last `n` it acted on;
- **skips** a request whose `updatedAt` is more than 30 s old by its NTP clock (a unit that was offline, or just rebooted, does not suddenly speak), and does not acknowledge it;
- `say`: plays that phrase once, **even when muted**. Without voice clips it plays nothing and reports `no-voice`; during its own speaker test it reports `busy`;
- `led`: shows that colour (steady, at the usual LED level) for 5 s, then the LED goes back to the current status colour;
- reports `testAck: {n, r}` in its next `beds/<bed>` push (`r` = `done`, `no-voice` or `busy`). The website shows "played" or "showing" when `testAck.n` matches what it sent.

 `events/<bed>/<13-digit epoch ms>`

Written by the device, append-only; the key is the epoch ms when the event started.

| Field | Type | Values | Notes |
|---|---|---|---|
| `type` | string | `fast` \| `slow` \| `stalled` \| `jump` | `fast`/`slow`: flow outside Rx ± devPct for 60 s (only with an order set). `stalled`: infusion running, bottle present and not empty, estimated flow below the flow-stopped threshold for the hold time. `jump`: weight changed by more than 20 g within 2 s with the bottle staying on the hook (hanging, lifting or swapping a bottle never counts). Thresholds will be tuned on the rig. |
| `durationS` | int | ≥ 0 | How long the condition had lasted when the event was raised. |
| `peakFlow` | number | 0–6000 mL/hr | Optional. Highest (fast) or lowest (slow) flow during the event. |
| `expectedFlow` | number | 0–999 mL/hr | Optional. The order (`rxMlHr`) at the time; 0 if none. |
| `approxTime` | bool | | Present and `true` only when the time is estimated. |

One event per episode: the same type is raised again only after the condition has cleared (a stalled episode ends once flow has been back for 30 s, or at once when the infusion is paused or the bottle is removed or empty). `peakFlow` is sent for `fast` and `slow` only. A `stalled` event comes several minutes after a real stop: the flow estimate needs up to its 300 s window to reach zero, then the 180 s hold runs.

Events raised while offline are kept on the unit's flash and uploaded when the network returns.

## Conflict rule

- **Last write wins by `updatedAt`.** For `infusion`, equal `updatedAt` is decided by the higher `rev`; any other tie keeps the device's copy.
- The device polls `control/<bed>` every 4 s with one small GET. For each sub-object it applies the remote copy only if it is **newer than the local copy**.
- **Hold while editing:** if a TFT edit screen is open, a newer remote copy is held and applied when the nurse leaves the screen, unless the nurse's own change made in the meantime is newer.
- The device keeps each sub-object's `updatedAt` in flash, so after a reboot an old `control/` entry is not applied again over a newer local change.
- Local changes on the unit are stamped with device time: exact once NTP has synced. A change made before the first sync is restamped when the clock syncs (estimated if the unit rebooted in between without ever syncing). Remote changes keep their server timestamp.
- Invalid values (outside the ranges above) are ignored by the device and reported on its serial log; the previous value stays.
- **Offline:** every setting and the infusion state persist on the unit; nothing waits for the network. When Wi-Fi returns, the next push mirrors the device's truth, and the next poll brings in any newer web change.

## Wi-Fi notes

- The unit keeps its own hotspot `VitalFlow-<bed>` (http://192.168.4.1) running alongside the ward Wi-Fi (AP+STA mode).
- Saved networks come only from `secrets.h` (up to 6, chosen at flash time); an unsaved network cannot be joined from the screen. WPA2-Enterprise is not supported.
- At boot the unit scans once and joins the last network that worked (NVS), else the strongest saved one; 15 s at most, scan included, and no wait at all when no saved network is in range. While disconnected it scans every 30 s and does the same. A network picked on the TFT Wi-Fi screen (saved, or open and unsaved) is preferred until reboot. **A scan briefly disturbs the hotspot** (the radio leaves the AP channel for a moment), so a phone on the hotspot page may see a short stall; opening the Wi-Fi screen also scans.
- "Wi-Fi connected" and "Cloud OK" are separate: a captive-portal network can connect with no internet, in which case `beds/<bed>` simply stops updating.
