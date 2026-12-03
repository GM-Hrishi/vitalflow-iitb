// Run: npm test   (node's built-in test runner, no extra dependency)
import assert from 'node:assert/strict'
import { test } from 'node:test'

import { ALARM_KINDS, bedAlarms, resolveAlarm, topTier } from '../src/lib/alarms.js'

const calm = { deviceAlarms: [], unitOffline: false, vitalsOff: false, loadCellOffline: false }

// The firmware's names and tiers (rules.h alarmKindName / alarmIsCritical). Mirrored by owner decision.
const FIRMWARE = {
  'patient-unresponsive': 'high',
  'hr-low': 'high',
  'bottle-empty': 'high',
  'flow-stopped': 'high',
  'hr-high': 'medium',
  'irregular-rhythm': 'medium',
  'hr-out-of-range': 'medium',
  'flow-high': 'medium',
  'flow-low': 'medium',
  'low-volume': 'medium',
}

for (const [name, tier] of Object.entries(FIRMWARE)) {
  test(`alarm ${name} is ${tier}`, () => {
    const alarms = bedAlarms({ ...calm, deviceAlarms: [name] })
    assert.equal(alarms.length, 1)
    assert.equal(alarms[0].kind, name)
    assert.equal(alarms[0].tier, tier)
    assert.ok(alarms[0].icon && alarms[0].label)
    assert.equal(topTier(alarms), tier)
  })
}

test('every firmware alarm name is mapped, and nothing extra', () => {
  assert.deepEqual(Object.keys(ALARM_KINDS).sort(), Object.keys(FIRMWARE).sort())
})

test('no alarms means tier none', () => {
  assert.equal(topTier(bedAlarms(calm)), 'none')
})

test('high alarms sort before medium, ties keep firmware order', () => {
  const alarms = bedAlarms({ ...calm, deviceAlarms: ['low-volume', 'flow-high', 'bottle-empty', 'hr-low'] })
  assert.deepEqual(alarms.map((a) => a.kind), ['hr-low', 'bottle-empty', 'flow-high', 'low-volume'])
})

test('an unknown alarm name is kept, shown as medium plain text', () => {
  const [alarm] = bedAlarms({ ...calm, deviceAlarms: ['new-thing'] })
  assert.equal(alarm.tier, 'medium')
  assert.equal(alarm.label, 'new-thing')
  assert.equal(resolveAlarm('<b>x</b>').label, 'bx/b')
})

test('unit offline: one medium alarm, the unit\'s own stale alarms are hidden', () => {
  const alarms = bedAlarms({ ...calm, unitOffline: true, deviceAlarms: ['bottle-empty'] })
  assert.deepEqual(alarms.map((a) => [a.kind, a.tier]), [['unit-offline', 'medium']])
})

test('vitals off: vitals alarms are dropped, line alarms stay', () => {
  const alarms = bedAlarms({ ...calm, vitalsOff: true, deviceAlarms: ['hr-low', 'irregular-rhythm', 'patient-unresponsive', 'flow-high'] })
  assert.deepEqual(alarms.map((a) => a.kind), ['flow-high'])
})

test('weight sensor offline: bottle and flow alarms are dropped, the sensor alarm is added (medium), vitals stay', () => {
  const alarms = bedAlarms({ ...calm, loadCellOffline: true, deviceAlarms: ['bottle-empty', 'flow-stopped', 'hr-high'] })
  assert.deepEqual(alarms.map((a) => [a.kind, a.tier]), [['hr-high', 'medium'], ['weight-sensor-offline', 'medium']])
})

test('detail line carries numbers, never thresholds', () => {
  const [a] = bedAlarms({
    ...calm, deviceAlarms: ['flow-high'], reading: { flowRateMlPerHr: 172.4, cfg: { rxMlHr: 100 } },
  })
  assert.equal(a.detail, 'Flow 172 mL/h, ordered 100 mL/h.')
})

test('SpO2 and BP never produce an alarm', () => {
  assert.equal(Object.keys(ALARM_KINDS).some((k) => /spo2|bp/.test(k)), false)
})
