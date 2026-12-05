# VitalFlow

A watchful eye on every drip. VitalFlow is a bedside unit that weighs the saline bottle to work out flow and remaining volume, reads pulse and SpO₂ from a finger sensor, and raises alarms. It only alerts; it never touches the drip. This system covers the website (ward overview, bed detail, reports, settings), the unit's offline hotspot page, and the 1.8" TFT on the unit.

## Direction: Saline Ward

This direction grows out of the Round 2 deck's Saline light look and keeps its mint-white ground, teal and dark ink, so the deck and the product read as one brand. Three things changed for a working tool:

- **Colour is reserved for alarms.** In normal running the screen is calm: mint-white or near-black, ink and one teal. Amber appears only for medium priority and red only for high priority. When something is wrong, nothing else on the screen is competing with it. A ward with eight calm rows and one red row can be read across the room.
- **Two faces, two jobs.** *Fraunces* (upright, SOFT 0, WONK 0, no italics) is used only for names: the wordmark, page titles and bed names. It gives a human voice without decoration. *IBM Plex Sans* sets everything else, including every number, with tabular figures so live values don't shift sideways as they update. It replaces the deck's Inter body face. Both are SIL Open Font License and self-hostable (`@fontsource-variable/fraunces`, `@fontsource/ibm-plex-sans`).
- **Night ward theme.** Night shifts work in dim rooms, so the night theme is dark and low-glare, with the alarm colours kept bright. It follows `prefers-color-scheme` and can be switched from the top bar.

Why this suits a ward: it is quiet by default, readable at arm's length, and never uses colour alone. Every alarm also has a shape, a word, and a flash rate.

## Alarm language

Severity is `normal | caution | critical`; alarm priority is `none | medium | high` (IEC 60601-1-8). These always map one-to-one:

| Severity | Priority | Colour | Icon | Flash | Word |
| --- | --- | --- | --- | --- | --- |
| critical | high | `critical-fill` red | triangle with ! | 2 Hz, 50% on (`alarm-high-period`) | "High" |
| caution | medium | `caution-fill` amber | circle with ! | 0.5 Hz, 50% on (`alarm-medium-period`) | "Medium" |
| normal | none | none (`ok` check in lists) | circle with check | steady | none |
| device offline | medium (technical) | `offline` slate | Wi-Fi with slash | steady | "Offline" |

IEC 60601-1-8 puts the high-priority flash at 1.4–2.8 Hz and medium at 0.4–0.8 Hz, both at 20–60% on. Only the small lamp square flashes, never a whole row or page, and both rates stay under 3 flashes a second (WCAG 2.3.1). With `prefers-reduced-motion` the lamp is steady and the banner gains a 4px bottom rule; the icon and word still carry the meaning.

Proposed triggers (to confirm):
- **High:** `bottleEmpty`, an open `stalled` flow event, `hrLow` / `hrHigh`.
- **Medium:** `bottlePercentRemaining` at or below the low-volume %, an open `fast` / `slow` / `jump` event, `sensorOnline` false.
- **Never an alarm:** `bpEstimate` (experimental), `rhythm` / `irregularProb` (shown as information), `signal` states (shown as "No finger", "Hold still" and so on).

## Colour rules

- Text pairs are 4.5:1 or better in both themes (checked by script); control borders use `line-strong` (3:1+).
- `primary` teal is the brand and the single primary action on each screen. It is never a status colour. Normal status uses `ok` plus the check icon.
- Tints (`*-tint`) are row and note backgrounds. Text on a tint uses `ink` or the matching dark text token.
- No gradients, glass, glows or coloured left borders. Panels have a 1px `line` border, and shadows are only for floating layers.

## Type

| Style | Use |
| --- | --- |
| title-xl / title-l / title-m (Fraunces 600) | page title, bed name, panel title |
| body 16 / body-strong 16 | default and alarm reasons. Inputs are 16px so phones don't zoom. |
| small 14 | secondary lines, table cells |
| label 13 (600) | labels above values |
| caption 12 | freshness and meta lines only, never values |
| num-xl 48 / num-l 32 / num-m 22 (Plex 600, tabular) | live values |

Units always follow the value in `ink-muted`: 142 mL/h, 61 %, 84 bpm, 97 % SpO₂.

## Layout

- 4/8 px spacing grid (`space-1`…`space-8`), radius 4/8/12/pill.
- Mobile first, with breakpoints on the container: under 720 (phone), 720–1099 (tablet) and 1100+ (desktop, content capped at 1280). The root has `class="vf-app"`, which is a size container, so components respond to the space they are given. On a phone, navigation is a bottom tab bar (Ward, Events, Settings) within one-thumb reach; from 720 it becomes top tabs.
- The ward list is a list of rows sorted by urgency, not a grid of cards. At 720+ the rows line up as a table.
- Touch targets are 44px or more everywhere, with a visible 2px focus ring offset by 2px.

## States every component has

default · hover · focus-visible · active · disabled · loading (`aria-busy`, skeleton) · empty · error · success · plus data states: **offline**, **syncing N readings**, **stale** (no reading for 60 s), **updated from device / from web**, **changed elsewhere while editing**.

Edits follow last-write-wins. If a value changes on the device while someone is editing it on the web, the field keeps their typed value, gets a `caution` outline and shows a note: "Changed on the unit to 3 at 10:51. Saving will replace it." with a button to use the unit's value. Nothing typed is ever wiped.

## Copy

Plain and specific, with the number and the unit: "Flow 42% above prescribed (142 vs 100 mL/h)", not "Flow anomaly detected". Use the bed name and the patient ID; there is no patient name field. Times are 24-hour local time, and a value prefixed `~` means the unit's clock is approximate (`approxTime`). The UI says what VitalFlow does: "Starts the timer. VitalFlow does not control the drip."

## Motion

Keep it short: 150 ms for hover and press, 200 ms for switches and tabs, 300 ms at most. There are no scroll animations and nothing moves just to decorate. The only repeating motion is the alarm lamp, the syncing icon and the skeleton shimmer, and all three stop under reduced motion.

## Icons

There are 29 stroke icons (24px, 2px stroke, round joins) as CSS masks in `components/bundle.css`: `<span class="vf-i vf-i-high" aria-hidden="true"></span>`. They take `currentColor`. Names: high, medium, ok, offline, wifi, sync, drop, heart, clock, fast, slow, stalled, jump, bell-off, lock, edit, plus, minus, back, next, check, close, sun, moon, flask, info, list, gear, bed. An icon is always paired with a word, except icon-only buttons, which carry an `aria-label`.

## The unit's TFT

160 × 128 landscape, RGB565, built-in 5×7 font at size 1 (6×8 cell, 26 characters × 16 lines) or size 2 (12×16 cell, 13 × 8). It uses a black ground and the same alarm language: a red banner with a triangle flashing at 2 Hz for high, amber with a circle at 0.5 Hz for medium. Controls are Up, Down and OK; holding OK is Back. Every screen shows a one-line button hint at the bottom. The screen specs (coordinates, RGB565 colours) are on the VitalFlow design canvas.

## Consuming on a Design canvas

Load `components/bundle.css`, which holds every token as a CSS variable plus all component classes and icons, and the Google Fonts link for Fraunces (opsz, wght, SOFT, WONK) and IBM Plex Sans 400/600. Put `class="vf vf-app"` and `data-theme="light"` or `"night"` on the root. In production, self-host both fonts and keep `bundle.css` as the base stylesheet.
