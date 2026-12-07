import { Link } from 'react-router'

import { bottleSeverity, flowSeverity, heartSeverity, orderedRate, rowReason } from '../lib/bedView.js'
import { ENDS_FAR_MS, endsAtMs } from '../lib/bottle.js'
import { formatAgo, formatClock } from '../lib/format.js'
import { BottleLevel } from './BottleLevel.jsx'
import { Icon } from './Icon.jsx'
import { PriorityLamp } from './PriorityLamp.jsx'
import { SyncStatus } from './SyncStatus.jsx'

/** Heart rate or SpO2 cell. Vitals off is a calm "Off", never a zero or an error. */
function VitalCell({ bed, value, label, sev }) {
  const { reading, vitalsOff } = bed
  if (vitalsOff) {
    return (
      <span className="vf-cell-v vf-muted" aria-label={`${label}: vitals off`}>
        Off
      </span>
    )
  }
  const shown = Number.isFinite(value)
  return (
    <span className={`vf-cell-v${sev ? ` vf-sev-${sev}` : ''}`} aria-label={shown ? undefined : `${label}: no reading`}>
      {shown ? Math.round(value) : '—'}
      {!shown && reading.signal === 'no-finger' && <span className="vf-sr"> no finger</span>}
    </span>
  )
}

/** One bed on the ward list. Stacked on phones, a table row from 720 px (container query). */
export function BedRow({ bed, now }) {
  const { reading: r } = bed
  const ago = bed.lastSeenAt === null ? '—' : formatAgo(now - bed.lastSeenAt)
  const prio = bed.unitOffline ? 'offline' : bed.tier
  const rx = orderedRate(bed)
  const flowSev = flowSeverity(bed)
  const pct = r.bottlePercentRemaining
  const ends = endsAtMs(bed, now)
  let endsText = 'Not flowing'
  if (bed.unitOffline || bed.loadCellOffline || bed.noBottle) endsText = '—'
  else if (r.bottleEmpty) endsText = 'Empty'
  else if (Number.isFinite(ends)) endsText = ends - now >= ENDS_FAR_MS ? 'Over 24 h' : formatClock(ends, true)

  return (
    <Link className="vf-bed" data-prio={prio} to={`/bed/${bed.id}`}>
      <PriorityLamp tier={bed.tier} offline={bed.unitOffline} />
      <span className="vf-bed-id">
        <span className="vf-bed-name">{bed.label}</span>
        <span className="vf-bed-pid">
          <span className="vf-sr">Patient ID: </span>
          {bed.patientId ?? 'No patient ID'}
        </span>
      </span>
      <span className="vf-bed-go">
        <Icon name="next" />
      </span>
      <span className="vf-bed-why">{rowReason(bed, ago)}</span>
      <span className="vf-bed-cells">
        <span>
          <span className="vf-cell-k">Bottle</span>
          {bed.loadCellOffline || bed.noBottle ? (
            <span className="vf-cell-v vf-muted">{bed.loadCellOffline ? 'No sensor' : 'No bottle'}</span>
          ) : (
            <BottleLevel
              pct={pct}
              lowPct={r.cfg?.lowPct}
              sev={bottleSeverity(bed)}
              label={r.bottleEmpty ? 'Empty' : undefined}
            />
          )}
        </span>
        <span>
          <span className="vf-cell-k">Flow</span>
          {bed.loadCellOffline || bed.noBottle ? (
            <span className="vf-cell-v vf-muted">—</span>
          ) : (
            <span className={`vf-cell-v${flowSev ? ` vf-sev-${flowSev}` : ''}`}>
              {Number.isFinite(r.flowRateMlPerHr) ? Math.round(r.flowRateMlPerHr) : '—'}{' '}
              <span className="vf-unit">{rx ? `/ ${rx} mL/h` : 'mL/h'}</span>
            </span>
          )}
        </span>
        <span className="c-hr">
          <span className="vf-cell-k">HR</span>
          <VitalCell bed={bed} value={r.heartRate} label="Heart rate" sev={heartSeverity(bed)} />
        </span>
        <span className="c-spo2">
          <span className="vf-cell-k">SpO₂</span>
          <VitalCell bed={bed} value={r.spo2} label="SpO2" />
        </span>
        <span className="c-timer">
          <span className="vf-cell-k">Ends</span>
          <span className="vf-cell-v">{endsText}</span>
        </span>
        <span className="c-conn">
          <span className="vf-cell-k">Connection</span>
          <SyncStatus bed={bed} now={now} compact />
        </span>
      </span>
    </Link>
  )
}

/** Column titles, shown from 720 px. Decorative: each cell carries its own label for assistive tech. */
export function BedRowHead() {
  return (
    <div className="vf-bed vf-bed-head" aria-hidden="true">
      <span />
      <span>Bed</span>
      <span>Status</span>
      <span>Bottle</span>
      <span>Flow / ordered</span>
      <span>HR</span>
      <span>SpO₂</span>
      <span className="c-timer">Ends</span>
      <span className="c-conn">Connection</span>
      <span />
    </div>
  )
}
