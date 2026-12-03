/** On/off switch. Shows the unit's state; it changes only when the unit confirms. */
export function Switch({ label, checked, onChange, disabled, describedBy }) {
  return (
    <button
      type="button"
      role="switch"
      aria-checked={checked}
      aria-describedby={describedBy}
      className="vf-switch"
      disabled={disabled}
      onClick={() => onChange(!checked)}
    >
      <span className="vf-switch-track" aria-hidden="true" />
      <span>{label}</span>
      <span className="vf-switch-state" aria-hidden="true">
        {checked ? 'On' : 'Off'}
      </span>
    </button>
  )
}
