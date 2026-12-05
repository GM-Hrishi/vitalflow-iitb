import assert from 'node:assert/strict'
import { test } from 'node:test'

import { deriveBedState, ingestBeds, noteReceive, resetSeen, sortBeds } from '../src/lib/bedState.js'
import { mockBeds } from '../src/lib/mockWard.js'
import { bedLabel, normalizeEvent, normalizeReading } from '../src/lib/reading.js'

const T0 = 1_800_000_000_000
const base = { weightGrams: 100, flowRateMlPerHr: 90, bottlePercentRemaining: 60, bottleEmpty: false, lastUpdated: T0, sensorOnline: true }

// --- unit offline: the browser's own clock, 15 s -------------------------------------
test('offline exactly when the browser has not seen lastUpdated change for 15 s', () => {
  const r = normalizeReading(base, 'bed-01', T0)
  const tracker = noteReceive(undefined, r.stamp, T0)
  assert.equal(deriveBedState(r, tracker, T0 + 14_999).unitOffline, false)
  assert.equal(deriveBedState(r, tracker, T0 + 15_000).unitOffline, true)
})

test('stale data: an unchanged lastUpdated never refreshes the receive time', () => {
  let t = noteReceive(undefined, 123, T0)
  t = noteReceive(t, 123, T0 + 10_000)
  assert.equal(t.seenAt, T0)
  t = noteReceive(t, 124, T0 + 12_000)
  assert.equal(t.seenAt, T0 + 12_000)
})

test('device clock is never compared with the browser clock', () => {
  // The unit's clock is a year behind and a year ahead: it still counts as online while lastUpdated keeps changing.
  for (const stamp of [T0 - 365 * 86_400_000, T0 + 365 * 86_400_000]) {
    const r = normalizeReading({ ...base, lastUpdated: stamp }, 'bed-01', T0)
    const tracker = noteReceive(undefined, r.stamp, T0)
    assert.equal(deriveBedState(r, tracker, T0 + 1000).unitOffline, false)
    const next = noteReceive(tracker, stamp + 300, T0 + 5000)
    assert.equal(deriveBedState(r, next, T0 + 6000).unitOffline, false)
  }
})

test('browser disconnected: nobody is declared offline; the clock restarts when it reconnects', () => {
  const r = normalizeReading(base, 'bed-01', T0)
  const tracker = noteReceive(undefined, r.stamp, T0)
  assert.equal(deriveBedState(r, tracker, T0 + 60_000, { connected: false }).unitOffline, false)
  const reset = resetSeen({ 'bed-01': tracker }, T0 + 60_000)
  assert.equal(deriveBedState(r, reset['bed-01'], T0 + 70_000).unitOffline, false)
  assert.equal(deriveBedState(r, reset['bed-01'], T0 + 75_000).unitOffline, true)
})

test('an offline bed shows exactly one alarm: Unit offline, medium', () => {
  const r = normalizeReading({ ...base, alarms: ['bottle-empty'] }, 'bed-01', T0)
  const view = deriveBedState(r, noteReceive(undefined, r.stamp, T0), T0 + 20_000)
  assert.deepEqual(view.alarms.map((a) => [a.kind, a.tier]), [['unit-offline', 'medium']])
  assert.equal(view.tier, 'medium')
})

// --- sensorOnline means the load cell only ----------------------------------------
test('sensorOnline false is a weight-sensor alarm, not an offline unit', () => {
  const r = normalizeReading({ ...base, sensorOnline: false }, 'bed-01', T0)
  const view = deriveBedState(r, noteReceive(undefined, r.stamp, T0), T0 + 1000)
  assert.equal(view.unitOffline, false)
  assert.equal(view.loadCellOffline, true)
  assert.deepEqual(view.alarms.map((a) => a.kind), ['weight-sensor-offline'])
})

