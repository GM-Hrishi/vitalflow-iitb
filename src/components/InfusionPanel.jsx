import { INFUSION_WORD, formatClock, formatElapsed } from '../lib/format.js'
import { InfusionControls } from './InfusionControls.jsx'
import { StatusTag } from './StatusTag.jsx'

const TAG = { idle: ['neutral', 'clock'], running: ['normal', 'ok'], paused: ['neutral', 'clock'], done: ['normal', 'check'] }

/** The unit's infusion as it reports it, with the controls to change it. */
export function InfusionPanel({ bed }) {
  const inf = bed.reading.infusion
  if (!inf) {
    return (
      <section className="vf-panel" aria-labelledby="inf-h">
        <h2 id="inf-h" className="vf-subhead">
          Infusion
        </h2>
        <p className="vf-small vf-muted">This unit has not sent infusion data yet.</p>
      </section>
    )
  }
  const [variant, icon] = TAG[inf.state]
  const by = inf.updatedBy === 'web' ? 'the website' : inf.updatedBy === 'device' ? 'the unit' : null
  return (
    <section className="vf-panel vf-stack" aria-labelledby="inf-h">
      <div className="vf-panel-head">
        <h2 id="inf-h" className="vf-subhead">
          Infusion
        </h2>
        <StatusTag variant={variant} icon={icon}>
          {INFUSION_WORD[inf.state]}
        </StatusTag>
      </div>
      <div className="vf-vital">
        <span className="vf-vital-head">Time running</span>
        <span className="vf-vital-val">
          <span className="vf-num-m" aria-label={`${formatElapsed(inf.elapsedSec)}, hours minutes seconds`}>
            {formatElapsed(inf.elapsedSec)}
          </span>
        </span>
      </div>
      <dl className="vf-divide" style={{ margin: 0 }}>
        <div className="vf-kv">
          <dt>Dose volume</dt>
          <dd>{inf.doseVolumeMl ?? '—'} mL</dd>
        </div>
        <div className="vf-kv">
          <dt>Doses given</dt>
          <dd>
            {inf.dosesDone ?? '—'} of {inf.dosesTotal ?? '—'}
          </dd>
        </div>
        {inf.startedAt > 0 && (
          <div className="vf-kv">
            <dt>Started</dt>
            <dd>{formatClock(inf.startedAt)}</dd>
          </div>
        )}
        {by && inf.updatedAt > 0 && (
          <div className="vf-kv">
            <dt>Last changed by</dt>
            <dd>
              {by}, {formatClock(inf.updatedAt)}
            </dd>
          </div>
        )}
      </dl>
      <InfusionControls bed={bed} />
      <p className="vf-caption">The timer only records what staff start. VitalFlow does not control the drip.</p>
    </section>
  )
}
