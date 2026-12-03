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
