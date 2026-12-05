import { useEffect, useRef, useState } from 'react'

import { MIN_TREND_POINTS, lastWindow, linePaths, niceMax, summarize, summaryText, timeTicks, yTicks } from '../lib/chartMath.js'
import { chartPoints } from '../lib/flowHistory.js'
import { SkeletonBar } from './Skeleton.jsx'

const HEIGHT = 240
const MARGIN = { top: 24, right: 12, bottom: 44, left: 44 }
const WINDOW_MS = 60 * 60 * 1000

/** Width of an element, kept current. 0 until measured. */
function useWidth(ref) {
  const [width, setWidth] = useState(0)
  useEffect(() => {
    const el = ref.current
    if (!el) return undefined
    const observer = new ResizeObserver(([entry]) => setWidth(Math.floor(entry.contentRect.width)))
    observer.observe(el)
    return () => observer.disconnect()
  }, [ref])
  return width
}

/**
 * Flow over the last hour, drawn as plain SVG. Loaded on demand (lazy) so the ward
 * list does not pay for it. States: skeleton while history is being read,
 * "Collecting trend…" with too few points, then the chart with a text summary.
 *
 * @param {{ series: { t: number, flowRateMlPerHr?: number }[], ready: boolean, rx?: number, devPct?: number }} props
 */
export default function FlowChart({ series, ready, rx, devPct }) {
  const box = useRef(null)
  const width = useWidth(box)
  const windowed = lastWindow(series, WINDOW_MS)
  const sum = summarize(windowed)
  const enough = sum !== null && sum.count >= MIN_TREND_POINTS

  let body
  if (!ready && !enough) {
    body = (
      <div className="vf-chart-state" aria-busy="true" aria-label="Loading flow trend" role="status">
        <SkeletonBar height={HEIGHT - 32} />
      </div>
    )
  } else if (!enough) {
    body = (
      <div className="vf-chart-state vf-empty" role="status">
        <p className="body-strong">Collecting trend…</p>
        <p className="vf-small vf-muted">The chart appears once a few minutes of flow readings have arrived.</p>
      </div>
    )
  } else if (width > 0) {
    body = <Chart width={width} windowed={windowed} sum={sum} rx={rx} devPct={devPct} />
  }

  const spanMin = sum ? Math.max(1, Math.round((sum.to - sum.from) / 60_000)) : 0
  return (
    <figure className="vf-chart" ref={box}>
      {body}
      {enough && <figcaption className="vf-small">{summaryText(sum, spanMin)}</figcaption>}
    </figure>
  )
}

function Chart({ width, windowed, sum, rx, devPct }) {
  const hasBand = rx > 0 && devPct > 0
  const lo = hasBand ? rx * (1 - devPct / 100) : 0
  const hi = hasBand ? rx * (1 + devPct / 100) : 0
  const yMax = niceMax(Math.max(sum.max, hasBand ? hi : 0) * 1.05)
  const innerW = width - MARGIN.left - MARGIN.right
  const innerH = HEIGHT - MARGIN.top - MARGIN.bottom
  const x = (t) => MARGIN.left + ((t - sum.from) / Math.max(1, sum.to - sum.from)) * innerW
  const y = (v) => MARGIN.top + innerH - (v / yMax) * innerH
  const paths = linePaths(chartPoints(windowed, 240), x, y)
  const last = windowed[windowed.length - 1]
  const ticks = yTicks(yMax, 4)
  const xTicks = timeTicks(sum.from, sum.to, width < 480 ? 2 : 4)

  return (
    <svg width={width} height={HEIGHT} viewBox={`0 0 ${width} ${HEIGHT}`} aria-hidden="true" className="vf-chart-svg">
      {ticks.map((v) => (
        <g key={v}>
          <line x1={MARGIN.left} x2={width - MARGIN.right} y1={y(v)} y2={y(v)} className="vf-chart-grid" />
          <text x={MARGIN.left - 6} y={y(v) + 4} textAnchor="end" className="vf-chart-text">
            {Math.round(v)}
          </text>
        </g>
      ))}
      <text x={MARGIN.left - 6} y={12} textAnchor="end" className="vf-chart-text">
        mL/h
      </text>
      {hasBand && (
        <g>
          <rect x={MARGIN.left} y={y(hi)} width={innerW} height={Math.max(1, y(lo) - y(hi))} className="vf-chart-band" />
          <text x={MARGIN.left + 6} y={Math.max(y(hi) + 14, 20)} className="vf-chart-text vf-chart-halo">
            Ordered {rx} mL/h, ±{devPct}%
          </text>
        </g>
      )}
      {paths.map((d, i) => (
        <path key={i} d={d} className="vf-chart-line" />
      ))}
      {Number.isFinite(last?.flowRateMlPerHr) && <circle cx={x(last.t)} cy={y(last.flowRateMlPerHr)} r="4" className="vf-chart-dot" />}
      {xTicks.map((tick, i) => (
        <text key={i} x={x(tick.t)} y={HEIGHT - 22} textAnchor={i === 0 ? 'start' : i === xTicks.length - 1 ? 'end' : 'middle'} className="vf-chart-text">
          {tick.label}
        </text>
      ))}
      <text x={MARGIN.left + innerW / 2} y={HEIGHT - 4} textAnchor="middle" className="vf-chart-text">
        Time of day (24 h, unit clock)
      </text>
    </svg>
  )
}
