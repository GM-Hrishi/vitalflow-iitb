import { Icon } from './Icon.jsx'

/**
 * Whole-number field with its label, unit, hint, inline error and the
 * "Changed on the unit" notice. The typed value is never replaced by the unit's.
 */
export function NumberField({ id, label, value, onChange, unit, hint, error, conflict, onUseUnit, disabled }) {
  const note = error ? `${id}-err` : hint ? `${id}-hint` : undefined
  const state = error ? 'invalid' : conflict !== undefined ? 'changed' : disabled ? 'disabled' : undefined
  return (
    <div className="vf-field" data-state={state}>
      <label htmlFor={id}>{label}</label>
      <div className="vf-input-wrap">
        <input
          id={id}
          className="vf-input"
          inputMode="numeric"
          autoComplete="off"
          value={value}
          disabled={disabled}
          aria-invalid={error ? true : undefined}
          aria-describedby={note}
          onChange={(e) => onChange(e.target.value)}
        />
        {unit && <span className="vf-input-suffix">{unit}</span>}
      </div>
      {error ? (
        <p className="vf-hint" id={`${id}-err`}>
          <Icon name="high" size="s" />
          {error}
        </p>
      ) : (
        hint && (
          <p className="vf-hint" id={`${id}-hint`}>
            {hint}
          </p>
        )
      )}
      {conflict !== undefined && (
        <div className="vf-note vf-note-change" role="status">
          <Icon name="sync" />
          <div>
            <b>Changed on the unit</b> to {conflict}. Saving will replace it.{' '}
            <button type="button" className="vf-btn vf-btn-ghost" onClick={onUseUnit}>
              Use unit value
            </button>
          </div>
        </div>
      )}
    </div>
  )
}
