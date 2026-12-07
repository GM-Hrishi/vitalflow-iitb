/**
 * Everything the web may write, and the rules for writing it. Pure, no Firebase.
 *
 * The web NEVER writes under beds/ (the unit replaces that node every 300 ms).
 * It writes only control/<bed>/{infusion, cfg, vitalsOn, bpOn, bpCal, test}, always a
 * whole sub-object with set(), always with updatedAt (server timestamp) and
 * updatedBy "web". Ranges are those of docs/CONTRACT.md and firebase/database.rules.json.
 */

export const CONTROL_KEYS = ['infusion', 'cfg', 'vitalsOn', 'bpOn', 'bpCal', 'test']

/**
 * Hardware test from the Settings page: one spoken phrase, or one LED colour for 5 s.
 * Phrase ids and words are those of firmware/voice_alerts_test/make_voice_clips.py (same order).
 */
export const TEST_PHRASES = [
  ['fluid_low', 'Fluid low'],
  ['bag_empty', 'Bag empty'],
  ['flow_fast', 'Fluid flowing fast'],
  ['flow_slow', 'Fluid flowing slow'],
  ['flow_stopped', 'Flow stopped'],
  ['bag_disturbed', 'Check the bag'],
  ['hr_low', 'Heart rate low'],
  ['hr_high', 'Heart rate high'],
  ['spo2_low', 'Oxygen low'],
  ['irregular', 'Irregular heartbeat'],
  ['unresponsive', 'Patient not responding'],
].map(([id, text]) => ({ id, text }))

/** The unit's status colours (ledService() in the firmware), with what each one means there. */
export const TEST_COLORS = [
  ['red', 'Red', 'Critical alarm', [255, 0, 0]],
  ['orange', 'Orange', 'Caution', [255, 40, 0]],
  ['purple', 'Purple', 'Unusual flow event', [140, 0, 255]],
  ['white', 'White', 'Taring or no bottle', [255, 255, 255]],
  ['blue', 'Blue', 'No Wi-Fi', [0, 0, 255]],
  ['green', 'Green', 'All OK', [0, 255, 0]],
].map(([id, label, meaning, rgb]) => ({ id, label, meaning, rgb }))

const TEST_IDS = { say: TEST_PHRASES.map((p) => p.id), led: TEST_COLORS.map((c) => c.id) }
export const TEST_NONCE_MAX = 2_147_483_647

/** A fresh request number, so the unit acts on each tap once and says which one it did. */
export function newTestNonce(rand = Math.random) {
  return 1 + Math.floor(rand() * (TEST_NONCE_MAX - 1))
}
export const SAFE_BED_ID = /^[A-Za-z0-9_-]{1,48}$/

/** [min, max], whole numbers. */
export const LIMITS = {
  rxMlHr: [0, 999],
  devPct: [5, 80],
  lowPct: [1, 50],
  volumeMl: [50, 5000],
  doseVolumeMl: [1, 2000],
  dosesTotal: [1, 99],
  dosesDone: [0, 99],
  sys: [70, 250],
  dia: [40, 150],
}

/** Two writes to the same sub-object are at least this far apart. */
export const MIN_WRITE_GAP_MS = 1000

/** The unit should show a change within about 5 s; after this the UI says it was not confirmed. */
export const CONFIRM_TIMEOUT_MS = 15_000

const LABELS = {
  rxMlHr: 'Ordered rate',
  devPct: 'Flow alarm limit',
  lowPct: 'Low volume limit',
  volumeMl: 'Bottle size',
  doseVolumeMl: 'Dose volume',
  dosesTotal: 'Doses in total',
  dosesDone: 'Doses given',
  sys: 'Top number (systolic)',
  dia: 'Bottom number (diastolic)',
}

/** A whole number typed in a field, or null. No decimals, signs or letters. */
export function parseWhole(text) {
  const t = String(text ?? '').trim()
  return /^\d{1,6}$/.test(t) ? Number(t) : null
}

function field(name, text) {
  const [min, max] = LIMITS[name]
  const t = String(text ?? '').trim()
  if (t === '') return { error: `${LABELS[name]} is required.` }
  const n = parseWhole(t)
  if (n === null || n < min || n > max) return { error: `${LABELS[name]} must be a whole number from ${min} to ${max}.` }
  return { value: n }
}

function collect(draft, names) {
  const values = {}
  const errors = {}
  for (const name of names) {
    const r = field(name, draft[name])
    if (r.error) errors[name] = r.error
    else values[name] = r.value
  }
  return { values, errors }
}

/** @returns {{ ok: boolean, values: Record<string, number>, errors: Record<string, string> }} */
export function validateCfgDraft(draft) {
  const { values, errors } = collect(draft, ['rxMlHr', 'devPct', 'lowPct', 'volumeMl'])
  return { ok: Object.keys(errors).length === 0, values, errors }
}

export function validateInfusionDraft(draft) {
  const { values, errors } = collect(draft, ['doseVolumeMl', 'dosesTotal', 'dosesDone'])
  if (!errors.dosesTotal && !errors.dosesDone && values.dosesDone > values.dosesTotal) {
    errors.dosesDone = 'Doses given cannot be more than the doses in total.'
  }
  return { ok: Object.keys(errors).length === 0, values, errors }
}

