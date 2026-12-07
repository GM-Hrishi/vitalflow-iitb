/**
 * Demo data, used only when the Firebase config is missing (the "Demo data" badge
 * is always on screen then). The nodes have the same shape as beds/<bed> so they
 * go through the same normalizing code as real data. Nothing here is a
 * measurement.
 */

/** A bed whose unit stopped reporting this long ago, in the demo. */
const OFFLINE_FOR_MS = 5 * 60_000

const HOUR = 3_600_000

const infusion = (state, over = {}) => ({
  state,
  elapsedSec: 0,
  startedAt: 0,
  doseVolumeMl: 100,
  dosesTotal: 4,
  dosesDone: 0,
  rev: 3,
  updatedAt: 0,
  updatedBy: 'device',
  ...over,
})

/**
 * One calm, running bed: the base every demo bed is built from.
 * @param {number} now
 */
function calm(now, over = {}) {
  return {
    weightGrams: 98.4,
    flowRateMlPerHr: 98,
    bottlePercentRemaining: 62,
    bottleEmpty: false,
    lastUpdated: now,
    sensorOnline: true,
    backlog: 0,
    finger: true,
    signal: 'ok',
    heartRate: 74,
    spo2: 97,
    rhythm: 'regular',
    irregularProb: 0.04,
    baselinePct: 100,
    hrLow: 58,
    hrHigh: 96,
    hrOutOfRange: false,
    unresponsive: false,
    fluidMl: 62,
    capacityMl: 100,
    bottlePresent: true,
    cfg: { rxMlHr: 100, devPct: 30, lowPct: 10, volumeMl: 100 },
    vitalsOn: true,
    bpOn: false,
    wifiSsid: 'Ward-WiFi',
    rssi: -58,
    infusion: infusion('running', { elapsedSec: 2712, startedAt: now - 2_712_000, dosesDone: 1 }),
    ...over,
  }
}

/**
 * The demo ward as `beds/` would deliver it at time `now`. The offline demo bed
 * keeps an old `lastUpdated`, so the browser sees it go quiet like a real unit.
 * @param {number} now
 * @param {number} startedAt  When the demo began, so the offline bed's stamp never changes.
 */
export function mockBeds(now, startedAt) {
  return {
    'bed-01': calm(now, { bpOn: true, bpEst: { sys: 122, dia: 78, calAt: now - 40 * 60_000, experimental: true } }),
    'bed-02': calm(now, {
      finger: false, signal: 'no-finger', heartRate: undefined, spo2: undefined, rhythm: undefined,
      flowRateMlPerHr: 0, bottlePercentRemaining: 100, fluidMl: 100,
      infusion: infusion('idle', { dosesTotal: 1 }),
    }),
    'bed-03': calm(now, {
      flowRateMlPerHr: 0, bottlePercentRemaining: 74, fluidMl: 74,
      infusion: infusion('paused', { elapsedSec: 1260, startedAt: now - 1_900_000, dosesDone: 2, dosesTotal: 6 }),
    }),
    'bed-04': calm(now, {
      flowRateMlPerHr: 0, bottlePercentRemaining: 38, fluidMl: 38,
      infusion: infusion('done', { elapsedSec: 14_400, startedAt: now - 15_000_000, dosesDone: 4 }),
    }),
    'bed-05': calm(now, {
      bottleEmpty: true, bottlePercentRemaining: 1, fluidMl: 1, flowRateMlPerHr: 0, weightGrams: 16.2,
      alarms: ['bottle-empty'],
    }),
    'bed-06': calm(now, { flowRateMlPerHr: 0, bottlePercentRemaining: 48, fluidMl: 48, alarms: ['flow-stopped'] }),
    'bed-07': calm(now, { flowRateMlPerHr: 172, bottlePercentRemaining: 44, fluidMl: 44, alarms: ['flow-high'] }),
    'bed-08': calm(now, { flowRateMlPerHr: 41, bottlePercentRemaining: 71, fluidMl: 71, alarms: ['flow-low'] }),
    'bed-09': calm(now, { bottlePercentRemaining: 8, fluidMl: 8, alarms: ['low-volume'] }),
    'bed-10': calm(now, { heartRate: 44, alarms: ['hr-low', 'hr-out-of-range'], hrOutOfRange: true }),
    'bed-11': calm(now, {
      heartRate: undefined, spo2: undefined, rhythm: undefined, unresponsive: true, unresponsiveWhy: 'no-pulse',
      alarms: ['patient-unresponsive'],
    }),
    'bed-12': calm(now, {
      heartRate: 128, rhythm: 'irregular', irregularProb: 0.82, alarms: ['hr-high', 'irregular-rhythm'],
    }),
    'bed-13': calm(now, {
      vitalsOn: false, signal: 'off', finger: false, heartRate: undefined, spo2: undefined, rhythm: undefined,
      hrLow: undefined, hrHigh: undefined, baselinePct: undefined, hrOutOfRange: undefined, unresponsive: undefined,
    }),
    'bed-14': calm(startedAt - OFFLINE_FOR_MS, { lastUpdated: startedAt - OFFLINE_FOR_MS }),
    'bed-15': calm(now, { sensorOnline: false, weightGrams: 0, flowRateMlPerHr: 0, bottlePercentRemaining: 0 }),
    // Bottle lifted off: only the tube hangs on the hook. Newer firmware says so with bottlePresent: false.
    'bed-16': calm(now, {
      bottlePresent: false, bottleEmpty: false, weightGrams: 14.2, fluidMl: 0, bottlePercentRemaining: 0, flowRateMlPerHr: 0,
    }),
  }
}

