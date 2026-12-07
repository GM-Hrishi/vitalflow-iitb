import assert from 'node:assert/strict'
import { test } from 'node:test'

import { bedHolding, buildPatient, normalizePatients, validatePatientId } from '../src/lib/patients.js'

test('patient ID: letters, digits and hyphens, 1 to 20 characters', () => {
  for (const ok of ['A', 'MRN-20417', '12345678901234567890', 'ab-CD-9']) {
    assert.deepEqual(validatePatientId(ok), { ok: true, value: ok })
  }
  assert.deepEqual(validatePatientId('  MRN-1  '), { ok: true, value: 'MRN-1' })
  for (const bad of ['', '   ', '123456789012345678901', 'MRN 1', 'A_B', 'Ravi Kumar', 'x/y', '<b>', 'é1']) {
    assert.equal(validatePatientId(bad).ok, false, bad)
  }
  assert.equal(validatePatientId(undefined).ok, false)
})

test('patient node: id, timestamp, written by web', () => {
  assert.deepEqual(buildPatient('MRN-1', 5), { id: 'MRN-1', updatedAt: 5, updatedBy: 'web' })
})

test('patients read: malformed nodes are dropped', () => {
  assert.deepEqual(
    normalizePatients({ 'bed-01': { id: 'MRN-1' }, 'bed-02': { id: 'has space' }, 'bed-03': null, 'bed-04': { id: 7 } }),
    { 'bed-01': 'MRN-1' },
  )
  assert.deepEqual(normalizePatients(null), {})
})

test('duplicate check ignores the same bed and case', () => {
  const p = { 'bed-01': 'MRN-1', 'bed-02': 'MRN-2' }
  assert.equal(bedHolding(p, 'mrn-2', 'bed-01'), 'bed-02')
  assert.equal(bedHolding(p, 'MRN-1', 'bed-01'), null)
  assert.equal(bedHolding(p, 'MRN-9', 'bed-01'), null)
})
