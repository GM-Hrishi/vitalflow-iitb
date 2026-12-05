import { writes } from '../lib/controlClient.js'
import { useTelemetry } from '../lib/telemetry.jsx'
import { useWrite } from '../lib/useControl.js'
import { Icon } from './Icon.jsx'
import { Note } from './Note.jsx'

/** "Demo only" line, shown wherever a control appears in demo mode. */
export function DemoOnly() {
  const { mock } = useTelemetry()
  return mock ? (
    <Note tone="info">
      <b>Demo only, not sent to a unit.</b> Changes here only affect the demo beds in this browser.
    </Note>
  ) : null
}

/** Sending, Sent, Applied by unit, or a plain retry message, for one sub-object of one bed. */
export function WriteStatus({ bedId, writeKey, id }) {
  const entry = useWrite(bedId, writeKey)
  if (!entry) return null
  const retry = (
    <button type="button" className="vf-btn vf-btn-secondary" onClick={() => writes.dismiss(bedId, writeKey)}>
      Try again
    </button>
  )
  let body
  switch (entry.phase) {
    case 'sending':
      body = (
        <span className="vf-sync" data-state="syncing">
          <Icon name="sync" size="s" />
          Sending…
        </span>
      )
      break
    case 'sent':
      body = (
        <span className="vf-sync" data-state={entry.unitOffline ? 'offline' : undefined}>
          <Icon name={entry.unitOffline ? 'offline' : 'check'} size="s" />
          {entry.unitOffline ? 'Sent. The unit is offline and will apply it when it is back.' : 'Sent. Waiting for the unit…'}
        </span>
      )
      break
    case 'applied':
      body = (
        <span className="vf-sync" style={{ color: 'var(--ok)' }}>
          <Icon name="ok" size="s" />
          Applied by unit
        </span>
      )
      break
    case 'saved':
      body = (
        <span className="vf-sync">
          <Icon name="check" size="s" />
          Sent. The unit shows the estimate once BP estimate is on.
        </span>
      )
      break
    case 'overtaken':
      body = <Note tone="change">The unit changed this after your request, so your change was not used. Check the values, then try again.</Note>
      break
    default:
      body = (
        <Note tone="error">
          <div className="vf-stack">
            <span>
              {entry.phase === 'timeout'
                ? 'The unit has not confirmed the change. Check that it is online, then try again.'
                : (entry.message ?? 'The change could not be sent. Try again.')}
            </span>
            <span>{retry}</span>
          </div>
        </Note>
      )
  }
  return (
    <div id={id} aria-live="polite" className="vf-write-status">
      {body}
    </div>
  )
}
