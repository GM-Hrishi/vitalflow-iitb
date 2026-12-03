import { useTelemetry } from '../lib/telemetry.jsx'
import { SkeletonPanel } from './Skeleton.jsx'

/**
 * Shows what to render while the data is not ready: a skeleton while connecting,
 * and a plain error with Retry when the database cannot be reached for 10 s.
 * Never shows demo beds in place of a failed connection.
 */
export function DataGate({ children, skeletonLabel = 'Loading' }) {
  const { status, retry } = useTelemetry()
  if (status === 'connecting') return <SkeletonPanel label={skeletonLabel} />
  if (status === 'unreachable') {
    return (
      <div className="vf-empty vf-narrow" role="alert">
        <h2 className="vf-title-m">Cannot reach the database</h2>
        <p className="vf-small vf-muted">
          No data arrived from the database. Check this device's internet connection, then try again. No bed
          information is shown until the connection works.
        </p>
        <button type="button" className="vf-btn vf-btn-primary" onClick={retry}>
          Retry
        </button>
      </div>
    )
  }
  return children
}
