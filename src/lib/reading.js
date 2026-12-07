import { DROP_FACTOR_GTT_PER_ML } from './constants.js'
import { sanitizeText } from './sanitize.js'

/**
 * Normalize one device's raw Realtime Database node into a BedReading.
 *
 * The ESP32 writes with a database secret, which bypasses the type and range
 * checks in firebase/database.rules.json, so nothing here may assume the rules
 * ran. Bad values become `undefined` (rendered as "—") instead of reaching the
 * UI as NaN, negatives or strings. Ranges follow docs/CONTRACT.md.
 */

/** A finite number inside [min, max], else undefined. */
function num(value, min, max) {
  const n = typeof value === 'number' ? value : Number.NaN
  return Number.isFinite(n) && n >= min && n <= max ? n : undefined
}

/** An integer inside [min, max], else undefined. */
function int(value, min, max) {
  const n = num(value, min, max)
  return n !== undefined && Number.isInteger(n) ? n : undefined
}

/** A finite number limited to [min, max], else undefined. */
function bounded(value, min, max) {
  const n = typeof value === 'number' ? value : Number.NaN
  return Number.isFinite(n) ? Math.min(max, Math.max(min, n)) : undefined
}

/** A reading stamped further ahead than this is treated as having no timestamp. */
const MAX_CLOCK_SKEW_MS = 60_000

/** Epoch-ms upper bound for fields that are not compared with the browser clock. */
const MAX_EPOCH_MS = 8_640_000_000_000_000

/**
 * "bed-01" becomes "Bed 01". Any other key is shown as plain text. The bed name
 * always comes from the key, never from a field the unit could fill with markup.
 * @param {string} id
 */
export function bedLabel(id) {
  const m = /^bed[-_ ]?(.+)$/i.exec(id)
  return sanitizeText(m ? `Bed ${m[1]}` : id, 48)
}

/**
 * @param {Record<string, unknown>} raw  The node as read from beds/<device>.
 * @param {string} id                    Bed key, e.g. "bed-01".
 * @param {number} [now]
 * @returns {import('./types.js').BedReading & Record<string, any>}
 */
export function normalizeReading(raw, id, now = Date.now()) {
  const flowRateMlPerHr = bounded(raw.flowRateMlPerHr, 0, 6000)
  const lastUpdated = num(raw.lastUpdated, 0, now + MAX_CLOCK_SKEW_MS)

  // No drop sensor on this build: drops/min follows from the flow rate and the
  // giving set's drop factor when the unit does not report it.
  const reportedDrops = num(raw.dropsPerMin, 0, 400)
  const dropsPerMin =
    reportedDrops ??
    (flowRateMlPerHr !== undefined
      ? Math.round(((flowRateMlPerHr * DROP_FACTOR_GTT_PER_ML) / 60) * 10) / 10
      : undefined)

  const vitalsOff = raw.vitalsOn === false || raw.signal === 'off'
  const bpOn = raw.bpOn === true

  return {
    id,
    label: bedLabel(id),
    weightGrams: bounded(raw.weightGrams, 0, 5000),
    flowRateMlPerHr,
    dropsPerMin,
    bottlePercentRemaining: bounded(raw.bottlePercentRemaining, 0, 100),
    bottleEmpty: raw.bottleEmpty === true,
    // false: no bottle on the hook (the unit shows HANG IV BOTTLE). Absent on older firmware: not known.
    bottlePresent: typeof raw.bottlePresent === 'boolean' ? raw.bottlePresent : undefined,
    vitalsOn: !vitalsOff,
    ...(vitalsOff
      ? VITALS_OFF
      : {
          heartRate: num(raw.heartRate, 20, 250),
          spo2: num(raw.spo2, 50, 100),
          ...normalizeVitalsState(raw),
        }),
    // sensorOnline means the load cell only. It says nothing about the unit or the finger sensor.
    sensorOnline: raw.sensorOnline !== false,
    backlog: num(raw.backlog, 0, 10_000_000),
    // Unit-side calibration (empty bottle + tube = 0, full = 100 %).
    fluidMl: num(raw.fluidMl, 0, 5000),
    capacityMl: num(raw.capacityMl, 1, 5000),
    cfg: normalizeCfg(raw.cfg),
    alarms: normalizeAlarmNames(raw.alarms),
    infusion: normalizeInfusion(raw.infusion),
    bpOn,
    // A trend estimate: only meaningful while switched on and calibrated.
    bpEst: bpOn ? normalizeBpEst(raw.bpEst) : undefined,
    wifiSsid: typeof raw.wifiSsid === 'string' ? sanitizeText(raw.wifiSsid, 32) || undefined : undefined,
    rssi: int(raw.rssi, -127, 0),
    // Hardware test from Settings: which request the unit last acted on, and how.
    testAck: normalizeTestAck(raw.testAck),
    // Range-checked time, used for the trend chart's x axis.
    lastUpdated,
    // The raw value, whatever it is. Offline detection watches it change and never
    // compares it with the browser clock, so a unit with a wrong clock still counts as online.
    stamp: typeof raw.lastUpdated === 'number' ? raw.lastUpdated : undefined,
  }
}

