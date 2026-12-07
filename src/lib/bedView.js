/** Small pure helpers that turn a derived bed into what a row or panel shows. */
import { TIER_WORD } from './alarms.js'

const has = (bed, ...kinds) => bed.alarms.some((a) => kinds.includes(a.kind))

/** Colour class for the flow value, from the unit's own alarms. */
export function flowSeverity(bed) {
  if (has(bed, 'flow-stopped')) return 'critical'
  if (has(bed, 'flow-high', 'flow-low')) return 'caution'
  return undefined
}

export function bottleSeverity(bed) {
  if (has(bed, 'bottle-empty')) return 'critical'
  if (has(bed, 'low-volume')) return 'caution'
  return undefined
}

export function heartSeverity(bed) {
  if (has(bed, 'hr-low', 'patient-unresponsive')) return 'critical'
  if (has(bed, 'hr-high', 'hr-out-of-range', 'irregular-rhythm')) return 'caution'
  return undefined
}

/** The ordered rate, or null when no order is set (0 means no order). */
export function orderedRate(bed) {
  const rx = bed.reading.cfg?.rxMlHr
  return rx > 0 ? rx : null
}

/** One line for a row: the worst alarm in words, or a calm statement. */
export function rowReason(bed, agoText) {
  if (bed.unitOffline) return `Unit offline · last update ${agoText}`
  const top = bed.alarms[0]
  if (!top) {
    const calm = bed.noBottle ? 'No bottle hung' : 'No alarms'
    return bed.vitalsOff ? `${calm} · vitals off` : calm
  }
  const more = bed.alarms.length > 1 ? ` (+${bed.alarms.length - 1} more)` : ''
  return `${TIER_WORD[top.tier]}: ${top.label}${more}`
}

/** Why a vital has no number, from the unit's `signal`. Calm wording, no alarm. */
export function vitalFoot(reading) {
  switch (reading.signal) {
    case 'no-finger': return 'Place a finger on the sensor'
    case 'acquiring': return 'Reading…'
    case 'motion': return 'Hold still'
    case 'offline': return 'Pulse sensor not connected'
    case 'ok': return undefined
    default: return undefined
  }
}

/** Tab counts for the ward summary line. */
export function tierCounts(beds) {
  return {
    high: beds.filter((b) => b.tier === 'high').length,
    medium: beds.filter((b) => b.tier === 'medium').length,
  }
}
