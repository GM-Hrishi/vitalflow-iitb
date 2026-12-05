# Web test checklist (run against real data)

Nothing in the web app has been tested against a real database: the new Firebase project (`vitalflow-iitb`) did not exist when this was built. Run these steps once it does. Mark each pass or fail and write what you saw. Use a flashed bedside unit (`firmware/vitalflow_v4`, secrets set) for steps 4 and later.

## Set up (the owner runs these; the build agent did not)
1. Create the Firebase project, add a web app, enable Anonymous sign-in, create the Realtime Database, and deploy `firebase/database.rules.json`.
2. Copy `.env.example` to `.env.local` and fill the six `VITE_FIREBASE_*` values and the database URL. Leave the database secret out; it belongs only in the firmware's `secrets.h`.
3. `npm ci`, then `npm run dev`, open the printed address.

## Checks
1. **No demo data.** The top bar has no "Demo data" badge. With the unit off, the ward shows "No beds yet", not made-up beds.
2. **Database unreachable.** Turn off the computer's network, reload. After 10 s the page says "Cannot reach the database" with a Retry button and no beds. Turn the network on and press Retry: beds load.
3. **Bed appears.** Power the unit. Within a few seconds "Bed 01" (its id) appears with bottle level, flow and heart rate. The name comes from the key `bed-01`.
4. **Unit offline.** Unplug the unit. Within 15 s the row turns slate with "Unit offline · last update …" and the bed detail banner says "Unit offline". Plug it in: it clears within a few seconds. Repeat with the computer's clock set a day wrong: it must still behave the same (the rule uses the browser's own receive time).
5. **Weight sensor.** Disconnect the load cell (DT or SCK). The bed shows "Weight sensor offline" (Medium) and no bottle or flow alarms. The unit itself stays "online".
6. **Alarms against the unit's screen.** For each, the web tier must match the TFT banner:
   - High: empty the hook or let the bottle run out (bottle empty), stop the line (flow stopped), `sim unresponsive` on the serial console, a low heart rate.
   - Medium: low volume, flow too fast, flow too slow, `sim irregular`, heart rate outside the learned range.
   - Any alarm name the web does not know is shown as Medium text; note if you see one.
   Check the lamp flashes quickly for High and slowly for Medium, and that a screen reader announces a new High alarm.
7. **Vitals off from the web.** In Settings, turn "Heart rate and SpO₂" off. The page says "Sent", then "Applied by unit" within about 5 s. The bed shows "Vitals off" with no zero and no error, and the TFT agrees. Turn it back on.
8. **Vitals off on the unit.** Turn vitals off from the TFT menu. The web shows "Vitals off" on the next update.
9. **Settings.** Change the ordered rate, flow limit, low-volume limit and bottle size. Save. Expect "Applied by unit", the TFT menu shows the same numbers, and the flow band on the bed page moves. Try an out-of-range number: the Save button stays off and the reason shows under the field.
10. **Infusion.** On the bed page press Start, Pause, Resume, Dose done and Reset (with confirm). After each, "Applied by unit" appears, and the TFT shows the same state, timer and doses. Press Dose done until all doses are given: the unit sets "Done" and Start explains why it is off. Check in the Firebase console that `control/bed-01/infusion` holds `rev` one higher than the unit's each time and no `elapsedSec` or `startedAt`.
11. **Conflict.** Type a new "Doses given" number on the web but do not save. Change the doses on the TFT. The web keeps your typing and shows "Changed on the unit" with "Use unit value". Press it: your field takes the unit's number.
12. **No confirmation.** Switch the unit off after pressing Save. The status says the unit is offline and will apply the change; switch it on and the status turns to "Applied by unit" (or says the unit changed it meanwhile). With the unit online but not answering for 15 s, the message says it was not confirmed and offers "Try again".
13. **BP estimate (experimental).** Turn it on, save one cuff reading. It shows "Trend estimate, not a measurement". It never raises an alarm and is not in the chart or history.
14. **Writes stay under `control/`.** In the Firebase console, `beds/` is only changed by the unit. The web wrote only `control/bed-01/{infusion,cfg,vitalsOn,bpOn,bpCal}`, each a whole object with `updatedBy: "web"` and a server `updatedAt`. If any write is rejected, note which rule text in `firebase/database.rules.json` refused it (the `bpCal.at` server-timestamp `<= now` rule is the first one to check).
15. **Events.** Trigger an unusual flow on the rig. It appears in Events with type, how long and the flows, newest first. An event logged before the unit's clock synced shows a time with `~`. No threshold numbers should appear anywhere.
16. **Trend chart.** On a fresh page load the chart shows a skeleton, then "Collecting trend…" if there is too little data, then the line with the ordered band, axis units and the text summary. After the unit has logged a while, reload: the past hour is filled from `history/`.
17. **Themes and keyboard.** Switch light and night. Tab through the ward, a bed, Settings and Events: every control reachable, focus ring always visible, no trap. Reduced-motion setting on: lamps are steady, with the word and icon still showing.
18. **Phone.** At 360 px wide the ward rows, bed page and Settings need no sideways scroll, and every button is easy to hit with a thumb.

## Known limits to expect
- Applied detection for cfg and the switches is by value, so a change to a value the unit already had shows "Applied by unit" at once.
- The chart's time axis uses the unit's clock. A unit that never synced time shows estimated times.
- The browser's clock sets the start of the one-hour history window. A badly wrong browser clock leaves the history empty and the chart uses the live readings only.
