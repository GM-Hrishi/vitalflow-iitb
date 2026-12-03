import { useState } from 'react'

import { infusionAction, validateInfusionDraft } from '../lib/control.js'
import { writes } from '../lib/controlClient.js'
import { isDirty } from '../lib/formSync.js'
import { isPending } from '../lib/writes.js'
import { useSyncedForm, useWrite } from '../lib/useControl.js'
import { Icon } from './Icon.jsx'
import { NumberField } from './NumberField.jsx'
import { DemoOnly, WriteStatus } from './WriteStatus.jsx'

const FIELDS = [
  ['doseVolumeMl', 'Dose volume', 'mL'],
  ['dosesTotal', 'Doses in total', undefined],
  ['dosesDone', 'Doses given', undefined],
]

/**
 * Start, Pause, Reset, Dose done, and the dose numbers. Every button sends the whole
 * infusion object with rev + 1, built from what the unit last reported. While a change
 * waits for the unit the buttons stay off, so two quick taps cannot send the same rev.
 */
export function InfusionControls({ bed }) {
  const unit = bed.reading.infusion
  const entry = useWrite(bed.id, 'infusion')
  const pending = isPending(entry)
  const [confirmReset, setConfirmReset] = useState(false)

  const unitFields = {
    doseVolumeMl: String(unit?.doseVolumeMl ?? ''),
    dosesTotal: String(unit?.dosesTotal ?? ''),
    dosesDone: String(unit?.dosesDone ?? ''),
  }
  const { form, set, adopt } = useSyncedForm(unitFields)
  const check = validateInfusionDraft(form.draft)
  const dirty = isDirty(form)

  const send = (fields) => writes.send(bed.id, 'infusion', fields, { rev: unit.rev })
  const act = (action) => {
    const r = infusionAction(action, unit)
    if (r.ok) send(r.fields)
  }

  const actions = [
    { id: 'start', label: unit?.state === 'paused' ? 'Resume' : 'Start', icon: 'next', primary: true },
    { id: 'pause', label: 'Pause', icon: 'stalled' },
    { id: 'doseDone', label: 'Dose done', icon: 'plus' },
  ].map((a) => ({ ...a, result: infusionAction(a.id, unit) }))
  const reset = infusionAction('reset', unit)
  const save = infusionAction('save', unit, check.ok ? check.values : undefined)

  const reasons = actions.filter((a) => !a.result.ok && unit).map((a) => `${a.label}: ${a.result.reason}`)
  if (unit && !reset.ok) reasons.push(`Reset: ${reset.reason}`)

  let saveReason = null
  if (!dirty) saveReason = 'Change a number to save.'
  else if (!check.ok) saveReason = 'Fix the numbers marked above to save.'

  return (
    <div className="vf-stack">
      <DemoOnly />
      <div className="vf-actions">
        {actions.map((a) => (
          <button
            key={a.id}
            type="button"
            className={`vf-btn ${a.primary ? 'vf-btn-primary' : 'vf-btn-secondary'}`}
            disabled={pending || !a.result.ok}
            aria-busy={pending || undefined}
            onClick={() => act(a.id)}
          >
            <Icon name={a.icon} />
            {a.label}
          </button>
        ))}
        {!confirmReset && (
          <button type="button" className="vf-btn vf-btn-danger" disabled={pending || !reset.ok} onClick={() => setConfirmReset(true)}>
            Reset
          </button>
        )}
      </div>
      {confirmReset && (
        <div className="vf-note vf-note-change" role="group" aria-label="Confirm reset">
          <Icon name="info" />
          <div className="vf-stack">
            <span>
              <b>Reset this course?</b> The timer and doses given go back to zero. Dose volume and total stay.
            </span>
            <span className="vf-actions">
              <button
                type="button"
                className="vf-btn vf-btn-danger"
                disabled={pending}
                onClick={() => {
                  setConfirmReset(false)
                  act('reset')
                }}
              >
                Yes, reset
              </button>
              <button type="button" className="vf-btn vf-btn-secondary" onClick={() => setConfirmReset(false)}>
                Cancel
              </button>
            </span>
          </div>
        </div>
      )}
      {reasons.length > 0 && (
        <ul className="vf-caption" style={{ margin: 0, paddingLeft: 'var(--space-4)' }}>
          {reasons.map((r) => (
            <li key={r}>{r}</li>
          ))}
        </ul>
      )}

      <form
        className="vf-stack"
        onSubmit={(e) => {
          e.preventDefault()
          if (save.ok && !pending) send(save.fields)
        }}
        noValidate
      >
        {FIELDS.map(([name, label, unitLabel]) => (
          <NumberField
            key={name}
            id={`inf-${name}`}
            label={label}
            unit={unitLabel}
            value={form.draft[name]}
            onChange={(v) => set(name, v)}
            error={dirty || form.draft[name] === '' ? check.errors[name] : undefined}
            conflict={form.conflicts[name]}
            onUseUnit={() => adopt(name)}
            disabled={!unit}
          />
        ))}
        <div className="vf-actions">
          <button type="submit" className="vf-btn vf-btn-secondary" disabled={pending || !save.ok || !dirty} aria-describedby="inf-save-why">
            Save numbers
          </button>
        </div>
        {saveReason && (
          <p className="vf-caption" id="inf-save-why">
            {saveReason}
          </p>
        )}
      </form>
      <WriteStatus bedId={bed.id} writeKey="infusion" />
    </div>
  )
}