export function validateBpCalDraft(draft) {
  const { values, errors } = collect(draft, ['sys', 'dia'])
  if (!errors.sys && !errors.dia && values.sys <= values.dia) errors.sys = 'The top number must be higher than the bottom number.'
  return { ok: Object.keys(errors).length === 0, values, errors }
}

// --- infusion buttons ---------------------------------------------------------

/**
 * What a button would send, or why it cannot. `unit` is beds/<bed>/infusion as the
 * unit last reported it. Only idle, running and paused are ever sent: the unit alone sets done.
 *
 * @param {'start' | 'pause' | 'reset' | 'doseDone' | 'save'} action
 * @param {{ state: string, doseVolumeMl?: number, dosesTotal?: number, dosesDone?: number } | undefined} unit
 * @param {{ doseVolumeMl: number, dosesTotal: number, dosesDone: number }} [draft]  Validated values, for 'save'.
 * @returns {{ ok: true, fields: { state: string, doseVolumeMl: number, dosesTotal: number, dosesDone: number } } | { ok: false, reason: string }}
 */
export function infusionAction(action, unit, draft) {
  if (!unit || ![unit.doseVolumeMl, unit.dosesTotal, unit.dosesDone].every(Number.isInteger)) {
    return { ok: false, reason: 'The unit has not sent its infusion values yet.' }
  }
  const keep = { doseVolumeMl: unit.doseVolumeMl, dosesTotal: unit.dosesTotal, dosesDone: unit.dosesDone }
  switch (action) {
    case 'start':
      if (unit.state === 'running') return { ok: false, reason: 'The infusion is already running.' }
      if (unit.state === 'done') return { ok: false, reason: 'This course is finished. Reset it to start a new one.' }
      return { ok: true, fields: { state: 'running', ...keep } }
    case 'pause':
      if (unit.state !== 'running') return { ok: false, reason: 'Only a running infusion can be paused.' }
      return { ok: true, fields: { state: 'paused', ...keep } }
    case 'reset':
      if (unit.state === 'idle' && unit.dosesDone === 0) return { ok: false, reason: 'Nothing to reset yet.' }
      return { ok: true, fields: { state: 'idle', ...keep, dosesDone: 0 } }
    case 'doseDone':
      if (unit.state === 'done' || unit.dosesDone >= unit.dosesTotal) return { ok: false, reason: 'All doses are given. Reset to start a new course.' }
      return { ok: true, fields: { state: unit.state, ...keep, dosesDone: unit.dosesDone + 1 } }
    case 'save':
      if (!draft) return { ok: false, reason: 'Nothing to save.' }
      // A finished course cannot be sent as done; the unit reopens or finishes it from the numbers.
      return { ok: true, fields: { state: unit.state === 'done' ? 'paused' : unit.state, ...draft } }
    default:
      return { ok: false, reason: 'Unknown action.' }
  }
}

// --- payloads ---------------------------------------------------------------------

const stamp = (ts) => ({ updatedAt: ts, updatedBy: 'web' })

/** `rev` is the unit's current rev; the payload carries rev + 1. No elapsedSec, no startedAt. */
export function buildInfusion(fields, currentRev, ts) {
  const { state, doseVolumeMl, dosesTotal, dosesDone } = fields
  return { state, doseVolumeMl, dosesTotal, dosesDone, rev: currentRev + 1, ...stamp(ts) }
}
export function buildCfg(fields, ts) {
  const { rxMlHr, devPct, lowPct, volumeMl } = fields
  return { rxMlHr, devPct, lowPct, volumeMl, ...stamp(ts) }
}
export function buildSwitch(v, ts) {
  return { v: v === true, ...stamp(ts) }
}
/** One hardware test. `n` is the request number the unit echoes back as beds/<bed>/testAck.n. */
export function buildTest(fields, ts) {
  return { kind: fields.kind, id: fields.id, n: fields.n, ...stamp(ts) }
}
/** `at` is the moment of the cuff reading: the moment it is saved, by the server clock. */
export function buildBpCal(fields, ts) {
  return { sys: fields.sys, dia: fields.dia, at: ts, ...stamp(ts) }
}

const SHAPES = {
  infusion: ['state', 'doseVolumeMl', 'dosesTotal', 'dosesDone', 'rev', 'updatedAt', 'updatedBy'],
  cfg: ['rxMlHr', 'devPct', 'lowPct', 'volumeMl', 'updatedAt', 'updatedBy'],
  vitalsOn: ['v', 'updatedAt', 'updatedBy'],
  bpOn: ['v', 'updatedAt', 'updatedBy'],
  bpCal: ['sys', 'dia', 'at', 'updatedAt', 'updatedBy'],
  test: ['kind', 'id', 'n', 'updatedAt', 'updatedBy'],
}

const inRange = (name, v) => Number.isInteger(v) && v >= LIMITS[name][0] && v <= LIMITS[name][1]

/**
 * Last check before anything is sent: exactly the fields the rules expect, in range.
 * @returns {{ ok: true } | { ok: false, reason: string }}
 */