const SIGNALS = new Set(['no-finger', 'acquiring', 'ok', 'motion', 'offline', 'off'])
const RHYTHMS = new Set(['regular', 'irregular', 'unknown'])
const UNRESPONSIVE_WHY = new Set(['no-pulse', 'low-hr', 'low-spo2', 'sim'])

/** Vitals switched off on the unit: no value, no flag, no zero. A calm state, not an error. */
const VITALS_OFF = Object.freeze({
  heartRate: undefined,
  spo2: undefined,
  finger: false,
  signal: 'off',
  rhythm: undefined,
  irregularProb: undefined,
  hrLow: undefined,
  hrHigh: undefined,
  baselinePct: undefined,
  hrOutOfRange: false,
  unresponsive: false,
  unresponsiveWhy: undefined,
})

/**
 * Pulse-oximeter state and the unit's on-device model outputs (firmware v3):
 * why a vital may be missing, the rhythm classifier, the patient's learned
 * heart-rate range and the possible-unresponsive flag.
 */
function normalizeVitalsState(raw) {
  // hrLow and hrHigh are integer bpm limits that exist only once the baseline is learned.
  const hrLow = int(raw.hrLow, 30, 200)
  const hrHigh = int(raw.hrHigh, 30, 200)
  const range = hrLow !== undefined && hrHigh !== undefined && hrLow < hrHigh
  return {
    finger: typeof raw.finger === 'boolean' ? raw.finger : undefined,
    signal: SIGNALS.has(raw.signal) ? raw.signal : undefined,
    rhythm: RHYTHMS.has(raw.rhythm) ? raw.rhythm : undefined,
    irregularProb: num(raw.irregularProb, 0, 1),
    hrLow: range ? hrLow : undefined,
    hrHigh: range ? hrHigh : undefined,
    baselinePct: num(raw.baselinePct, 0, 100),
    hrOutOfRange: raw.hrOutOfRange === true,
    unresponsive: raw.unresponsive === true,
    unresponsiveWhy: UNRESPONSIVE_WHY.has(raw.unresponsiveWhy) ? raw.unresponsiveWhy : undefined,
  }
}

/** The four settings the unit reports. All four must be valid, or none is used. */
function normalizeCfg(raw) {
  if (!raw || typeof raw !== 'object') return undefined
  const rxMlHr = int(raw.rxMlHr, 0, 999)
  const devPct = int(raw.devPct, 5, 80)
  const lowPct = int(raw.lowPct, 1, 50)
  const volumeMl = int(raw.volumeMl, 50, 5000)
  if ([rxMlHr, devPct, lowPct, volumeMl].includes(undefined)) return undefined
  return { rxMlHr, devPct, lowPct, volumeMl }
}

/**
 * Alarm names from the unit. RTDB returns a JSON array as an array, but an
 * object when indices are missing, and nothing at all when it is empty.
 * @returns {string[]}
 */
function normalizeAlarmNames(raw) {
  const values = Array.isArray(raw) ? raw : raw && typeof raw === 'object' ? Object.values(raw) : []
  const names = values.filter((v) => typeof v === 'string').map((v) => sanitizeText(v, 32)).filter(Boolean)
  return [...new Set(names)].slice(0, 16)
}

