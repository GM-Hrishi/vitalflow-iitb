import { lazy, Suspense } from 'react'
import { Link, useParams } from 'react-router'

import { AlarmBanner } from '../components/AlarmBanner.jsx'
import { BottlePanel } from '../components/BottlePanel.jsx'
import { BottleGlyph } from '../components/BottleLevel.jsx'
import { DataGate } from '../components/DataGate.jsx'
import { FlowBand } from '../components/FlowBand.jsx'
import { Icon } from '../components/Icon.jsx'
import { Note } from '../components/Note.jsx'
import { PatientPanel } from '../components/PatientPanel.jsx'
import { SkeletonBar } from '../components/Skeleton.jsx'
import { StatusTag } from '../components/StatusTag.jsx'
import { SyncStatus } from '../components/SyncStatus.jsx'
import { VitalReadout } from '../components/VitalReadout.jsx'
import { TIER_WORD } from '../lib/alarms.js'
import { bottleSeverity, flowSeverity, heartSeverity, orderedRate, vitalFoot } from '../lib/bedView.js'
import { formatClock, formatValue } from '../lib/format.js'
import { remainingMl } from '../lib/derive.js'
import { bedLabel } from '../lib/reading.js'
import { useTelemetry } from '../lib/telemetry.jsx'
import { usePageMeta } from '../lib/usePageMeta.js'

const FlowChart = lazy(() => import('../components/FlowChart.jsx'))

export function Component() {
  const { id = '' } = useParams()
  usePageMeta(bedLabel(id), `Live flow, bottle level, vitals, time to empty and alarms for ${bedLabel(id)}.`, { noindex: true })
  return (
    <>
      <Link className="vf-crumb" to="/">
        <Icon name="back" />
        Ward
      </Link>
      <DataGate skeletonLabel="Loading bed">
        <BedDetail id={id} />
      </DataGate>
    </>
  )
}

function BedDetail({ id }) {
  const { beds, now, connected, mock } = useTelemetry()
  const bed = beds.find((b) => b.id === id)

  if (!bed) {
    return (
      <div className="vf-empty vf-narrow">
        <h1 className="vf-title-l">{bedLabel(id)} is not reporting</h1>
        <p className="vf-small vf-muted">This bed has not sent any data since you opened the dashboard.</p>
        <Link className="vf-btn vf-btn-primary" to="/">
          Back to the ward
        </Link>
      </div>
    )
  }

  const r = bed.reading
  const rx = orderedRate(bed)
  const top = bed.alarms[0]

  return (
    <>
      <header className="vf-pagehead">
        <h1>{bed.label}</h1>
        <div className="vf-summary">
          <SyncStatus bed={bed} now={now} />
          {r.wifiSsid && (
            <span className="vf-sync">
              <Icon name="wifi" size="s" />
              {r.wifiSsid}
              {Number.isFinite(r.rssi) ? `, ${r.rssi} dBm` : ''}
            </span>
          )}
          {bed.vitalsOff && <StatusTag variant="neutral">Vitals off</StatusTag>}
        </div>
        <PatientPanel bed={bed} />
      </header>

      {!connected && !mock && (
        <Note tone="offline">
          <b>Connection to the database lost.</b> Showing the last data received.
        </Note>
      )}

      {top && <AlarmBanner alarm={top} bedLabel={bed.label} />}
      {bed.alarms.length > 1 && (
        <section className="vf-panel" aria-labelledby="also-h">
          <h2 id="also-h" className="vf-label">
            Other alarms on this bed
          </h2>
          <ul className="vf-alarm-list">
            {bed.alarms.slice(1).map((a) => (
              <li key={a.kind}>
                <Icon name={a.icon} />
                <span>
                  <b>
                    {TIER_WORD[a.tier]}: {a.label}
                  </b>
                  {a.detail && <span className="vf-small vf-muted"> {a.detail}</span>}
                </span>
              </li>
            ))}
          </ul>
        </section>
      )}

      {bed.unitOffline && (
        <Note tone="offline">
          <b>These are the last values the unit sent.</b> They are not live.
        </Note>
      )}

      <div className={`vf-detail${bed.unitOffline ? ' vf-stale' : ''}`}>
        <div className="vf-detail-col">
          <BottlePanel bed={bed} now={now} />
          <section className="vf-panel vf-stack" aria-labelledby="trend-h">
            <h2 id="trend-h" className="vf-subhead">
              Flow trend
            </h2>
            <Suspense fallback={<SkeletonBar height={240} />}>
              <FlowChart series={bed.history} ready={bed.trendReady} rx={rx ?? undefined} devPct={r.cfg?.devPct} />
            </Suspense>
          </section>
          <FlowPanel bed={bed} rx={rx} />
        </div>
        <div className="vf-detail-col">
          <VitalsPanel bed={bed} />
          <LimitsPanel bed={bed} />
        </div>
      </div>
    </>
  )
}

