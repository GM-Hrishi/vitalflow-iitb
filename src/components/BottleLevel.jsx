/** Bar for rows and a bottle glyph for the detail page. `lowPct` draws the low-volume tick. */
export function BottleLevel({ pct, lowPct, sev, label }) {
  const known = Number.isFinite(pct)
  const width = known ? Math.min(100, Math.max(0, pct)) : 0
  return (
    <span className="vf-level" data-sev={sev}>
      <span className="vf-level-bar" role="img" aria-label={known ? `Bottle ${Math.round(width)} percent full` : 'Bottle level unknown'}>
        <span className="vf-level-fill" style={{ width: `${width}%` }} />
        {Number.isFinite(lowPct) && <span className="vf-level-mark" style={{ left: `${lowPct}%` }} />}
      </span>
      <span className="vf-level-val">{label ?? (known ? `${Math.round(width)}%` : '—')}</span>
    </span>
  )
}

export function BottleGlyph({ pct, lowPct, sev }) {
  const height = Number.isFinite(pct) ? Math.min(100, Math.max(0, pct)) : 0
  return (
    <div className="vf-bottle" data-sev={sev} aria-hidden="true">
      <span className="vf-bottle-fill" style={{ height: `${height}%` }} />
      {Number.isFinite(lowPct) && <span className="vf-bottle-mark" style={{ bottom: `${lowPct}%` }} />}
    </div>
  )
}