// --- vitals off -------------------------------------------------------------------
test('vitalsOn false: no heart rate, spo2, rhythm, limits or unresponsive flag, even if the unit still sent them', () => {
  const r = normalizeReading(
    { ...base, vitalsOn: false, heartRate: 70, spo2: 97, rhythm: 'irregular', irregularProb: 0.9, hrLow: 50, hrHigh: 100, hrOutOfRange: true, unresponsive: true, signal: 'ok' },
    'bed-01', T0,
  )
  for (const key of ['heartRate', 'spo2', 'rhythm', 'irregularProb', 'hrLow', 'hrHigh', 'unresponsiveWhy']) assert.equal(r[key], undefined, key)
  assert.equal(r.hrOutOfRange, false)
  assert.equal(r.unresponsive, false)
  assert.equal(r.signal, 'off')
  assert.equal(r.vitalsOn, false)
})

test('signal "off" alone also means vitals off', () => {
  const r = normalizeReading({ ...base, signal: 'off', heartRate: 70 }, 'bed-01', T0)
  assert.equal(r.vitalsOn, false)
  assert.equal(r.heartRate, undefined)
})

test('vitals off is a calm state: no alarm, even when the unit lists a heart-rate alarm', () => {
  const r = normalizeReading({ ...base, vitalsOn: false, alarms: ['hr-low'] }, 'bed-01', T0)
  const view = deriveBedState(r, noteReceive(undefined, r.stamp, T0), T0 + 1000)
  assert.equal(view.vitalsOff, true)
  assert.equal(view.tier, 'none')
})

// --- contract fields --------------------------------------------------------------
test('hrLow and hrHigh are integer limits and only kept as a valid pair', () => {
  assert.deepEqual(
    [normalizeReading({ ...base, hrLow: 55, hrHigh: 95 }, 'b', T0).hrLow, normalizeReading({ ...base, hrLow: 55, hrHigh: 95 }, 'b', T0).hrHigh],
    [55, 95],
  )
  assert.equal(normalizeReading({ ...base, hrLow: 55 }, 'b', T0).hrLow, undefined)
  assert.equal(normalizeReading({ ...base, hrLow: 55.5, hrHigh: 95 }, 'b', T0).hrLow, undefined)
  assert.equal(normalizeReading({ ...base, hrLow: 95, hrHigh: 55 }, 'b', T0).hrLow, undefined)
})

test('infusion, cfg, wifi and alarms are read; out-of-range values are dropped', () => {
  const r = normalizeReading({
    ...base,
    cfg: { rxMlHr: 100, devPct: 30, lowPct: 10, volumeMl: 500 },
    infusion: { state: 'running', elapsedSec: 61, startedAt: T0, doseVolumeMl: 100, dosesTotal: 4, dosesDone: 1, rev: 7, updatedAt: T0, updatedBy: 'web' },
    wifiSsid: 'Ward', rssi: -60, alarms: ['flow-high', 'flow-high', 'x<y'],
  }, 'bed-01', T0)
  assert.equal(r.cfg.volumeMl, 500)
  assert.equal(r.infusion.rev, 7)
  assert.equal(r.infusion.updatedBy, 'web')
  assert.equal(r.wifiSsid, 'Ward')
  assert.equal(r.rssi, -60)
  assert.deepEqual(r.alarms, ['flow-high', 'xy'])
  assert.equal(normalizeReading({ ...base, cfg: { rxMlHr: 1000, devPct: 30, lowPct: 10, volumeMl: 500 } }, 'b', T0).cfg, undefined)
  assert.equal(normalizeReading({ ...base, infusion: { state: 'weird' } }, 'b', T0).infusion, undefined)
  assert.equal(normalizeReading({ ...base, rssi: 5 }, 'b', T0).rssi, undefined)
})

test('alarms as an object (sparse array from the database) and a missing alarms field both work', () => {
  assert.deepEqual(normalizeReading({ ...base, alarms: { 0: 'flow-low', 2: 'low-volume' } }, 'b', T0).alarms, ['flow-low', 'low-volume'])
  assert.deepEqual(normalizeReading(base, 'b', T0).alarms, [])
})

test('bpEst is shown only when bpOn is true and the estimate is valid', () => {
  const est = { sys: 120, dia: 80, calAt: T0, experimental: true }
  assert.deepEqual(normalizeReading({ ...base, bpOn: true, bpEst: est }, 'b', T0).bpEst, { sys: 120, dia: 80, calAt: T0 })
  assert.equal(normalizeReading({ ...base, bpOn: false, bpEst: est }, 'b', T0).bpEst, undefined)
  assert.equal(normalizeReading({ ...base, bpOn: true }, 'b', T0).bpEst, undefined)
  assert.equal(normalizeReading({ ...base, bpOn: true, bpEst: { ...est, sys: 300 } }, 'b', T0).bpEst, undefined)
})

