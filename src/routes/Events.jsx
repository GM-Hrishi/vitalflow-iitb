import { useState } from 'react'

import { DataGate } from '../components/DataGate.jsx'
import { Icon } from '../components/Icon.jsx'
import { StatusTag } from '../components/StatusTag.jsx'
import { formatShort } from '../lib/derive.js'
import { EVENT_TYPES, actualText, allEvents, expectedText, filterEvents } from '../lib/events.js'
import { formatWhen } from '../lib/format.js'
import { useTelemetry } from '../lib/telemetry.jsx'
import { usePageMeta } from '../lib/usePageMeta.js'

export function Component() {
  usePageMeta('Unusual flow events', 'Times when flow ran too fast, too slow, stopped or jumped, per bed.', { noindex: true })
  return (
    <>
      <div className="vf-pagehead">
        <h1>Events</h1>
        <p className="vf-small vf-muted">Times when the unit saw flow go too fast, too slow, stop or jump. The unit decides what counts.</p>
      </div>
      <DataGate skeletonLabel="Loading events">
        <EventsLog />
      </DataGate>
    </>
  )
}

function EventsLog() {
  const { beds, now } = useTelemetry()
  const [bed, setBed] = useState('')
  const [type, setType] = useState('')
  const all = allEvents(beds)
  const shown = filterEvents(all, { bed, type })
  const bedList = [...beds].sort((a, b) => a.label.localeCompare(b.label, undefined, { numeric: true }))

  return (
    <>
      <div className="vf-actions" style={{ alignItems: 'flex-end' }}>
        <div className="vf-field" style={{ minWidth: 160 }}>
          <label htmlFor="ev-bed">Bed</label>
          <div className="vf-input-wrap vf-select">
            <select id="ev-bed" className="vf-input" value={bed} onChange={(e) => setBed(e.target.value)}>
              <option value="">All beds</option>
              {bedList.map((b) => (
                <option key={b.id} value={b.id}>
                  {b.label}
                </option>
              ))}
            </select>
          </div>
        </div>
        <div className="vf-seg" role="group" aria-label="Type of event">
          <button type="button" aria-pressed={type === ''} onClick={() => setType('')}>
            All
          </button>
          {Object.entries(EVENT_TYPES).map(([key, t]) => (
            <button key={key} type="button" aria-pressed={type === key} onClick={() => setType(key)}>
              {t.filter}
            </button>
          ))}
        </div>
      </div>

      {shown.length === 0 ? (
        <div className="vf-empty vf-narrow">
          <h2 className="vf-title-m">{all.length === 0 ? 'No unusual flow events' : 'No events match this filter'}</h2>
          <p className="vf-small vf-muted">
            {all.length === 0
              ? 'Nothing unusual has been recorded. An event appears here when a unit sees flow go too fast, too slow, stop or jump.'
              : 'Try another bed or type.'}
          </p>
        </div>
      ) : (
        <>
          <p className="vf-small vf-muted">
            {shown.length} {shown.length === 1 ? 'event' : 'events'}, newest first. A time with ~ is approximate: the unit had not synced its clock.
          </p>
          <div className="vf-events-table vf-scroll vf-list">
            <table className="vf-table">
              <thead>
                <tr>
                  <th scope="col">When</th>
                  <th scope="col">Bed</th>
                  <th scope="col">What</th>
                  <th scope="col">How long</th>
                  <th scope="col">Flow</th>
                </tr>
              </thead>
              <tbody>
                {shown.map((e) => (
                  <tr key={`${e.bedId}-${e.id}`}>
                    <td>{formatWhen(e.t, e.approxTime, now)}</td>
                    <td>{e.bedLabel}</td>
                    <td>
                      <span className="vf-events-what">
                        <Icon name={EVENT_TYPES[e.type].icon} /> {EVENT_TYPES[e.type].label}
                      </span>
                    </td>
                    <td>{formatShort(e.durationS * 1000)}</td>
                    <td>{[actualText(e), expectedText(e)].filter(Boolean).join(' · ') || '—'}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
          <ul className="vf-events-cards vf-list vf-divide" style={{ margin: 0, padding: 0, listStyle: 'none' }}>
            {shown.map((e) => (
              <li key={`${e.bedId}-${e.id}`} className="vf-event">
                <span className="vf-events-what body-strong">
                  <Icon name={EVENT_TYPES[e.type].icon} /> {EVENT_TYPES[e.type].label}
                </span>
                <span className="vf-small">
                  {e.bedLabel} · {formatWhen(e.t, e.approxTime, now)} · {formatShort(e.durationS * 1000)}
                </span>
                {(actualText(e) || expectedText(e)) && (
                  <span className="vf-small vf-muted">{[actualText(e), expectedText(e)].filter(Boolean).join(' · ')}</span>
                )}
                {e.approxTime && <StatusTag variant="neutral" icon="clock">Approximate time</StatusTag>}
              </li>
            ))}
          </ul>
        </>
      )}
    </>
  )
}
