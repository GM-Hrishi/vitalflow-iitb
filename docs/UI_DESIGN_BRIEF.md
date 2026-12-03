# VitalFlow IITB - UI design brief (paste into a new Opus chat)

You are the lead product designer for VitalFlow, a bedside IV-fluid and vitals monitor that will be shown to judges at the IITB-Honeywell Sustainability Hackathon Grand Finale (IIT Bombay, 8-9 Dec 2026, track: Healthcare and Medical Sustainability). Design the product's website and the unit's small screen from scratch. Do not reuse or imitate any earlier VitalFlow, DripTrace or Smart-IV visuals; treat this as a new brand.

## Product
A bedside unit weighs the saline bottle on a load cell, so it knows the flow rate and the remaining volume. A finger sensor gives pulse rate (HR) and SpO2. A 1.8 inch TFT with 3 buttons and a speaker show and sound alarms. It works fully offline on its own and syncs to the website over any Wi-Fi. It is alert-only: it never touches the drip.
Users: (1) a nurse on a phone, one-handed, glancing mid-shift; (2) a ward in-charge on a laptop; (3) judges watching a 5-minute demo. Keep the tone calm, clinical and trustworthy, not flashy.

## Part A - Website screens (design each at 360, 768 and 1280 px, mobile first)
1. Ward overview: all beds at a glance, sorted by urgency, with bottle level, flow versus prescribed, HR/SpO2, infusion timer and connection state.
2. Bed detail: live numbers, flow trend with the prescribed band, infusion panel, vitals, recent events.
3. Infusion panel (inside bed detail): Start, elapsed time hh:mm:ss, dose volume (mL), number of doses, doses done. All editable.
4. Add or edit patient and prescription: prescribed rate (mL/hr), allowed deviation (%), bottle size, low-volume (%), dose volume, number of doses.
5. Unusual flow report: four types (too fast, too slow, stalled, sudden jump), with when, how long, expected versus actual, and the bed.
6. Device settings: vitals toggle (HR and SpO2); a separate BP toggle labelled "BP estimate (experimental)", off by default, never used for alarms, with a calibration step where a nurse enters one cuff reading; connection status.
7. Local page: the unit also serves one tiny page from its own hotspot with no internet. Design a very light single screen (no web fonts, no CDN, no images, under 10 KB of CSS and JS).
8. States everywhere: loading skeleton, empty, error, offline, "syncing N readings", and "updated from device 12 s ago" or "updated from web". Edits follow last-write-wins; if a change arrives while someone is editing, show it without wiping their input.

## Part B - The unit's TFT (160 x 128 px landscape, 26 characters per line at font size 1, RGB565, built-in 5x7 pixel font at size 1 or 2, no gradients, no images)
Design at x3 scale: Home (bottle level, flow versus prescribed, HR, SpO2, infusion timer, Wi-Fi icon, alarm banner); menu list (7 to 8 rows); value edit; Wi-Fi list like a phone (signal bars, lock icon, tick on saved networks); Infusion (Start/Pause, elapsed, dose, doses done of total); Events (unusual flow); alarm banner states. Controls are Up, Down, OK; long OK is Back. Show which button does what on each screen.

## Data you may use (do not invent other fields)
Per bed: label, ward, patientId, prescribedFlowMlPerHr, flowDeviationPct, bottleVolumeMl, weightGrams, flowRateMlPerHr, bottlePercentRemaining, bottleEmpty, sensorOnline, lastUpdated, heartRate, spo2, finger, signal (no-finger | acquiring | ok | motion | offline), rhythm (regular | irregular | unknown), irregularProb, hrLow, hrHigh, unresponsive, wifi, backlog, approxTime.
New: infusion {state idle | running | paused | done, startedAt, elapsedSec, doseVolumeMl, dosesTotal, dosesDone, updatedAt, updatedBy device | web, rev}; unusual flow event {type fast | slow | stalled | jump, startedAt, durationSec, peakFlow, expectedFlow}; bpEstimate {systolic, diastolic, calibratedAt}.
Severity is normal, caution or critical. Alarm priority is high, medium or none (IEC 60601-1-8): use flash rate and an icon as well as colour.

## Design rules
- Commit to one aesthetic direction first (tone, palette, type pairing) and say why it suits a hospital ward. Avoid: purple-blue gradients, gradient hero text, emoji or sparkle icons, one font everywhere, untouched component-library defaults, bento grids, glassmorphism, rows of three icon boxes.
- Define design tokens first (colour, type scale, spacing on a 4/8 px grid, radius, shadow) and reuse them. At most 2 font families, both free and self-hostable.
- WCAG AA: 4.5:1 text contrast, visible focus, keyboard navigation, touch targets of 44 px or more. Never colour alone.
- Design every state: default, hover, focus, active, disabled, loading, empty, error, success.
- One primary action per screen. Plain, specific copy with no placeholder text or buzzwords.
- Motion is short (150-300 ms) and respects prefers-reduced-motion.
- Must work on default browser settings over HTTPS.

## Deliver
1. Token sheet and component sheet with states.
2. Every screen above at 360, 768 and 1280 px, and the TFT screens at x3.
3. A handoff table mapping each on-screen element to the data field it shows or edits.
4. A short list of any decision you need from me.
Ask at most three questions before starting; otherwise make sensible choices and state them.
