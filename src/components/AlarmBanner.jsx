import { Link } from 'react-router'

import { TIER_WORD } from '../lib/alarms.js'
import { Icon } from './Icon.jsx'

/**
 * The top alarm. Lamp flashes at 2 Hz (High) or 0.5 Hz (Medium); the word, the
 * icon for the kind of alarm and the message say the same thing without colour.
 * Spoken announcements come from <AlarmAnnouncer />, so the banner has no live role of its own.
 */
export function AlarmBanner({ alarm, bedLabel, bedId, extra = 0 }) {
  return (
    <section className={`vf-alarm vf-alarm-${alarm.tier}`} aria-label="Top alarm">
      <span className="vf-alarm-lamp">
        <Icon name={alarm.tier} size="l" />
      </span>
      <div className="vf-alarm-text">
        <div className="vf-alarm-prio">
          {TIER_WORD[alarm.tier]} · {bedLabel}
          {extra > 0 ? ` · ${extra} more` : ''}
        </div>
        <div className="vf-alarm-msg">
          <Icon name={alarm.icon} size="s" /> {alarm.label}
        </div>
        {alarm.detail && <div className="vf-alarm-meta">{alarm.detail}</div>}
      </div>
      {bedId && (
        <Link className="vf-btn" to={`/bed/${bedId}`}>
          Open bed
        </Link>
      )}
    </section>
  )
}
