import { formatAgo } from '../lib/format.js'
import { Icon } from './Icon.jsx'

/** Freshness of a bed, from the browser's own receive time (never the unit's clock). */
export function SyncStatus({ bed, now, compact = false }) {
  const ago = bed.lastSeenAt === null ? null : formatAgo(now - bed.lastSeenAt)
  if (bed.unitOffline) {
    return (
      <span className="vf-sync" data-state="offline">
        <Icon name="offline" size="s" />
        {compact ? `Offline, ${ago}` : `Unit offline · last update ${ago}`}
      </span>
    )
  }
  const backlog = bed.reading.backlog
  if (backlog > 0) {
    return (
      <span className="vf-sync" data-state="syncing">
        <Icon name="sync" size="s" />
        Syncing {backlog} {backlog === 1 ? 'reading' : 'readings'}
      </span>
    )
  }
  return (
    <span className="vf-sync">
      <span className="vf-sync-dot" aria-hidden="true" />
      {compact ? ago : `Updated from unit ${ago}`}
    </span>
  )
}