export function validatePayload(key, p) {
  const shape = SHAPES[key]
  if (!shape || !p || typeof p !== 'object') return { ok: false, reason: 'unknown sub-object' }
  const keys = Object.keys(p)
  if (keys.length !== shape.length || !shape.every((k) => keys.includes(k))) return { ok: false, reason: 'wrong fields' }
  if (p.updatedBy !== 'web' || p.updatedAt === undefined || p.updatedAt === null) return { ok: false, reason: 'missing stamp' }
  const bad = (reason) => ({ ok: false, reason })
  switch (key) {
    case 'infusion':
      if (!['idle', 'running', 'paused'].includes(p.state)) return bad('state')
      if (!inRange('doseVolumeMl', p.doseVolumeMl) || !inRange('dosesTotal', p.dosesTotal) || !inRange('dosesDone', p.dosesDone)) return bad('range')
      if (p.dosesDone > p.dosesTotal) return bad('dosesDone above total')
      if (!Number.isInteger(p.rev) || p.rev < 1) return bad('rev')
      break
    case 'cfg':
      for (const n of ['rxMlHr', 'devPct', 'lowPct', 'volumeMl']) if (!inRange(n, p[n])) return bad(n)
      break
    case 'vitalsOn':
    case 'bpOn':
      if (typeof p.v !== 'boolean') return bad('v')
      break
    case 'bpCal':
      if (!inRange('sys', p.sys) || !inRange('dia', p.dia) || p.sys <= p.dia) return bad('range')
      if (p.at === undefined || p.at === null) return bad('at')
      break
    case 'test':
      if (!TEST_IDS[p.kind] || !TEST_IDS[p.kind].includes(p.id)) return bad('test id')
      if (!Number.isInteger(p.n) || p.n < 1 || p.n > TEST_NONCE_MAX) return bad('n')
      break
  }
  return { ok: true }
}

/** Sends a validated payload to control/<bed>/<key>, nothing else. `set(path, value)` is injected. */
export function makeWriter({ set, now = Date.now, minGapMs = MIN_WRITE_GAP_MS }) {
  const last = new Map()
  return {
    /** @returns {Promise<{ ok: true } | { ok: false, reason: 'bad-bed' | 'bad-key' | 'invalid' | 'throttled' | 'failed', error?: unknown }>} */
    async write(bedId, key, payload) {
      if (!SAFE_BED_ID.test(bedId)) return { ok: false, reason: 'bad-bed' }
      if (!CONTROL_KEYS.includes(key)) return { ok: false, reason: 'bad-key' }
      if (!validatePayload(key, payload).ok) return { ok: false, reason: 'invalid' }
      const path = `control/${bedId}/${key}`
      const t = now()
      if (t - (last.get(path) ?? -Infinity) < minGapMs) return { ok: false, reason: 'throttled' }
      last.set(path, t)
      try {
        await set(path, { ...payload })
        return { ok: true }
      } catch (error) {
        return { ok: false, reason: 'failed', error }
      }
    },
  }
}

// --- "Sent" and "Applied by unit" -----------------------------------------------------

/**
 * Compare what was sent with what the unit now reports in beds/<bed>.
 *
 * Only the infusion object carries updatedBy, so cfg and the switches are
 * recognised by their value. A value that already matched before the write is
 * reported as applied at once; the web cannot tell the difference.
 *
 * @param {{ key: string, expected: any, prior?: any, sentAt: number }} entry
 * @param {any} reading  normalized beds/<bed>
 * @param {number} nowMs browser time
 * @param {boolean} unitOffline
 * @returns {'applied' | 'overtaken' | 'saved' | 'no-voice' | 'busy' | 'timeout' | 'offline' | 'waiting'}
 */
export function evaluateWrite(entry, reading, nowMs, unitOffline) {
  const { key, expected } = entry
  const r = reading ?? {}
  if (key === 'infusion') {
    const inf = r.infusion
    if (inf && inf.rev === expected.rev && inf.updatedBy === 'web') return 'applied'
    if (inf && inf.rev > expected.rev) return inf.updatedBy === 'web' ? 'applied' : 'overtaken'
  } else if (key === 'cfg') {
    const c = r.cfg
    if (c && ['rxMlHr', 'devPct', 'lowPct', 'volumeMl'].every((k) => c[k] === expected[k])) return 'applied'
  } else if (key === 'vitalsOn') {
    if ((r.vitalsOn !== false) === expected.v) return 'applied'
  } else if (key === 'bpOn') {
    if ((r.bpOn === true) === expected.v) return 'applied'
  } else if (key === 'test') {
    const ack = r.testAck
    if (ack && ack.n === expected.n) return ack.r === 'no-voice' || ack.r === 'busy' ? ack.r : 'applied'
  } else if (key === 'bpCal') {
    if (r.bpOn !== true) return 'saved'
    if (r.bpEst && r.bpEst.calAt !== entry.prior) return 'applied'
  }
  if (unitOffline) return 'offline'
  return nowMs - entry.sentAt >= CONFIRM_TIMEOUT_MS ? 'timeout' : 'waiting'
}
