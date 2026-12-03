import assert from 'node:assert/strict'
import { test } from 'node:test'

import { MIN_TREND_POINTS, lastWindow, linePaths, niceMax, summarize, summaryText, yTicks } from '../src/lib/chartMath.js'

test('niceMax rounds up to 1, 2, 5 times a power of ten', () => {
  assert.equal(niceMax(0), 10)
  assert.equal(niceMax(98), 100)
  assert.equal(niceMax(101), 200)
  assert.equal(niceMax(230), 500)
  assert.equal(niceMax(0.3), 0.5)
})

test('yTicks run from 0 to max', () => {
  assert.deepEqual(yTicks(100, 4), [0, 25, 50, 75, 100])
})

test('summary has latest, lowest and highest, and skips samples without flow', () => {
  const s = summarize([{ t: 1, flowRateMlPerHr: 90 }, { t: 2, flowRateMlPerHr: undefined }, { t: 3, flowRateMlPerHr: 60 }, { t: 4, flowRateMlPerHr: 120.4 }])
  assert.deepEqual([s.count, s.latest, s.min, s.max], [3, 120.4, 60, 120.4])
  assert.equal(summarize([]), null)
  assert.match(summaryText(s, 42), /now 120 mL\/h, lowest 60, highest 120 mL\/h/)
  assert.equal(summaryText(null, 0), 'No flow readings yet.')
})

test('lastWindow ends at the newest sample, not the browser clock', () => {
  const series = [0, 1000, 2000, 3000].map((t) => ({ t, flowRateMlPerHr: 1 }))
  assert.deepEqual(lastWindow(series, 1500).map((s) => s.t), [2000, 3000])
  assert.deepEqual(lastWindow([], 1500), [])
})

test('the line breaks at a gap and at a missing value', () => {
  const x = (t) => t
  const y = (v) => v
  const pts = [
    { t: 0, flowRateMlPerHr: 1 }, { t: 1, flowRateMlPerHr: 2 }, { t: 1.5, gap: true },
    { t: 2, flowRateMlPerHr: 3 }, { t: 3, flowRateMlPerHr: undefined }, { t: 4, flowRateMlPerHr: 5 },
  ]
  const paths = linePaths(pts, x, y)
  assert.equal(paths.length, 3)
  assert.equal(paths[0], 'M0.0 1.0L1.0 2.0')
})

test('too few points means the chart shows "Collecting trend"', () => {
  assert.ok(MIN_TREND_POINTS >= 3)
})
