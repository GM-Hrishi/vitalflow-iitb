import { AlarmBanner } from '../components/AlarmBanner.jsx'
import { BedRow, BedRowHead } from '../components/BedRow.jsx'
import { DataGate } from '../components/DataGate.jsx'
import { Note } from '../components/Note.jsx'
import { tierCounts } from '../lib/bedView.js'
import { useTelemetry } from '../lib/telemetry.jsx'
import { usePageMeta } from '../lib/usePageMeta.js'

export function Component() {
  usePageMeta('Ward overview', 'Every bed on the ward, worst alarm first, with bottle level, flow and heart rate.', { noindex: true })
  return (
    <>
      <div className="vf-pagehead">
        <h1>Ward</h1>
      </div>
      <DataGate skeletonLabel="Loading beds">
        <Beds />
      </DataGate>
    </>
  )
}

function Beds() {
  const { sorted, now, connected, mock } = useTelemetry()
  const top = sorted[0]
  const counts = tierCounts(sorted)

  if (sorted.length === 0) {
    return (
      <div className="vf-empty vf-narrow">
        <h2 className="vf-title-m">No beds yet</h2>
        <p className="vf-small vf-muted">A bed appears here as soon as its unit sends its first reading.</p>
      </div>
    )
  }

  return (
    <>
      {!connected && !mock && (
        <Note tone="offline">
          <b>Connection to the database lost.</b> Showing the last data received. Unit status is paused until the
          connection returns.
        </Note>
      )}
      {top?.alarms[0] && top.tier !== 'none' && (
        <AlarmBanner alarm={top.alarms[0]} bedLabel={top.label} bedId={top.id} extra={top.alarms.length - 1} />
      )}
      <p className="vf-small vf-muted" aria-live="off">
        {sorted.length} {sorted.length === 1 ? 'bed' : 'beds'} · {counts.high} High · {counts.medium} Medium
      </p>
      <div className="vf-list vf-divide">
        <BedRowHead />
        {sorted.map((bed) => (
          <BedRow key={bed.id} bed={bed} now={now} />
        ))}
      </div>
    </>
  )
}
