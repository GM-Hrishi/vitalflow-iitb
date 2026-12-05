/**
 * Flow against the order. Scale 0 to 2x the ordered rate (or the flow, if higher).
 * Shaded box = ordered rate within the allowed deviation, line = ordered rate, diamond = now.
 */
export function FlowBand({ flow, rx, devPct, sev }) {
  if (!(rx > 0) || !Number.isFinite(flow)) return null
  const max = Math.max(rx * 2, flow * 1.05)
  const pos = (v) => `${Math.min(100, Math.max(0, (v / max) * 100))}%`
  const lo = rx * (1 - devPct / 100)
  const hi = rx * (1 + devPct / 100)
  return (
    <div
      className="vf-band"
      data-sev={sev}
      role="img"
      aria-label={`Flow ${Math.round(flow)} millilitres per hour. Ordered ${rx}, allowed ${Math.round(lo)} to ${Math.round(hi)}.`}
    >
      <span className="vf-band-track" />
      <span className="vf-band-ok" style={{ left: pos(lo), width: `${((hi - lo) / max) * 100}%` }} />
      <span className="vf-band-rx" style={{ left: pos(rx) }} />
      <span className="vf-band-now" style={{ left: pos(flow) }} />
    </div>
  )
}
