import { TEST_COLORS, TEST_PHRASES, newTestNonce } from '../lib/control.js'
import { writes } from '../lib/controlClient.js'
import { isPending } from '../lib/writes.js'
import { useWrite } from '../lib/useControl.js'
import { Icon } from './Icon.jsx'
import { Note } from './Note.jsx'

const phraseText = (id) => TEST_PHRASES.find((p) => p.id === id)?.text ?? id
const colorLabel = (id) => TEST_COLORS.find((c) => c.id === id)?.label ?? id

/** What the unit was asked to do, in words. */
function what(t) {
  return t.kind === 'say' ? `"${phraseText(t.id)}"` : `${colorLabel(t.id).toLowerCase()} on the LED`
}

function TestStatus({ bedId }) {
  const entry = useWrite(bedId, 'test')
  if (!entry) return null
  const t = entry.expected
  switch (entry.phase) {
    case 'sending':
      return (
        <p className="vf-sync" data-state="syncing" role="status">
          <Icon name="sync" size="s" />
          Sending…
        </p>
      )
    case 'sent':
      return entry.unitOffline ? (
        <Note tone="offline">The unit is offline. It skips tests older than 30 s, so this one will not run.</Note>
      ) : (
        <p className="vf-sync" data-state="syncing" role="status">
          <Icon name="sync" size="s" />
          Sent {what(t)}. The unit picks it up within about 5 s…
        </p>
      )
    case 'applied':
      return (
        <p className="vf-sync" role="status" style={{ color: 'var(--ok)' }}>
          <Icon name="ok" size="s" />
          {t.kind === 'say' ? `The unit played ${what(t)}.` : `The unit is showing ${what(t)} for 5 s.`}
        </p>
      )
    case 'no-voice':
      return <Note tone="error">The unit has no voice clips in its firmware, so it cannot speak. Its alarms still beep.</Note>
    case 'busy':
      return <Note tone="change">The unit is running its own speaker test. Try again when that finishes.</Note>
    case 'timeout':
      return (
        <Note tone="error">
          The unit did not confirm the test. Check that it is online and has the firmware with website tests.
        </Note>
      )
    default:
      return <Note tone="error">{entry.message ?? 'The test could not be sent. Try again.'}</Note>
  }
}

/** Plays one phrase or shows one LED colour on the unit, once, to check the hardware. */
export function UnitTestPanel({ bed }) {
  const entry = useWrite(bed.id, 'test')
  const busy = isPending(entry)
  const off = bed.unitOffline
  const send = (kind, id) => writes.send(bed.id, 'test', { kind, id, n: newTestNonce() })
  const disabled = busy || off

  return (
    <section className="vf-panel vf-stack" aria-labelledby="test-h">
      <div>
        <h2 id="test-h" className="vf-subhead">
          Test the unit
        </h2>
        <p className="vf-small vf-muted">
          For checking the speaker and the LED. Each tap runs once on the unit, within about 5 s. Nothing here changes a setting.
        </p>
      </div>
      {off && (
        <Note tone="offline">
          <b>This unit is offline.</b> Tests run only while it is online.
        </Note>
      )}

      <div className="vf-stack">
        <h3 className="vf-label" id="test-say-h">
          Speaker: play a phrase once
        </h3>
        <p className="vf-caption">Plays even when the unit is muted.</p>
        <div className="vf-test-grid" role="group" aria-labelledby="test-say-h">
          {TEST_PHRASES.map((p) => (
            <button key={p.id} type="button" className="vf-btn vf-btn-secondary vf-test-btn" disabled={disabled} onClick={() => send('say', p.id)}>
              {p.text}
            </button>
          ))}
        </div>
      </div>

      <div className="vf-stack">
        <h3 className="vf-label" id="test-led-h">
          LED: show a colour for 5 s
        </h3>
        <p className="vf-caption">After 5 s the LED goes back to the unit&apos;s current status colour.</p>
        <div className="vf-test-grid" role="group" aria-labelledby="test-led-h">
          {TEST_COLORS.map((c) => (
            <button key={c.id} type="button" className="vf-btn vf-btn-secondary vf-test-btn" disabled={disabled} onClick={() => send('led', c.id)}>
              <span className="vf-swatch" style={{ background: `rgb(${c.rgb.join(',')})` }} aria-hidden="true" />
              <span className="vf-test-text">
                {c.label}
                <span className="vf-caption">{c.meaning}</span>
              </span>
            </button>
          ))}
        </div>
      </div>

      <TestStatus bedId={bed.id} />
    </section>
  )
}
