import { ENDS_FAR_MS, bottleStatus, bottleVolumeMl, endsAtMs, flowingStretch, givenMl } from '../lib/bottle.js'
import { formatDuration } from '../lib/derive.js'
import { formatClock } from '../lib/format.js'
import { StatusTag } from './StatusTag.jsx'

const TAG = {
  running: ['normal', 'ok', 'Running'],
  'not-flowing': ['neutral', 'stalled', 'Not flowing'],
  'no-bottle': ['neutral', 'drop', 'No bottle'],
  empty: ['critical', 'high', 'Empty'],
  'sensor-offline': ['offline', 'offline', 'Sensor offline'],
}

/** This bottle, worked out from the weight the unit sends. Nothing to start, stop or type in. */
export function BottlePanel({ bed, now }) {
  const r = bed.reading
  const status = bottleStatus(bed)
  const [variant, icon, word] = TAG[status]
  const volume = bottleVolumeMl(r)
  const given = givenMl(r)
  const pct = Number.isFinite(given) && Number.isFinite(volume) ? Math.round((given / volume) * 100) : NaN
  const stretch = status === 'running' ? flowingStretch(bed.history, now) : null
  const ends = endsAtMs(bed, now)

  let flowingFor = '—'
  if (stretch) flowingFor = `${stretch.atLeast ? 'at least ' : ''}${formatDuration(stretch.durationMs)}`
  else if (status === 'running' && !bed.trendReady) flowingFor = 'Working it out…'

  let endsText = '—'
  if (status === 'empty') endsText = 'Empty now'
  else if (Number.isFinite(ends)) {
    endsText = ends - now >= ENDS_FAR_MS ? 'More than 24 h away' : `${formatClock(ends)} (in ${formatDuration(ends - now)})`
  }

  return (
    <section className="vf-panel vf-stack" aria-labelledby="bottle-h">
      <div className="vf-panel-head">
        <h2 id="bottle-h" className="vf-subhead">
          This bottle
        </h2>
        <StatusTag variant={variant} icon={icon}>
          {word}
        </StatusTag>
      </div>
      {status === 'sensor-offline' && (
        <p className="vf-small vf-muted">How much has been given is unknown until the weight sensor is connected again.</p>
      )}
      {status === 'empty' && (
        <p className="vf-small vf-muted">
          {r.bottlePresent === true
            ? 'This bottle has run dry.'
            : 'Empty, or no bottle on the sensor. Counting starts again when a bottle is hung.'}
        </p>
      )}
      {status === 'no-bottle' && (
        <p className="vf-small vf-muted">No bottle on the hook. Counting starts when a bottle is hung.</p>
      )}
      {status !== 'sensor-offline' && status !== 'no-bottle' && (
        <>
          <div className="vf-vital">
            <span className="vf-vital-head">Given so far</span>
            <span className="vf-vital-val">
              <span className="vf-num-m">{Number.isFinite(given) ? Math.round(given) : '—'}</span>
              {Number.isFinite(given) && (
                <span className="vf-unit">{Number.isFinite(volume) ? `mL of ${Math.round(volume)} mL` : 'mL'}</span>
              )}
            </span>
            {Number.isFinite(pct) && (
              <span className="vf-level">
                <span className="vf-level-bar" aria-hidden="true">
                  <span className="vf-level-fill" style={{ width: `${Math.min(100, Math.max(0, pct))}%` }} />
                </span>
                <span className="vf-level-val">{pct} %</span>
              </span>
            )}
          </div>
          <dl className="vf-divide" style={{ margin: 0 }}>
            <div className="vf-kv">
              <dt>Flowing for</dt>
              <dd>{flowingFor}</dd>
            </div>
            <div className="vf-kv">
              <dt>Ends at about</dt>
              <dd>{endsText}</dd>
            </div>
            <div className="vf-kv">
              <dt>Bottle size</dt>
              <dd>{Number.isFinite(volume) ? `${Math.round(volume)} mL` : '—'}</dd>
            </div>
          </dl>
        </>
      )}
      <p className="vf-caption">
        Worked out from the bottle weight: given is the bottle size minus what is left. Flowing time uses the last hour of
        readings and ignores pauses under a minute. VitalFlow does not control the drip.
      </p>
    </section>
  )
}
