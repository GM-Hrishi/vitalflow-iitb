import { useEffect, useRef, useState } from 'react'

import { alarmMap, diffAlarms, sentence } from '../lib/announce.js'
import { useTelemetry } from '../lib/telemetry.jsx'

/**
 * Speaks alarm changes through two live regions: new High alarms interrupt
 * (assertive); new Medium alarms and cleared alarms wait their turn (polite).
 * The first data after load is not announced; the banner already shows it.
 */
export function AlarmAnnouncer() {
  const { beds, status } = useTelemetry()
  const prev = useRef(null)
  // A live region only speaks when its text changes, so repeat messages alternate a trailing space.
  const flip = useRef(false)
  const say = (text) => {
    flip.current = !flip.current
    return flip.current ? text : text + ' '
  }
  const [high, setHigh] = useState('')
  const [polite, setPolite] = useState('')

  useEffect(() => {
    if (status !== 'ready' && status !== 'mock') return
    const next = alarmMap(beds)
    if (prev.current === null) {
      prev.current = next
      return
    }
    const d = diffAlarms(prev.current, next)
    prev.current = next
    if (d.high.length) setHigh(say(sentence('High alarm', d.high)))
    const calm = [sentence('Medium alarm', d.medium), sentence('Alarm ended', d.cleared)].filter(Boolean)
    if (calm.length) setPolite(say(calm.join(' ')))
  }, [beds, status])

  return (
    <>
      <div className="vf-sr" aria-live="assertive" aria-atomic="true">
        {high}
      </div>
      <div className="vf-sr" aria-live="polite" aria-atomic="true">
        {polite}
      </div>
    </>
  )
}
