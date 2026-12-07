import assert from 'node:assert/strict'
import { test } from 'node:test'

import { bottleStatus, endsAtMs, flowingStretch, givenMl } from '../src/lib/bottle.js'

const NOW = 10_000_000
const series = (from, to, flowAt) => {
  const out = []
  for (let t = from; t <= to; t += 1000) out.push({ t, flowRateMlPerHr: flowAt(t) })
  return out
}

test('status: sensor offline wins, then empty, then flow', () => {
  assert.equal(bottleStatus({ loadCellOffline: true, reading: { bottleEmpty: true, flowRateMlPerHr: 90 } }), 'sensor-offline')
  assert.equal(bottleStatus({ reading: { bottleEmpty: true, flowRateMlPerHr: 90 } }), 'empty')
  assert.equal(bottleStatus({ reading: { flowRateMlPerHr: 90 } }), 'running')
  assert.equal(bottleStatus({ reading: { flowRateMlPerHr: 1 } }), 'not-flowing')
  assert.equal(bottleStatus({ reading: {} }), 'not-flowing')
})

test('given: size minus what is left, clamped, NaN when unknown', () => {
  assert.equal(givenMl({ capacityMl: 500, fluidMl: 380 }), 120)
  assert.equal(givenMl({ cfg: { volumeMl: 100 }, bottlePercentRemaining: 25 }), 75)
  assert.equal(givenMl({ capacityMl: 500, fluidMl: 520 }), 0)
  assert.equal(givenMl({ capacityMl: 500, fluidMl: -5 }), 500)
  assert.ok(Number.isNaN(givenMl({ fluidMl: 40 })))
  assert.ok(Number.isNaN(givenMl({ capacityMl: 500 })))
  // Empty could be "ran dry" or "no bottle hung": the unit cannot tell, so no amount is claimed.
  assert.ok(Number.isNaN(givenMl({ capacityMl: 500, fluidMl: 0, bottleEmpty: true })))
})

test('stretch: flowing since a known stop', () => {
  const h = series(NOW - 600_000, NOW, (t) => (t < NOW - 300_000 ? 0 : 100))
  assert.deepEqual(flowingStretch(h, NOW), { startMs: NOW - 300_000, durationMs: 300_000, atLeast: false })
})

test('stretch: a pause under a minute does not split it', () => {
  const h = series(NOW - 600_000, NOW, (t) => {
    if (t < NOW - 400_000) return 0
    if (t >= NOW - 200_000 && t < NOW - 160_000) return 0 // 40 s pause
    return 100
  })
  assert.equal(flowingStretch(h, NOW).startMs, NOW - 400_000)
})

test('stretch: a pause over a minute starts a new one', () => {
  const h = series(NOW - 600_000, NOW, (t) => {
    if (t >= NOW - 200_000 && t < NOW - 100_000) return 0 // 100 s pause
    return 100
  })
  const s = flowingStretch(h, NOW)
  assert.equal(s.startMs, NOW - 100_000)
  assert.equal(s.atLeast, false)
})

test('stretch: flowing for the whole window is "at least"', () => {
  const h = series(NOW - 3_600_000, NOW, () => 100)
  assert.deepEqual(flowingStretch(h, NOW), { startMs: NOW - 3_600_000, durationMs: 3_600_000, atLeast: true })
})

test('stretch: a hole in the data is "at least", not a stop', () => {
  const h = [...series(NOW - 900_000, NOW - 500_000, () => 100), ...series(NOW - 300_000, NOW, () => 100)]
  const s = flowingStretch(h, NOW)
  assert.equal(s.startMs, NOW - 300_000)
  assert.equal(s.atLeast, true)
})

test('stretch: null when not flowing now, or no data', () => {
  assert.equal(flowingStretch(series(NOW - 300_000, NOW, (t) => (t < NOW - 90_000 ? 100 : 0)), NOW), null)
  assert.equal(flowingStretch([], NOW), null)
  assert.equal(flowingStretch(undefined, NOW), null)
})

test('ends at: now plus time to empty, NaN when it cannot be said', () => {
  const bed = { reading: { capacityMl: 500, fluidMl: 100, flowRateMlPerHr: 100 } }
  assert.equal(endsAtMs(bed, NOW), NOW + 3_600_000)
  assert.ok(Number.isNaN(endsAtMs({ ...bed, unitOffline: true }, NOW)))
  assert.ok(Number.isNaN(endsAtMs({ ...bed, loadCellOffline: true }, NOW)))
  assert.ok(Number.isNaN(endsAtMs({ reading: { ...bed.reading, bottleEmpty: true } }, NOW)))
  assert.ok(Number.isNaN(endsAtMs({ reading: { ...bed.reading, flowRateMlPerHr: 0 } }, NOW)))
})

// --- no bottle hung (bottlePresent: false, newer firmware) ---------------------------
import { bedAlarms } from '../src/lib/alarms.js'
import { deriveBedState } from '../src/lib/bedState.js'
import { rowReason } from '../src/lib/bedView.js'

test('no bottle: own status, nothing claimed as given or ending', () => {
  const r = { bottlePresent: false, bottleEmpty: false, capacityMl: 500, fluidMl: 0, flowRateMlPerHr: 0 }
  assert.equal(bottleStatus({ noBottle: true, reading: r }), 'no-bottle')
  assert.equal(bottleStatus({ noBottle: true, loadCellOffline: true, reading: r }), 'sensor-offline')
  assert.ok(Number.isNaN(givenMl(r)))
  assert.ok(Number.isNaN(endsAtMs({ noBottle: true, reading: { ...r, flowRateMlPerHr: 50, fluidMl: 100 } }, NOW)))
})

test('empty with a bottle hung (newer firmware) counts the whole bottle as given', () => {
  assert.equal(givenMl({ bottlePresent: true, bottleEmpty: true, capacityMl: 500, fluidMl: 0 }), 500)
  // Older firmware: no bottlePresent, so an empty reading claims nothing.
  assert.ok(Number.isNaN(givenMl({ bottleEmpty: true, capacityMl: 500, fluidMl: 0 })))
})

test('no bottle drops line alarms but keeps vitals alarms', () => {
  const list = bedAlarms({ deviceAlarms: ['bottle-empty', 'flow-stopped', 'hr-low'], unitOffline: false, vitalsOff: false, loadCellOffline: false, noBottle: true })
  assert.deepEqual(list.map((a) => a.kind), ['hr-low'])
})

test('bed state: bottlePresent false means noBottle, unless the weight sensor is offline', () => {
  const base = { id: 'bed-01', label: 'Bed 01', alarms: ['bottle-empty'], vitalsOn: true, sensorOnline: true, bottlePresent: false }
  const bed = deriveBedState(base, { seenAt: NOW }, NOW)
  assert.equal(bed.noBottle, true)
  assert.equal(bed.alarms.length, 0)
  assert.equal(rowReason(bed, 'just now'), 'No bottle hung')
  assert.equal(deriveBedState({ ...base, sensorOnline: false }, { seenAt: NOW }, NOW).noBottle, false)
  assert.equal(deriveBedState({ ...base, bottlePresent: undefined }, { seenAt: NOW }, NOW).noBottle, false)
})