const INFUSION_STATES = new Set(['idle', 'running', 'paused', 'done'])

/** The unit's truth about the infusion. Without a valid state there is nothing to show. */
function normalizeInfusion(raw) {
  if (!raw || typeof raw !== 'object' || !INFUSION_STATES.has(raw.state)) return undefined
  return {
    state: raw.state,
    elapsedSec: int(raw.elapsedSec, 0, 31_536_000) ?? 0,
    startedAt: num(raw.startedAt, 0, MAX_EPOCH_MS) ?? 0,
    doseVolumeMl: int(raw.doseVolumeMl, 1, 2000),
    dosesTotal: int(raw.dosesTotal, 1, 99),
    dosesDone: int(raw.dosesDone, 0, 99),
    rev: int(raw.rev, 0, 1_000_000_000) ?? 0,
    updatedAt: num(raw.updatedAt, 0, MAX_EPOCH_MS),
    updatedBy: raw.updatedBy === 'web' ? 'web' : raw.updatedBy === 'device' ? 'device' : undefined,
  }
}

/** Blood pressure trend estimate. Shown only while switched on and calibrated. */
function normalizeBpEst(raw) {
  if (!raw || typeof raw !== 'object') return undefined
  const sys = int(raw.sys, 60, 250)
  const dia = int(raw.dia, 30, 150)
  const calAt = num(raw.calAt, 0, MAX_EPOCH_MS)
  if (sys === undefined || dia === undefined || calAt === undefined) return undefined
  return { sys, dia, calAt }
}

const EVENT_TYPES = new Set(['fast', 'slow', 'stalled', 'jump'])

/**
 * One unusual-flow event from events/<bed>/<13-digit epoch ms>. The unit owns
 * the thresholds, so none is read or shown here.
 *
 * @param {string} key
 * @param {Record<string, unknown>} raw
 * @returns {{ id: string, t: number, type: 'fast' | 'slow' | 'stalled' | 'jump', durationS: number,
 *   peakFlow?: number, expectedFlow?: number, approxTime: boolean } | null}
 */
export function normalizeEvent(key, raw) {
  if (!/^\d{13}$/.test(key) || !raw || typeof raw !== 'object' || !EVENT_TYPES.has(raw.type)) return null
  return {
    id: key,
    t: Number(key),
    type: raw.type,
    durationS: num(raw.durationS, 0, 10_000_000) ?? 0,
    peakFlow: num(raw.peakFlow, 0, 6000),
    expectedFlow: num(raw.expectedFlow, 0, 999),
    approxTime: raw.approxTime === true,
  }
}

/**
 * One second from history/<device>, logged on the unit (possibly while it was
 * offline) and uploaded later. `approxTime` marks a boot that never synced its
 * clock, whose times were estimated.
 *
 * @param {Record<string, unknown>} raw
 * @param {number} [now]
 * @returns {import('./types.js').FlowSample | null}
 */
export function normalizeHistorySample(raw, now = Date.now()) {
  if (!raw || typeof raw !== 'object') return null
  const t = num(raw.t, 1_600_000_000_000, now + MAX_CLOCK_SKEW_MS)
  if (t === undefined) return null
  return {
    t,
    flowRateMlPerHr: bounded(raw.flowRateMlPerHr, 0, 6000),
    bottlePercentRemaining: bounded(raw.bottlePercentRemaining, 0, 100),
    heartRate: num(raw.heartRate, 20, 250),
    spo2: num(raw.spo2, 50, 100),
    approxTime: raw.approxTime === true,
  }
}

const TEST_RESULTS = ['done', 'no-voice', 'busy']

/** beds/<bed>/testAck = { n, r }: request number and 'done' | 'no-voice' | 'busy'. */
function normalizeTestAck(raw) {
  if (!raw || typeof raw !== 'object') return undefined
  const n = raw.n
  if (!Number.isInteger(n) || n < 1 || n > 2_147_483_647) return undefined
  return { n, r: TEST_RESULTS.includes(raw.r) ? raw.r : 'done' }
}
