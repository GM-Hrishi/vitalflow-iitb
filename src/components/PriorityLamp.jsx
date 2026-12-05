import { Icon } from './Icon.jsx'

/**
 * Small priority mark for rows. Shape and label carry the meaning, not colour:
 * triangle = High, circle with ! = Medium, check = no alarm, slashed Wi-Fi = unit offline.
 * Only High and Medium flash (CSS, 2 Hz and 0.5 Hz); reduced motion makes them steady.
 */
export function PriorityLamp({ tier, offline = false }) {
  if (offline) {
    return (
      <span className="vf-prio vf-prio-offline" role="img" aria-label="Unit offline">
        <Icon name="offline" size="s" />
      </span>
    )
  }
  const spec = {
    high: ['vf-prio-high', 'high', 'High priority'],
    medium: ['vf-prio-medium', 'medium', 'Medium priority'],
    none: ['vf-prio-none', 'ok', 'No alarms'],
  }[tier]
  return (
    <span className={`vf-prio ${spec[0]}`} role="img" aria-label={spec[2]}>
      <Icon name={spec[1]} size="s" />
    </span>
  )
}