/** Small deterministic pseudo-random, so the demo trend is the same on every load. */
function seeded(seed) {
  let s = [...seed].reduce((a, c) => (a * 31 + c.charCodeAt(0)) >>> 0, 7)
  return () => {
    s = (Math.imul(s, 1664525) + 1013904223) >>> 0
    return s / 4294967296
  }
}

/**
 * About one hour of one-per-second flow history for a bed, as normalizeHistorySample
 * would return it. The flow wanders around the bed's current flow.
 * @param {string} id
 * @param {number} flow  Current flow, mL/h.
 * @param {number} now
 */
export function mockHistory(id, flow, now) {
  const rand = seeded(id)
  const out = []
  for (let t = now - HOUR; t <= now; t += 1_000) {
    const wobble = flow > 0 ? (rand() - 0.5) * 0.14 * flow : 0
    out.push({
      t,
      flowRateMlPerHr: Math.max(0, Math.round((flow + wobble) * 10) / 10),
      approxTime: false,
    })
  }
  return out
}

/**
 * Demo unusual-flow events, keyed like events/<bed>: the epoch ms the event began.
 * @param {number} now
 * @returns {Record<string, Record<string, object>>}
 */
export function mockEvents(now) {
  const at = (minAgo) => String(now - minAgo * 60_000)
  return {
    'bed-07': {
      [at(12)]: { type: 'fast', durationS: 95, peakFlow: 188, expectedFlow: 100 },
      [at(150)]: { type: 'jump', durationS: 2, peakFlow: 310, expectedFlow: 100 },
    },
    'bed-08': { [at(30)]: { type: 'slow', durationS: 140, peakFlow: 36, expectedFlow: 100 } },
    'bed-06': { [at(5)]: { type: 'stalled', durationS: 70, expectedFlow: 100 } },
    'bed-01': { [at(410)]: { type: 'slow', durationS: 75, peakFlow: 64, expectedFlow: 100, approxTime: true } },
  }
}

/** Demo patient IDs. Two beds are left without one so "No patient ID" shows too. */
export function mockPatients() {
  return {
    'bed-01': 'MRN-20417',
    'bed-02': 'MRN-20433',
    'bed-03': 'MRN-20452',
    'bed-05': 'MRN-20468',
    'bed-06': 'MRN-20471',
    'bed-07': 'MRN-20489',
    'bed-09': 'MRN-20502',
  }
}
