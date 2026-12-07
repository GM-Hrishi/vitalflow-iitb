/**
 * Alarm kinds and tiers.
 *
 * The unit decides which alarms are active and writes their names to
 * beds/<bed>/alarms (firmware/vitalflow_v4/rules.h alarmKindName). The web only
 * maps each name to a tier, an icon and plain words, so the dashboard never
 * disagrees with the unit's screen and speaker. Tiers mirror rules.h
 * alarmIsCritical: critical = high priority, the rest = medium.
 *
 * Two alarms are the web's own, because only the browser can know them:
 * the unit has stopped reporting, and the weight sensor is not connected.
 * SpO2 and the blood pressure estimate never alarm.
 */
import { sanitizeText } from './sanitize.js'

/** @typedef {'high' | 'medium'} Tier */
/** @typedef {{ kind: string, tier: Tier, icon: string, label: string, detail?: string }} Alarm */

/** `order` is the firmware's declaration order, used to break ties inside a tier. */
export const ALARM_KINDS = {
  'patient-unresponsive': { tier: 'high', icon: 'heart', label: 'Possible unresponsive patient', order: 0, group: 'vitals' },
  'hr-low': { tier: 'high', icon: 'heart', label: 'Low heart rate', order: 1, group: 'vitals' },
  'hr-high': { tier: 'medium', icon: 'heart', label: 'High heart rate', order: 2, group: 'vitals' },
  'irregular-rhythm': { tier: 'medium', icon: 'heart', label: 'Irregular heartbeat', order: 3, group: 'vitals' },
  'hr-out-of-range': { tier: 'medium', icon: 'heart', label: "Heart rate outside this patient's range", order: 4, group: 'vitals' },
  'bottle-empty': { tier: 'high', icon: 'drop', label: 'Bottle empty', order: 5, group: 'line' },
  'flow-stopped': { tier: 'high', icon: 'stalled', label: 'Flow stopped', order: 6, group: 'line' },
  'flow-high': { tier: 'medium', icon: 'fast', label: 'Flow too fast', order: 7, group: 'line' },
  'flow-low': { tier: 'medium', icon: 'slow', label: 'Flow too slow', order: 8, group: 'line' },
  'low-volume': { tier: 'medium', icon: 'drop', label: 'Low volume', order: 9, group: 'line' },
}

/** Alarms raised by the web itself. Medium, technical, never a patient alarm. */
export const WEB_ALARMS = {
  'unit-offline': { tier: 'medium', icon: 'offline', label: 'Unit offline', order: 20 },
  'weight-sensor-offline': { tier: 'medium', icon: 'offline', label: 'Weight sensor offline', order: 21 },
}

export const TIER_RANK = { none: 0, medium: 1, high: 2 }

/** Words shown next to the tier icon. */
export const TIER_WORD = { high: 'High', medium: 'Medium' }

/**
 * Resolve one alarm name from the unit. A name this build does not know is kept
 * and shown as medium, in plain text, so a newer firmware never hides an alarm.
 * @param {string} name
 * @returns {Alarm & { order: number, group?: string }}
 */
export function resolveAlarm(name) {
  const known = ALARM_KINDS[name] ?? WEB_ALARMS[name]
  if (known) return { kind: name, ...known }
  return { kind: name, tier: 'medium', icon: 'info', label: sanitizeText(name, 32) || 'Unknown alarm', order: 99 }
}

const UNRESPONSIVE_WHY = {
  'no-pulse': 'No pulse detected',
  'low-hr': 'Very low heart rate',
  'low-spo2': 'Very low oxygen reading',
  sim: 'Demonstration signal',
}

/** Short plain sentence with the numbers behind an alarm, or undefined. */
export function describeAlarm(kind, reading) {
  const r = reading ?? {}
  const n = (v, unit) => (Number.isFinite(v) ? `${Math.round(v)} ${unit}` : null)
  switch (kind) {
    case 'bottle-empty':
      return 'Replace the bottle.'
    case 'flow-stopped':
      return 'Check the line and the cannula.'
    case 'flow-high':
    case 'flow-low': {
      const rx = r.cfg?.rxMlHr
      const now = n(r.flowRateMlPerHr, 'mL/h')
      return now && rx > 0 ? `Flow ${now}, ordered ${rx} mL/h.` : now ? `Flow ${now}.` : undefined
    }
    case 'low-volume':
      return Number.isFinite(r.bottlePercentRemaining) ? `${Math.round(r.bottlePercentRemaining)} % of the bottle is left.` : undefined
    case 'hr-low':
    case 'hr-high': {
      const hr = n(r.heartRate, 'bpm')
      return hr ? `Heart rate ${hr}.` : undefined
    }
    case 'hr-out-of-range': {
      const hr = n(r.heartRate, 'bpm')
      const range = Number.isFinite(r.hrLow) && Number.isFinite(r.hrHigh) ? ` Usual range ${r.hrLow} to ${r.hrHigh} bpm.` : ''
      return hr ? `Heart rate ${hr}.${range}` : undefined
    }
    case 'irregular-rhythm':
      return 'Check the pulse by hand.'
    case 'patient-unresponsive':
      return `${UNRESPONSIVE_WHY[r.unresponsiveWhy] ? UNRESPONSIVE_WHY[r.unresponsiveWhy] + '. ' : ''}Check the patient now.`
    case 'unit-offline':
      return 'The unit has stopped sending data. Check its power and Wi-Fi.'
    case 'weight-sensor-offline':
      return 'The load cell is not connected, so bottle weight and flow are unknown.'
    default:
      return undefined
  }
}

/**
 * The list of alarms for one bed, highest tier first.
 *
 * @param {object} input
 * @param {string[]} input.deviceAlarms  Names from beds/<bed>/alarms.
 * @param {boolean} input.unitOffline    Browser has not seen the unit report for 15 s.
 * @param {boolean} input.vitalsOff      Pulse oximeter switched off on the unit.
 * @param {boolean} input.loadCellOffline  Weight sensor not connected.
 * @param {boolean} [input.noBottle]     The unit reports no bottle hung: no bottle or flow alarm can be true.
 * @param {object} [input.reading]       Used only for the plain-words detail line.
 * @returns {Alarm[]}
 */
export function bedAlarms({ deviceAlarms, unitOffline, vitalsOff, loadCellOffline, noBottle = false, reading }) {
  // A dead unit shows one thing: it is offline. Its last alarms are stale and
  // must not look current.
  if (unitOffline) return [withDetail(resolveAlarm('unit-offline'), reading)]

  const list = []
  for (const name of deviceAlarms ?? []) {
    const alarm = resolveAlarm(name)
    // Vitals are switched off: no vitals alarm can be true. A weight sensor that is
    // not connected makes every bottle and flow alarm meaningless.
    if (vitalsOff && alarm.group === 'vitals') continue
    if (loadCellOffline && alarm.group === 'line') continue
    if (noBottle && alarm.group === 'line') continue
    list.push(alarm)
  }
  if (loadCellOffline) list.push(resolveAlarm('weight-sensor-offline'))

  list.sort((a, b) => TIER_RANK[b.tier] - TIER_RANK[a.tier] || a.order - b.order)
  return list.map((alarm) => withDetail(alarm, reading))
}

function withDetail(alarm, reading) {
  const { order: _order, group: _group, ...rest } = alarm
  const detail = describeAlarm(alarm.kind, reading)
  return detail ? { ...rest, detail } : rest
}

/** @param {Alarm[]} alarms @returns {'high' | 'medium' | 'none'} */
export function topTier(alarms) {
  return alarms[0]?.tier ?? 'none'
}
