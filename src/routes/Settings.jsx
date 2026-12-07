import { useSearchParams } from 'react-router'

import { DataGate } from '../components/DataGate.jsx'
import { NumberField } from '../components/NumberField.jsx'
import { Note } from '../components/Note.jsx'
import { Switch } from '../components/Switch.jsx'
import { UnitTestPanel } from '../components/UnitTestPanel.jsx'
import { DemoOnly, WriteStatus } from '../components/WriteStatus.jsx'
import { StatusTag } from '../components/StatusTag.jsx'
import { validateBpCalDraft, validateCfgDraft } from '../lib/control.js'
import { writes } from '../lib/controlClient.js'
import { isDirty } from '../lib/formSync.js'
import { formatClock } from '../lib/format.js'
import { useTelemetry } from '../lib/telemetry.jsx'
import { useSyncedForm, useWrite } from '../lib/useControl.js'
import { isPending } from '../lib/writes.js'
import { usePageMeta } from '../lib/usePageMeta.js'

export function Component() {
  usePageMeta('Bed settings', 'Prescribed rate, alarm limits, vitals and blood pressure estimate switches, and speaker and LED tests, for one bed.', { noindex: true })
  return (
    <>
      <div className="vf-pagehead">
        <h1>Settings</h1>
      </div>
      <DataGate skeletonLabel="Loading settings">
        <BedSettings />
      </DataGate>
    </>
  )
}

function BedSettings() {
  const { beds, mock } = useTelemetry()
  const [params, setParams] = useSearchParams()
  const list = [...beds].sort((a, b) => a.label.localeCompare(b.label, undefined, { numeric: true }))
  if (list.length === 0) {
    return (
      <div className="vf-empty vf-narrow">
        <h2 className="vf-title-m">No beds yet</h2>
        <p className="vf-small vf-muted">Settings are available once a unit has sent its first reading.</p>
      </div>
    )
  }
  const bed = list.find((b) => b.id === params.get('bed')) ?? list[0]

  return (
    <div className="vf-stack vf-narrow">
      <div className="vf-field">
        <label htmlFor="bed-pick">Bed</label>
        <div className="vf-input-wrap vf-select">
          <select id="bed-pick" className="vf-input" value={bed.id} onChange={(e) => setParams({ bed: e.target.value })}>
            {list.map((b) => (
              <option key={b.id} value={b.id}>
                {b.label}
              </option>
            ))}
          </select>
        </div>
      </div>
      {bed.unitOffline && (
        <Note tone="offline">
          <b>This unit is offline.</b> A change is saved in the database and the unit takes it when it is back online.
        </Note>
      )}
      {mock && <DemoOnly />}
      <CfgForm key={`${bed.id}-cfg`} bed={bed} />
      <VitalsSection key={`${bed.id}-vit`} bed={bed} />
      <BpSection key={`${bed.id}-bp`} bed={bed} />
      <UnitTestPanel key={`${bed.id}-test`} bed={bed} />
    </div>
  )
}

function CfgForm({ bed }) {
  const c = bed.reading.cfg
  const entry = useWrite(bed.id, 'cfg')
  const pending = isPending(entry)
  const unitFields = {
    rxMlHr: String(c?.rxMlHr ?? ''),
    devPct: String(c?.devPct ?? ''),
    lowPct: String(c?.lowPct ?? ''),
    volumeMl: String(c?.volumeMl ?? ''),
  }
  const { form, set, adopt } = useSyncedForm(unitFields)
  const check = validateCfgDraft(form.draft)
  const dirty = isDirty(form)
  const why = !dirty ? 'Change a number to save.' : !check.ok ? 'Fix the numbers marked above to save.' : null
  const fields = [
    ['rxMlHr', 'Ordered rate', 'mL/h', '0 means no rate is ordered.'],
    ['devPct', 'Flow alarm limit', '%', 'Alarm when flow is off the ordered rate by more than this. 5 to 80.'],
    ['lowPct', 'Low volume limit', '%', 'Alarm when the bottle is below this level. 1 to 50.'],
    ['volumeMl', 'Bottle size', 'mL', 'Full bottle volume. 50 to 5000.'],
  ]
  return (
    <section className="vf-panel" aria-labelledby="cfg-h">
      <h2 id="cfg-h" className="vf-subhead" style={{ marginBottom: 'var(--space-3)' }}>
        Order and limits
      </h2>
      {!c ? (
        <p className="vf-small vf-muted">This unit has not sent its settings yet, so they cannot be edited.</p>
      ) : (
        <form
          className="vf-stack"
          noValidate
          onSubmit={(e) => {
            e.preventDefault()
            if (check.ok && dirty && !pending) writes.send(bed.id, 'cfg', check.values)
          }}
        >
          {fields.map(([name, label, unit, hint]) => (
            <NumberField
              key={name}
              id={`cfg-${name}`}
              label={label}
              unit={unit}
              hint={hint}
              value={form.draft[name]}
              onChange={(v) => set(name, v)}
              error={dirty || form.draft[name] === '' ? check.errors[name] : undefined}
              conflict={form.conflicts[name]}
              onUseUnit={() => adopt(name)}
            />
          ))}
          <div className="vf-actions">
            <button type="submit" className="vf-btn vf-btn-primary" disabled={pending || !dirty || !check.ok} aria-describedby="cfg-why">
              Save settings
            </button>
          </div>
          {why && (
            <p className="vf-caption" id="cfg-why">
              {why}
            </p>
          )}
          <WriteStatus bedId={bed.id} writeKey="cfg" />
        </form>
      )}
    </section>
  )
}

