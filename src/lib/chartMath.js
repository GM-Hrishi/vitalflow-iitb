/** Chart arithmetic for the flow trend. Pure, no React, tested in node. */
import { formatClock } from './format.js'

/** Fewer points than this and the chart says "Collecting trend…". */
export const MIN_TREND_POINTS = 5

/** Smallest of 1, 2, 5 times a power of ten that is at least v. */
export function niceMax(v) {
  if (!(v > 0)) return 10
  const pow = 10 ** Math.floor(Math.log10(v))
  for (const m of [1, 2, 5, 10]) if (m * pow >= v) return m * pow
  return 10 * pow
}

/** Evenly spaced y ticks from 0 to max, `count` intervals. */
export function yTicks(max, count = 4) {
  return Array.from({ length: count + 1 }, (_, i) => (max / count) * i)
}

/** Latest, lowest and highest flow over the series. Undefined flow samples are skipped. */
export function summarize(series) {
  const flows = series.filter((s) => Number.isFinite(s.flowRateMlPerHr))
  if (flows.length === 0) return null
  const values = flows.map((s) => s.flowRateMlPerHr)
  return {
    count: flows.length,
    latest: flows[flows.length - 1].flowRateMlPerHr,
    min: Math.min(...values),
    max: Math.max(...values),
    from: flows[0].t,
    to: flows[flows.length - 1].t,
  }
}

/** Sentence that stands in for the chart for screen readers and anyone who prefers text. */
export function summaryText(sum, spanMin) {
  if (!sum) return 'No flow readings yet.'
  const r = (v) => Math.round(v)
  return `Flow over the last ${spanMin} min: now ${r(sum.latest)} mL/h, lowest ${r(sum.min)}, highest ${r(sum.max)} mL/h.`
}

/** The last `windowMs` of the series, ending at its newest sample (not at the browser clock). */
export function lastWindow(series, windowMs) {
  if (series.length === 0) return series
  const end = series[series.length - 1].t
  return series.filter((s) => s.t >= end - windowMs)
}

/**
 * SVG path strings, one per unbroken run. A `gap` marker (from chartPoints)
 * or a missing flow value ends a run, so the line never crosses an outage.
 * @param {({ t: number, flowRateMlPerHr?: number, gap?: boolean })[]} points
 * @param {(t: number) => number} x
 * @param {(v: number) => number} y
 */
export function linePaths(points, x, y) {
  const paths = []
  let run = []
  const flush = () => {
    if (run.length > 1) paths.push(run.map((p, i) => `${i ? 'L' : 'M'}${p[0].toFixed(1)} ${p[1].toFixed(1)}`).join(''))
    else if (run.length === 1) paths.push(`M${run[0][0].toFixed(1)} ${run[0][1].toFixed(1)}h0.1`)
    run = []
  }
  for (const p of points) {
    if (p.gap || !Number.isFinite(p.flowRateMlPerHr)) flush()
    else run.push([x(p.t), y(p.flowRateMlPerHr)])
  }
  flush()
  return paths
}

/** Clock labels for the time axis. */
export function timeTicks(from, to, count = 4) {
  if (!(to > from)) return [{ t: to, label: formatClock(to) }]
  return Array.from({ length: count + 1 }, (_, i) => {
    const t = from + ((to - from) / count) * i
    return { t, label: formatClock(t) }
  })
}
