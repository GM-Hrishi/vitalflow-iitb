/**
 * The "This bottle" card and the ward row's "Ends" column, worked out from what the
 * unit already sends. Nothing here is typed in by staff and nothing is written back.
 * Pure, so tests can run it in node.
 */
import { FLOW_STOPPED_ML_PER_HR } from './constants.js'
import { remainingMl, timeToEmptyMs } from './derive.js'

/** Pauses shorter than this do not end a flowing stretch (a nudge of the bottle, a bad second). */
export const FLOW_GAP_MS = 60_000

/** Past this an end time is not shown as a clock time, which would read as today. */
export const ENDS_FAR_MS = 24 * 60 * 60 * 1000

/** The bottle size the unit reports, else the one set on the website. */
export function bottleVolumeMl(reading) {
  const v = reading?.capacityMl ?? reading?.cfg?.volumeMl
  return Number.isFinite(v) && v > 0 ? v : NaN
}

/**
 * @returns {'sensor-offline' | 'no-bottle' | 'empty' | 'running' | 'not-flowing'}
 * "no-bottle" only when the unit reports bottlePresent: false; older firmware never does.
 */
export function bottleStatus(bed) {
  const r = bed?.reading ?? {}
  if (bed?.loadCellOffline) return 'sensor-offline'
  if (bed?.noBottle) return 'no-bottle'
  if (r.bottleEmpty) return 'empty'
  return Number.isFinite(r.flowRateMlPerHr) && r.flowRateMlPerHr > FLOW_STOPPED_ML_PER_HR ? 'running' : 'not-flowing'
}

/**
 * mL that have left this bottle: its size minus what is left. NaN when either is
 * unknown, and NaN with no bottle hung. Older firmware (no bottlePresent) cannot tell
 * a bottle that ran dry from no bottle, so an empty reading claims nothing there.
 */
export function givenMl(reading) {
  if (reading?.bottlePresent === false) return NaN
  if (reading?.bottleEmpty && reading?.bottlePresent !== true) return NaN
  const volume = bottleVolumeMl(reading)
  const left = remainingMl(reading, volume)
  if (!Number.isFinite(volume) || !Number.isFinite(left)) return NaN
  return Math.min(volume, Math.max(0, volume - left))
}

/**
 * The latest unbroken stretch of flow in the history, oldest sample first.
 * Stops shorter than FLOW_GAP_MS are ignored. `atLeast` is true when the stretch
 * starts at the edge of what was read (or after a gap in the data), so the real
 * start may be earlier.
 * @param {{ t: number, flowRateMlPerHr: number }[]} history
 * @param {number} nowMs
 * @returns {{ startMs: number, durationMs: number, atLeast: boolean } | null} null when not flowing now
 */
export function flowingStretch(history, nowMs, gapMs = FLOW_GAP_MS) {
  const s = (history ?? []).filter((x) => Number.isFinite(x?.t) && Number.isFinite(x?.flowRateMlPerHr))
  const flowing = (x) => x.flowRateMlPerHr > FLOW_STOPPED_ML_PER_HR
  let i = s.length - 1
  while (i >= 0 && !flowing(s[i])) i--
  if (i < 0 || nowMs - s[i].t > gapMs) return null

  let start = s[i].t
  let atLeast = true
  for (let j = i - 1; j >= 0; j--) {
    const x = s[j]
    if (start - x.t > gapMs) {
      // A stopped sample this far back means the flow really stopped; a flowing one means the data has a hole.
      atLeast = flowing(x)
      break
    }
    if (flowing(x)) start = x.t
  }
  return { startMs: start, durationMs: Math.max(0, nowMs - start), atLeast }
}

/**
 * When the bottle should run out at the current flow, or NaN when that cannot be
 * said honestly (sensor off, unit quiet, empty, not flowing).
 */
export function endsAtMs(bed, nowMs) {
  if (!bed || bed.unitOffline || bed.loadCellOffline || bed.noBottle || bed.reading?.bottleEmpty) return NaN
  const eta = timeToEmptyMs(bed.reading, bottleVolumeMl(bed.reading))
  return Number.isFinite(eta) ? nowMs + eta : NaN
}
