import assert from 'node:assert/strict'
import { test } from 'node:test'

import { initialForm, isDirty, markClean, setField, syncForm, adoptUnitValue } from '../src/lib/formSync.js'

test('a field nobody touched follows the unit silently', () => {
  const f = syncForm(initialForm({ dosesDone: '1' }), { dosesDone: '2' })
  assert.equal(f.draft.dosesDone, '2')
  assert.deepEqual(f.conflicts, {})
})

test('typing is never overwritten: the unit value is offered instead', () => {
  let f = initialForm({ dosesDone: '1', dosesTotal: '4' })
  f = setField(f, 'dosesDone', '3')
  f = syncForm(f, { dosesDone: '2', dosesTotal: '4' })
  assert.equal(f.draft.dosesDone, '3')
  assert.deepEqual(f.conflicts, { dosesDone: '2' })
  assert.equal(isDirty(f), true)
})

test('repeated syncs with the same unit value change nothing (no render churn)', () => {
  let f = setField(initialForm({ a: '1' }), 'a', '9')
  f = syncForm(f, { a: '2' })
  assert.equal(syncForm(f, { a: '2' }), f)
})

test('Use unit value takes the unit number and clears the notice', () => {
  let f = setField(initialForm({ a: '1' }), 'a', '9')
  f = syncForm(f, { a: '2' })
  f = adoptUnitValue(f, 'a')
  assert.equal(f.draft.a, '2')
  assert.deepEqual(f.conflicts, {})
  assert.equal(isDirty(f), false)
})

test('the unit changing to what was typed is no conflict (our own write coming back)', () => {
  let f = setField(initialForm({ a: '1' }), 'a', '9')
  f = syncForm(f, { a: '9' })
  assert.deepEqual(f.conflicts, {})
  assert.equal(isDirty(f), false)
})

test('typing the unit value back resolves the notice; markClean resets after a save', () => {
  let f = setField(initialForm({ a: '1' }), 'a', '9')
  f = syncForm(f, { a: '2' })
  f = setField(f, 'a', '2')
  assert.deepEqual(f.conflicts, {})
  assert.deepEqual(markClean(f, { a: '5' }), { draft: { a: '5' }, baseline: { a: '5' }, conflicts: {} })
})
