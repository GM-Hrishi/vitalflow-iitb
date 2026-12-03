import assert from 'node:assert/strict'
import { test } from 'node:test'

import { alarmMap, diffAlarms, sentence } from '../src/lib/announce.js'
import { formatAgo, formatElapsed, formatValue } from '../src/lib/format.js'

const bed = (id, alarms) => ({ id, label: `Bed ${id.slice(-2)}`, alarms: alarms.map(([kind, tier, label]) => ({ kind, tier, label })) })

test('a new high alarm and a cleared one are reported separately', () => {
  const before = alarmMap([bed('bed-01', [['low-volume', 'medium', 'Low volume']]), bed('bed-02', [])])
  const after = alarmMap([bed('bed-01', []), bed('bed-02', [['bottle-empty', 'high', 'Bottle empty']])])
  const d = diffAlarms(before, after)
  assert.deepEqual(d.high, ['Bed 02: Bottle empty'])
  assert.deepEqual(d.medium, [])
  assert.deepEqual(d.cleared, ['Bed 01: Low volume'])
})

test('no change, no announcement', () => {
  const m = alarmMap([bed('bed-01', [['flow-high', 'medium', 'Flow too fast']])])
  assert.deepEqual(diffAlarms(m, alarmMap([bed('bed-01', [['flow-high', 'medium', 'Flow too fast']])])), { high: [], medium: [], cleared: [] })
})

test('sentence cuts long bursts', () => {
  assert.equal(sentence('High alarm', []), '')
  assert.equal(sentence('High alarm', ['Bed 01: Bottle empty']), 'High alarm. Bed 01: Bottle empty.')
  assert.equal(sentence('Medium alarm', ['a', 'b', 'c', 'd', 'e']), 'Medium alarm. a. b. c. And 2 more.')
})

test('formatting', () => {
  assert.equal(formatElapsed(2712), '00:45:12')
  assert.equal(formatElapsed(-1), '—')
  assert.equal(formatAgo(500), 'just now')
  assert.equal(formatAgo(4000), '4 s ago')
  assert.equal(formatAgo(3 * 60_000), '3 min ago')
  assert.equal(formatAgo(65 * 60_000), '1 h 05 min ago')
  assert.equal(formatValue(undefined), '—')
  assert.equal(formatValue(97.4), '97')
})

import { actualText, allEvents, expectedText, filterEvents } from '../src/lib/events.js'
import { formatWhen } from '../src/lib/format.js'

test('events: merged newest first, filtered by bed and type, no thresholds in the words', () => {
  const beds = [
    { id: 'bed-01', label: 'Bed 01', events: [{ id: '1', t: 1000, type: 'slow', durationS: 5, peakFlow: 36, expectedFlow: 100, approxTime: false }] },
    { id: 'bed-02', label: 'Bed 02', events: [{ id: '2', t: 3000, type: 'fast', durationS: 5, peakFlow: 188, expectedFlow: 0, approxTime: true }, { id: '3', t: 2000, type: 'jump', durationS: 2, approxTime: false }] },
  ]
  const all = allEvents(beds)
  assert.deepEqual(all.map((e) => e.id), ['2', '3', '1'])
  assert.deepEqual(filterEvents(all, { bed: 'bed-02' }).map((e) => e.id), ['2', '3'])
  assert.deepEqual(filterEvents(all, { type: 'slow' }).map((e) => e.id), ['1'])
  assert.equal(actualText(all[0]), 'Highest 188 mL/h')
  assert.equal(actualText(all[2]), 'Lowest 36 mL/h')
  assert.equal(actualText(all[1]), null)
  assert.equal(expectedText(all[0]), 'No rate ordered')
  assert.equal(expectedText(all[2]), 'Ordered 100 mL/h')
})

test('formatWhen: today, yesterday, older, and the approximate ~ prefix', () => {
  const now = new Date(2026, 11, 3, 15, 0).getTime()
  assert.equal(formatWhen(new Date(2026, 11, 3, 9, 5).getTime(), false, now), '09:05')
  assert.equal(formatWhen(new Date(2026, 11, 3, 9, 5).getTime(), true, now), '~09:05')
  assert.equal(formatWhen(new Date(2026, 11, 2, 23, 59).getTime(), false, now), 'Yesterday 23:59')
  assert.equal(formatWhen(new Date(2026, 10, 28, 8, 0).getTime(), false, now), '28 Nov 08:00')
  assert.equal(formatWhen(0), '—')
})