function FlowPanel({ bed, rx }) {
  const r = bed.reading
  const flowSev = flowSeverity(bed)
  const bottleSev = bottleSeverity(bed)
  const volume = r.capacityMl ?? r.cfg?.volumeMl
  const left = remainingMl(r, volume)
  return (
    <section className="vf-panel vf-stack" aria-labelledby="flow-h">
      <h2 id="flow-h" className="vf-subhead">
        Flow and bottle
      </h2>
      {bed.loadCellOffline ? (
        <Note tone="offline">
          <b>Weight sensor offline.</b> Bottle weight and flow are unknown until it is connected again.
        </Note>
      ) : bed.noBottle ? (
        <Note tone="info">
          <b>No bottle hung.</b> Flow and bottle level show once a bottle is on the hook.
        </Note>
      ) : (
        <div className="vf-hero">
          <BottleGlyph pct={r.bottlePercentRemaining} lowPct={r.cfg?.lowPct} sev={bottleSev} />
          <div className="vf-hero-main">
            <span className="vf-vital-head">Flow</span>
            <span className={`vf-vital-val${flowSev ? ` vf-sev-${flowSev}` : ''}`}>
              <span className="vf-num-xl">{formatValue(r.flowRateMlPerHr)}</span>
              <span className="vf-unit">mL/h</span>
            </span>
            <FlowBand flow={r.flowRateMlPerHr} rx={rx} devPct={r.cfg?.devPct} sev={flowSev} />
            <span className="vf-small vf-muted">
              {rx ? `Ordered ${rx} mL/h, alarm at ±${r.cfg?.devPct ?? '—'}%` : 'No rate ordered'}
              {Number.isFinite(r.dropsPerMin) ? ` · about ${Math.round(r.dropsPerMin)} drops/min` : ''}
            </span>
          </div>
        </div>
      )}
      {!bed.loadCellOffline && !bed.noBottle && (
        <dl className="vf-divide" style={{ margin: 0 }}>
          <div className="vf-kv">
            <dt>Bottle</dt>
            <dd className={bottleSev ? `vf-sev-${bottleSev}` : undefined}>
              {r.bottleEmpty ? 'Empty' : `${formatValue(r.bottlePercentRemaining)} %`}
              {Number.isFinite(left) && Number.isFinite(volume) ? `, ${Math.round(left)} of ${Math.round(volume)} mL` : ''}
            </dd>
          </div>
          <div className="vf-kv">
            <dt>Weight on the sensor</dt>
            <dd>{formatValue(r.weightGrams, 1)} g</dd>
          </div>
        </dl>
      )}
    </section>
  )
}

const RHYTHM_WORD = { regular: 'Regular rhythm', irregular: 'Irregular rhythm', unknown: 'Rhythm not known yet' }

function VitalsPanel({ bed }) {
  const r = bed.reading
  const hrSev = heartSeverity(bed)
  return (
    <section className="vf-panel vf-stack" aria-labelledby="vit-h">
      <h2 id="vit-h" className="vf-subhead">
        Vitals
      </h2>
      {bed.vitalsOff ? (
        <Note tone="info">
          <b>Vitals off.</b> Heart rate and SpO₂ are switched off on this unit. You can turn them on in{' '}
          <Link to={`/settings?bed=${bed.id}`} style={{ color: 'var(--primary)', fontWeight: 600 }}>
            Settings
          </Link>
          .
        </Note>
      ) : (
        <>
          <div className="vf-readouts">
            <VitalReadout
              icon="heart"
              label="Heart rate"
              value={Number.isFinite(r.heartRate) ? Math.round(r.heartRate) : undefined}
              unit="bpm"
              sev={hrSev}
              foot={Number.isFinite(r.heartRate) ? RHYTHM_WORD[r.rhythm] : vitalFoot(r)}
            />
            <VitalReadout
              label="SpO₂"
              value={Number.isFinite(r.spo2) ? Math.round(r.spo2) : undefined}
              unit="%"
              foot={Number.isFinite(r.spo2) ? 'Not yet validated' : vitalFoot(r)}
            />
          </div>
          {Number.isFinite(r.hrLow) && Number.isFinite(r.hrHigh) ? (
            <p className="vf-small vf-muted">
              Usual heart rate for this patient: {r.hrLow} to {r.hrHigh} bpm.
            </p>
          ) : (
            Number.isFinite(r.baselinePct) &&
            r.baselinePct < 100 && <p className="vf-small vf-muted">Learning this patient's usual heart rate: {Math.round(r.baselinePct)} %.</p>
          )}
        </>
      )}
      {r.bpOn && (
        <div className="vf-bp">
          {r.bpEst ? (
            <VitalReadout
              icon="flask"
              label="BP estimate · experimental"
              value={`${r.bpEst.sys}/${r.bpEst.dia}`}
              unit="mmHg"
              big={false}
              foot={`Trend estimate, not a measurement. Cuff reading at ${formatClock(r.bpEst.calAt)}.`}
            />
          ) : (
            <p className="vf-small vf-muted">
              <b>BP estimate is on.</b> It needs one cuff reading before it can show a trend. Enter it in Settings.
            </p>
          )}
        </div>
      )}
      <p className="vf-caption">Prototype readings. Not for diagnosis.</p>
    </section>
  )
}

function LimitsPanel({ bed }) {
  const c = bed.reading.cfg
  return (
    <section className="vf-panel vf-stack" aria-labelledby="lim-h">
      <div className="vf-panel-head">
        <h2 id="lim-h" className="vf-subhead">
          Order and limits
        </h2>
        <Link className="vf-btn vf-btn-secondary" to={`/settings?bed=${bed.id}`}>
          Change in Settings
        </Link>
      </div>
      {c ? (
        <dl className="vf-divide" style={{ margin: 0 }}>
          <div className="vf-kv">
            <dt>Ordered rate</dt>
            <dd>{c.rxMlHr > 0 ? `${c.rxMlHr} mL/h` : 'No order'}</dd>
          </div>
          <div className="vf-kv">
            <dt>Flow alarm when off by more than</dt>
            <dd>{c.devPct} %</dd>
          </div>
          <div className="vf-kv">
            <dt>Low volume alarm below</dt>
            <dd>{c.lowPct} %</dd>
          </div>
          <div className="vf-kv">
            <dt>Bottle size</dt>
            <dd>{c.volumeMl} mL</dd>
          </div>
        </dl>
      ) : (
        <p className="vf-small vf-muted">This unit has not sent its settings yet.</p>
      )}
    </section>
  )
}