/** One switch whose state is the unit's. It changes on screen only when the unit confirms. */
function SwitchRow({ bed, writeKey, label, checked, help }) {
  const entry = useWrite(bed.id, writeKey)
  return (
    <div className="vf-stack">
      <Switch
        label={label}
        checked={checked}
        disabled={isPending(entry)}
        describedBy={`${writeKey}-help`}
        onChange={(v) => writes.send(bed.id, writeKey, { v })}
      />
      <p className="vf-small vf-muted" id={`${writeKey}-help`}>
        {help}
      </p>
      <WriteStatus bedId={bed.id} writeKey={writeKey} />
    </div>
  )
}

function VitalsSection({ bed }) {
  return (
    <section className="vf-panel" aria-labelledby="vit-s-h">
      <h2 id="vit-s-h" className="vf-subhead" style={{ marginBottom: 'var(--space-3)' }}>
        Vitals
      </h2>
      <SwitchRow
        bed={bed}
        writeKey="vitalsOn"
        label="Heart rate and SpO₂"
        checked={bed.reading.vitalsOn !== false}
        help="When off, the unit stops reading the finger sensor and shows no heart rate, SpO₂ or heart alarms."
      />
    </section>
  )
}

function BpSection({ bed }) {
  const r = bed.reading
  const entry = useWrite(bed.id, 'bpCal')
  const pending = isPending(entry)
  const { form, set } = useSyncedForm({ sys: '', dia: '' })
  const check = validateBpCalDraft(form.draft)
  const dirty = isDirty(form)
  const why = !dirty ? 'Enter the cuff reading to save.' : !check.ok ? 'Fix the numbers marked above to save.' : null
  return (
    <section className="vf-panel vf-stack" aria-labelledby="bp-h">
      <div className="vf-panel-head">
        <h2 id="bp-h" className="vf-subhead">
          BP estimate
        </h2>
        <StatusTag variant="exp" icon="flask">
          Experimental
        </StatusTag>
      </div>
      <Note tone="info">
        <b>Trend estimate, not a measurement.</b> It comes from one finger sensor, is never used for alarms and is not stored. Enter one cuff
        reading so the unit can follow the trend from it.
      </Note>
      <SwitchRow
        bed={bed}
        writeKey="bpOn"
        label="BP estimate"
        checked={r.bpOn === true}
        help="Off by default. Needs a cuff reading before it shows anything."
      />
      <form
        className="vf-stack"
        noValidate
        onSubmit={(e) => {
          e.preventDefault()
          if (check.ok && dirty && !pending) writes.send(bed.id, 'bpCal', check.values, { prior: r.bpEst?.calAt })
        }}
      >
        <h3 className="vf-label">Cuff reading, taken now</h3>
        <NumberField
          id="bp-sys"
          label={'Top number (systolic)'}
          unit="mmHg"
          hint="70 to 250"
          value={form.draft.sys}
          onChange={(v) => set('sys', v)}
          error={dirty ? check.errors.sys : undefined}
        />
        <NumberField
          id="bp-dia"
          label={'Bottom number (diastolic)'}
          unit="mmHg"
          hint="40 to 150, lower than the top number"
          value={form.draft.dia}
          onChange={(v) => set('dia', v)}
          error={dirty ? check.errors.dia : undefined}
        />
        <div className="vf-actions">
          <button type="submit" className="vf-btn vf-btn-secondary" disabled={pending || !dirty || !check.ok} aria-describedby="bp-why">
            Save cuff reading
          </button>
        </div>
        {why && (
          <p className="vf-caption" id="bp-why">
            {why}
          </p>
        )}
        <WriteStatus bedId={bed.id} writeKey="bpCal" />
      </form>
      {r.bpEst && <p className="vf-small vf-muted">Last cuff reading used by the unit: {formatClock(r.bpEst.calAt)}.</p>}
    </section>
  )
}
