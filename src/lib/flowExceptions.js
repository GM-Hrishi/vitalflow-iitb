import { FLOW_STOPPED_ML_PER_HR } from './constants.js'
import { formatDuration } from './derive.js'

/**
 * Flow exceptions: what the line actually did compared with the order.
 *
 * Works from the same per-second history the trend chart draws, so the numbers
 * on the ward page, the bed page and the chart cannot disagree. Delivered
 * volume is the flow integrated over time; expected volume is the prescribed
 * rate over the same span.
 */

/** Gaps longer than this (a sensor drop-out) are not counted as flowing time. */
const MAX_GAP_MS = 30_000
/** Time outside the allowed band before it is worth reporting. */
const MIN_OUTSIDE_MS = 10_000
/** How far back the report looks. */
const WINDOW_MS = 8 * 3_600_000

/**
 * @param {import('./telemetry.jsx').WardBed} bed
 * @param {number} defaultDeviationPct
 * @param {number} now
 * @returns {null | {
 *   bedId: string, label: string, ward: string, kind: 'fast' | 'slow' | 'stopped',
 *   what: string, peakPct: number, deliveredMl: number, expectedMl: number,
 * }}
 */
export function flowExceptionFor(bed, defaultDeviationPct, now) {
  const rx = bed.prescribedFlowMlPerHr
  const samples = (bed.history ?? []).filter((s) => s.t >= now - WINDOW_MS && Number.isFinite(s.flowRateMlPerHr))
  if (!rx || samples.length < 2 || bed.channel === 'offline') return null

  const band = (bed.flowDeviationPct ?? defaultDeviationPct) / 100
  let outsideMs = 0
  let delivered = 0
  let peak = 0
  let fastMs = 0
  let slowMs = 0
  for (let i = 1; i < samples.length; i++) {
    const dt = samples[i].t - samples[i - 1].t
    if (dt <= 0 || dt > MAX_GAP_MS) continue
    const flow = samples[i].flowRateMlPerHr
    delivered += (flow * dt) / 3_600_000
    const dev = flow / rx - 1
    if (flow > FLOW_STOPPED_ML_PER_HR && Math.abs(dev) > band) {
      outsideMs += dt
      if (dev > 0) fastMs += dt
      else slowMs += dt
      if (Math.abs(dev) > Math.abs(peak)) peak = dev
    }
  }
  const spanMs = samples[samples.length - 1].t - samples[0].t
  const expected = (rx * spanMs) / 3_600_000

  const base = {
    bedId: bed.id,
    label: bed.label,
    ward: bed.ward ?? 'Unassigned',
    deliveredMl: delivered,
    expectedMl: expected,
  }

  if (bed.alerts.some((a) => a.kind === 'bottle-empty')) {
    return { ...base, kind: 'stopped', what: 'Bag ran empty and flow stopped', peakPct: -100 }
  }
  if (bed.alerts.some((a) => a.kind === 'flow-stopped')) {
    return { ...base, kind: 'stopped', what: 'Flow stopped with fluid still in the bag', peakPct: -100 }
  }
  if (outsideMs >= MIN_OUTSIDE_MS) {
    const fast = fastMs >= slowMs
    return {
      ...base,
      kind: fast ? 'fast' : 'slow',
      what: fast
        ? `Ran fast for ${formatDuration(outsideMs)}`
        : `Ran slow for ${formatDuration(outsideMs)}`,
      peakPct: Math.round(peak * 100),
    }
  }
  // The alarm is already firing but the history is too short to measure yet
  // (just after a reload): report it from the live ratio rather than hide it.
  const live = bed.alerts.find((x) => x.kind === 'flow-high' || x.kind === 'flow-low')
  if (live && Number.isFinite(bed.flowRateMlPerHr)) {
    const dev = Math.round((bed.flowRateMlPerHr / rx - 1) * 100)
    return {
      ...base,
      kind: dev > 0 ? 'fast' : 'slow',
      what: dev > 0 ? 'Running fast right now' : 'Running slow right now',
      peakPct: dev,
    }
  }
  return null
}

/** Exceptions for every bed that has one, worst first. */
export function flowExceptions(beds, defaultDeviationPct, now) {
  const rank = { stopped: 0, fast: 1, slow: 2 }
  return beds
    .map((bed) => flowExceptionFor(bed, defaultDeviationPct, now))
    .filter(Boolean)
    .sort((a, b) => rank[a.kind] - rank[b.kind] || Math.abs(b.peakPct) - Math.abs(a.peakPct))
}
