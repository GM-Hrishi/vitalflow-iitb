import { useEffect, useRef, useState } from 'react'

import { clearPatientId, savePatientId } from '../lib/patientClient.js'
import { PATIENT_ID_MAX, bedHolding, validatePatientId } from '../lib/patients.js'
import { bedLabel } from '../lib/reading.js'
import { useTelemetry } from '../lib/telemetry.jsx'
import { Icon } from './Icon.jsx'
import { Note } from './Note.jsx'

const PRIVACY = 'Hospital ID only. No names are stored.'
const SLOW_MS = 10_000

/** Runs one save or clear, with a plain message if it is slow or fails. */
function useSend() {
  const [state, setState] = useState({ phase: 'idle', msg: '' })
  const alive = useRef(true)
  useEffect(() => {
    alive.current = true
    return () => {
      alive.current = false
    }
  }, [])
  const run = async (job) => {
    setState({ phase: 'saving', msg: '' })
    const slow = setTimeout(() => {
      if (alive.current) setState({ phase: 'saving', msg: 'Still saving. Check the connection.' })
    }, SLOW_MS)
    try {
      await job()
      if (alive.current) setState({ phase: 'idle', msg: '' })
      return true
    } catch {
      if (alive.current) setState({ phase: 'error', msg: 'Not saved. Check the connection and try again.' })
      return false
    } finally {
      clearTimeout(slow)
    }
  }
  return { state, run }
}

function SendMessage({ state }) {
  if (state.phase === 'error') return <Note tone="error">{state.msg}</Note>
  if (state.phase === 'saving') {
    return (
      <p className="vf-sync" data-state="syncing" role="status">
        <Icon name="sync" size="s" />
        {state.msg || 'Saving…'}
      </p>
    )
  }
  return null
}

function IdForm({ bed, initial = '', onDone, onCancel }) {
  const { patients, mock } = useTelemetry()
  const [value, setValue] = useState(initial)
  const [touched, setTouched] = useState(false)
  const { state, run } = useSend()
  const check = validatePatientId(value)
  const other = check.ok ? bedHolding(patients, check.value, bed.id) : null
  let error
  if (touched && !check.ok) error = check.error
  else if (other) error = `${check.value} is already on ${bedLabel(other)}. Clear it there first.`
  const saving = state.phase === 'saving'
  const fieldId = `pid-${bed.id}`

  const submit = async (e) => {
    e.preventDefault()
    setTouched(true)
    if (!check.ok || other || saving) return
    if (check.value === initial) {
      onDone?.()
      return
    }
    if (await run(() => savePatientId(bed.id, check.value))) onDone?.()
  }

  return (
    <form className="vf-stack" onSubmit={submit} noValidate>
      <div className="vf-field" data-state={error ? 'invalid' : saving ? 'disabled' : undefined}>
        <label htmlFor={fieldId}>Patient ID</label>
        <div className="vf-input-wrap">
          <input
            id={fieldId}
            className="vf-input"
            autoComplete="off"
            autoCapitalize="characters"
            spellCheck={false}
            maxLength={PATIENT_ID_MAX + 10}
            value={value}
            disabled={saving}
            aria-invalid={error ? true : undefined}
            aria-describedby={`${fieldId}-note`}
            onChange={(e) => setValue(e.target.value)}
          />
        </div>
        {error ? (
          <p className="vf-hint" id={`${fieldId}-note`}>
            <Icon name="high" size="s" />
            {error}
          </p>
        ) : (
          <p className="vf-hint" id={`${fieldId}-note`}>
            Letters, numbers and hyphens, up to {PATIENT_ID_MAX}. {PRIVACY}
          </p>
        )}
      </div>
      <div className="vf-actions">
        <button type="submit" className="vf-btn vf-btn-primary" disabled={saving} aria-busy={saving || undefined}>
          Save
        </button>
        {onCancel && (
          <button type="button" className="vf-btn vf-btn-secondary" disabled={saving} onClick={onCancel}>
            Cancel
          </button>
        )}
      </div>
      <SendMessage state={state} />
      {mock && <p className="vf-caption">Demo: kept in this browser only.</p>}
    </form>
  )
}

/**
 * The bed's hospital patient ID. No ID: an "Assign patient ID" box. With one:
 * "Patient ID: X" with Edit and Clear (Clear asks first, inline).
 */
export function PatientPanel({ bed }) {
  const [mode, setMode] = useState(/** @type {'view' | 'edit' | 'clear'} */ ('view'))
  const { state, run } = useSend()
  const id = bed.patientId

  if (!id) {
    return (
      <section className="vf-panel vf-stack" aria-labelledby="pid-h">
        <h2 id="pid-h" className="vf-subhead">
          Assign patient ID
        </h2>
        <IdForm key="assign" bed={bed} onDone={() => setMode('view')} />
      </section>
    )
  }

  if (mode === 'edit') {
    return (
      <section className="vf-panel vf-stack" aria-labelledby="pid-h">
        <h2 id="pid-h" className="vf-subhead">
          Change patient ID
        </h2>
        <IdForm key="edit" bed={bed} initial={id} onDone={() => setMode('view')} onCancel={() => setMode('view')} />
      </section>
    )
  }

  const saving = state.phase === 'saving'
  return (
    <div className="vf-stack">
      <div className="vf-patient">
        <span>
          Patient ID: <b>{id}</b>
        </span>
        <button type="button" className="vf-btn vf-btn-ghost" onClick={() => setMode('edit')} disabled={saving}>
          <Icon name="edit" />
          Edit
        </button>
        {mode !== 'clear' && (
          <button type="button" className="vf-btn vf-btn-ghost" onClick={() => setMode('clear')} disabled={saving}>
            <Icon name="close" />
            Clear
          </button>
        )}
      </div>
      {mode === 'clear' && (
        <div className="vf-note vf-note-change" role="group" aria-label="Confirm clear patient ID">
          <Icon name="info" />
          <div className="vf-stack">
            <span>
              <b>Clear patient ID {id} from {bed.label}?</b> The bed keeps reporting; only the ID is removed.
            </span>
            <span className="vf-actions">
              <button
                type="button"
                className="vf-btn vf-btn-danger"
                disabled={saving}
                onClick={async () => {
                  if (await run(() => clearPatientId(bed.id))) setMode('view')
                }}
              >
                Yes, clear
              </button>
              <button type="button" className="vf-btn vf-btn-secondary" disabled={saving} onClick={() => setMode('view')}>
                Cancel
              </button>
            </span>
          </div>
        </div>
      )}
      <SendMessage state={state} />
    </div>
  )
}