test('the legacy wifi field is ignored', () => {
  assert.equal('wifi' in normalizeReading({ ...base, wifi: true }, 'b', T0), false)
})

test('bed names come from the key, never from a field', () => {
  assert.equal(bedLabel('bed-01'), 'Bed 01')
  assert.equal(normalizeReading({ ...base, label: '<script>' }, 'bed-07', T0).label, 'Bed 07')
})

test('events: valid ones parse, bad key or type is dropped', () => {
  const e = normalizeEvent(String(T0), { type: 'fast', durationS: 90, peakFlow: 180, expectedFlow: 100, approxTime: true })
  assert.deepEqual(e, { id: String(T0), t: T0, type: 'fast', durationS: 90, peakFlow: 180, expectedFlow: 100, approxTime: true })
  assert.equal(normalizeEvent('123', { type: 'fast', durationS: 1 }), null)
  assert.equal(normalizeEvent(String(T0), { type: 'melt', durationS: 1 }), null)
})

// --- ingest and order ---------------------------------------------------------------
test('ingest: one trend point per second, trackers follow lastUpdated, vanished beds are dropped', () => {
  let s = { readings: {}, history: {}, trackers: {} }
  s = ingestBeds(s, { 'bed-01': { ...base, lastUpdated: T0 }, 'bed-02': { ...base, lastUpdated: T0 } }, T0)
  s = ingestBeds(s, { 'bed-01': { ...base, lastUpdated: T0 + 300 }, 'bed-02': { ...base, lastUpdated: T0 } }, T0 + 300)
  assert.equal(s.history['bed-01'].length, 1)
  assert.equal(s.trackers['bed-01'].seenAt, T0 + 300)
  assert.equal(s.trackers['bed-02'].seenAt, T0)
  s = ingestBeds(s, { 'bed-01': { ...base, lastUpdated: T0 + 1200 } }, T0 + 1200)
  assert.equal(s.history['bed-01'].length, 2)
  assert.deepEqual(Object.keys(s.readings), ['bed-01'])
  assert.equal(ingestBeds(s, null, T0 + 2000).readings['bed-01'], undefined)
})

test('demo ward covers every tier, vitals off, offline, and sorts worst first', () => {
  const startedAt = T0
  const now = T0 + 60_000 // the offline demo bed has been silent for six minutes
  let s = { readings: {}, history: {}, trackers: {} }
  s = ingestBeds(s, mockBeds(T0, startedAt), T0)
  s = ingestBeds(s, mockBeds(now, startedAt), now)
  const views = Object.values(s.readings).map((r) => deriveBedState(r, s.trackers[r.id], now))
  const by = Object.fromEntries(views.map((v) => [v.id, v]))
  assert.equal(by['bed-05'].tier, 'high')
  assert.equal(by['bed-07'].tier, 'medium')
  assert.equal(by['bed-01'].tier, 'none')
  assert.equal(by['bed-13'].vitalsOff, true)
  assert.equal(by['bed-14'].unitOffline, true)
  assert.equal(by['bed-15'].loadCellOffline, true)
  const order = sortBeds(views)
  assert.equal(order[0].tier, 'high')
  const lastHigh = order.map((v) => v.tier).lastIndexOf('high')
  const firstNone = order.map((v) => v.tier).indexOf('none')
  assert.ok(lastHigh < firstNone)
  assert.equal(order[lastHigh + 1].unitOffline, true) // offline first among medium
  for (const kind of ['bottle-empty', 'flow-stopped', 'flow-high', 'flow-low', 'low-volume', 'hr-low', 'hr-out-of-range', 'patient-unresponsive', 'irregular-rhythm', 'hr-high']) {
    assert.ok(views.some((v) => v.alarms.some((a) => a.kind === kind)), `demo covers ${kind}`)
  }
  for (const state of ['idle', 'running', 'paused', 'done']) {
    assert.ok(views.some((v) => v.reading.infusion?.state === state), `demo covers infusion ${state}`)
  }
})
