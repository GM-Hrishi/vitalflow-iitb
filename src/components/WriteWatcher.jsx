import { useEffect } from 'react'

import { writes } from '../lib/controlClient.js'
import { useTelemetry } from '../lib/telemetry.jsx'

/** Re-checks writes that are waiting for the unit whenever new readings arrive. Renders nothing. */
export function WriteWatcher() {
  const { beds, now } = useTelemetry()
  useEffect(() => {
    writes.watch(beds, now)
  }, [beds, now])
  return null
}
