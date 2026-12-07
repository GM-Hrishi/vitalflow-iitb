import assert from 'node:assert/strict'
import { test } from 'node:test'

import {
  CONFIRM_TIMEOUT_MS, CONTROL_KEYS, LIMITS, TEST_COLORS, TEST_PHRASES, buildBpCal, buildCfg, buildInfusion, buildSwitch, buildTest, evaluateWrite,
  infusionAction, makeWriter, newTestNonce, parseWhole, validateBpCalDraft, validateCfgDraft, validateInfusionDraft, validatePayload,
} from '../src/lib/control.js'
import { createMockControl } from '../src/lib/mockControl.js'
import { createWriteStore, isPending } from '../src/lib/writes.js'

const TS = { sentinel: 'SERVER_TIMESTAMP' }

// --- validation: every range, both edges, and junk ---------------------------------
const draftCfg = (over = {}) => ({ rxMlHr: '100', devPct: '30', lowPct: '10', volumeMl: '500', ...over })
for (const [name, [min, max]] of Object.entries({ rxMlHr: LIMITS.rxMlHr, devPct: LIMITS.devPct, lowPct: LIMITS.lowPct, volumeMl: LIMITS.volumeMl })) {
  test(`cfg ${name}: ${min} and ${max} pass, ${min - 1} and ${max + 1} fail`, () => {
    assert.equal(validateCfgDraft(draftCfg({ [name]: String(min) })).ok, true)
    assert.equal(validateCfgDraft(draftCfg({ [name]: String(max) })).ok, true)
    for (const bad of [String(min - 1), String(max + 1)]) {
      const r = validateCfgDraft(draftCfg({ [name]: bad }))
      assert.equal(r.ok, false)
      assert.match(r.errors[name], new RegExp(`from ${min} to ${max}`))
    }
  })
}

test('junk input is rejected: empty, decimals, letters, signs, exponent', () => {
  for (const bad of ['', ' ', '12.5', 'abc', '-5', '+5', '1e2', '0x10']) {
    assert.equal(validateCfgDraft(draftCfg({ volumeMl: bad })).ok, false, JSON.stringify(bad))
  }
  assert.equal(parseWhole(' 42 '), 42)
  assert.equal(validateCfgDraft(draftCfg({ rxMlHr: '0' })).ok, true) // 0 = no order
})

test('infusion fields: ranges and doses given <= total', () => {
  const d = (o) => validateInfusionDraft({ doseVolumeMl: '100', dosesTotal: '4', dosesDone: '1', ...o })
  assert.equal(d({}).ok, true)
  for (const [name, [min, max]] of [['doseVolumeMl', LIMITS.doseVolumeMl], ['dosesTotal', LIMITS.dosesTotal]]) {
    assert.equal(d({ [name]: String(min) }).ok, true)
    assert.equal(d({ [name]: String(max) }).ok, true)
    assert.equal(d({ [name]: String(min - 1) }).ok, false)
    assert.equal(d({ [name]: String(max + 1) }).ok, false)
  }
  assert.equal(d({ dosesDone: '0' }).ok, true)
  assert.equal(d({ dosesDone: '-1' }).ok, false)
  assert.equal(d({ dosesDone: '5' }).ok, false)
  assert.match(d({ dosesDone: '5' }).errors.dosesDone, /more than/)
  assert.equal(d({ dosesDone: '4' }).ok, true)
})

test('cuff reading: ranges and top number above bottom', () => {
  const d = (sys, dia) => validateBpCalDraft({ sys: String(sys), dia: String(dia) })
  assert.equal(d(70, 40).ok, true)
  assert.equal(d(250, 150).ok, true)
  assert.equal(d(69, 60).ok, false)
  assert.equal(d(251, 60).ok, false)
  assert.equal(d(120, 39).ok, false)
  assert.equal(d(160, 151).ok, false)
  assert.equal(d(100, 100).ok, false)
  assert.equal(d(90, 120).ok, false)
})

// --- infusion buttons ---------------------------------------------------------------
const unit = (state, o = {}) => ({ state, doseVolumeMl: 100, dosesTotal: 4, dosesDone: 1, rev: 6, ...o })

test('infusion buttons per state', () => {
  assert.equal(infusionAction('start', unit('idle')).fields.state, 'running')
  assert.equal(infusionAction('start', unit('paused')).fields.state, 'running')
  assert.equal(infusionAction('start', unit('running')).ok, false)
  assert.equal(infusionAction('start', unit('done')).ok, false)
  assert.equal(infusionAction('pause', unit('running')).fields.state, 'paused')
  assert.equal(infusionAction('pause', unit('paused')).ok, false)
  assert.deepEqual(infusionAction('reset', unit('running')).fields, { state: 'idle', doseVolumeMl: 100, dosesTotal: 4, dosesDone: 0 })
  assert.equal(infusionAction('reset', unit('idle', { dosesDone: 0 })).ok, false)
  assert.equal(infusionAction('doseDone', unit('running')).fields.dosesDone, 2)
  assert.equal(infusionAction('doseDone', unit('running')).fields.state, 'running')
  assert.equal(infusionAction('doseDone', unit('done', { dosesDone: 4 })).ok, false)
  assert.equal(infusionAction('doseDone', unit('paused', { dosesDone: 4 })).ok, false)
  assert.equal(infusionAction('start', undefined).ok, false)
})

test('the web never sends state "done"', () => {
  const all = ['idle', 'running', 'paused', 'done']
  for (const s of all) for (const a of ['start', 'pause', 'reset', 'doseDone']) {
    const r = infusionAction(a, unit(s))
    if (r.ok) assert.notEqual(r.fields.state, 'done')
  }
  const save = infusionAction('save', unit('done', { dosesDone: 4 }), { doseVolumeMl: 100, dosesTotal: 6, dosesDone: 4 })
  assert.equal(save.fields.state, 'paused')
})

// --- payloads: whole sub-objects, rev + 1, web stamp, nothing else ---------------------------
test('infusion payload: rev + 1, web stamp, no elapsedSec or startedAt', () => {
  const p = buildInfusion({ state: 'running', doseVolumeMl: 100, dosesTotal: 4, dosesDone: 2 }, 6, TS)
  assert.deepEqual(p, { state: 'running', doseVolumeMl: 100, dosesTotal: 4, dosesDone: 2, rev: 7, updatedAt: TS, updatedBy: 'web' })
  assert.equal('elapsedSec' in p || 'startedAt' in p, false)
  assert.equal(validatePayload('infusion', p).ok, true)
})

test('other payloads have exactly the expected fields', () => {
  assert.deepEqual(Object.keys(buildCfg({ rxMlHr: 1, devPct: 5, lowPct: 1, volumeMl: 50 }, TS)).sort(), ['devPct', 'lowPct', 'rxMlHr', 'updatedAt', 'updatedBy', 'volumeMl'])
  assert.deepEqual(buildSwitch(true, TS), { v: true, updatedAt: TS, updatedBy: 'web' })
  assert.deepEqual(buildBpCal({ sys: 120, dia: 80 }, TS), { sys: 120, dia: 80, at: TS, updatedAt: TS, updatedBy: 'web' })
})

function recorder() {
  const calls = []
  let t = 1_000_000
  const writer = makeWriter({ set: async (path, value) => void calls.push({ path, value }), now: () => t })
  return { calls, writer, tick: (ms) => (t += ms) }
}

test('the writer writes only control/<bed>/<one of six keys>, whole objects, never under beds/', async () => {
  const { calls, writer, tick } = recorder()
  const good = {
    infusion: buildInfusion({ state: 'paused', doseVolumeMl: 100, dosesTotal: 4, dosesDone: 0 }, 0, TS),
    cfg: buildCfg({ rxMlHr: 100, devPct: 30, lowPct: 10, volumeMl: 500 }, TS),
    vitalsOn: buildSwitch(false, TS),
    bpOn: buildSwitch(true, TS),
    bpCal: buildBpCal({ sys: 120, dia: 80 }, TS),
    test: buildTest({ kind: 'say', id: 'bag_empty', n: 3 }, TS),
  }
  for (const key of CONTROL_KEYS) {
    assert.deepEqual(await writer.write('bed-01', key, good[key]), { ok: true })
    tick(2000)
  }
  assert.deepEqual(calls.map((c) => c.path), CONTROL_KEYS.map((k) => `control/bed-01/${k}`))
  for (const c of calls) {
    assert.ok(c.path.startsWith('control/'))
    assert.equal(c.path.includes('beds/'), false)
    assert.equal(c.value.updatedBy, 'web')
    assert.equal(c.value.updatedAt, TS)
  }
  // Refused: other keys, other bed ids, bad payloads. Nothing reaches set().
  const before = calls.length
  assert.equal((await writer.write('bed-01', 'alarms', good.cfg)).reason, 'bad-key')
  assert.equal((await writer.write('bed-01/../x', 'cfg', good.cfg)).reason, 'bad-bed')
  assert.equal((await writer.write('..', 'cfg', good.cfg)).reason, 'bad-bed')
  assert.equal((await writer.write('bed-01', 'cfg', { ...good.cfg, elapsedSec: 5 })).reason, 'invalid')
  assert.equal((await writer.write('bed-01', 'cfg', { ...good.cfg, rxMlHr: 5000 })).reason, 'invalid')
  assert.equal((await writer.write('bed-01', 'cfg', { ...good.cfg, updatedBy: 'device' })).reason, 'invalid')
  assert.equal((await writer.write('bed-01', 'infusion', { ...good.infusion, state: 'done' })).reason, 'invalid')
  assert.equal((await writer.write('bed-01', 'infusion', { ...good.infusion, startedAt: 1 })).reason, 'invalid')
  assert.equal(calls.length, before)
})

test('throttle: two writes to the same sub-object are at least 1 s apart; other sub-objects are independent', async () => {
  const { calls, writer, tick } = recorder()
  const cfg = buildCfg({ rxMlHr: 100, devPct: 30, lowPct: 10, volumeMl: 500 }, TS)
  assert.equal((await writer.write('bed-01', 'cfg', cfg)).ok, true)
  tick(999)
  assert.equal((await writer.write('bed-01', 'cfg', cfg)).reason, 'throttled')
  assert.equal((await writer.write('bed-01', 'vitalsOn', buildSwitch(true, TS))).ok, true)
  assert.equal((await writer.write('bed-02', 'cfg', cfg)).ok, true)
  tick(1)
  assert.equal((await writer.write('bed-01', 'cfg', cfg)).ok, true)
  assert.equal(calls.length, 4)
})

test('a failed write reports failed and no detail leaks into the message', async () => {
  const writer = makeWriter({ set: async () => { throw Object.assign(new Error('PERMISSION_DENIED at /control'), { code: 'x' }) } })
  const store = createWriteStore({ writer, ts: () => TS })
  const orig = console.error
  console.error = () => {}
  await store.send('bed-01', 'vitalsOn', { v: true })
  console.error = orig
  const entry = store.getState()['bed-01/vitalsOn']
  assert.equal(entry.phase, 'failed')
  assert.doesNotMatch(entry.message, /PERMISSION|control/)
})

// --- Sent -> Applied by unit -------------------------------------------------------------
const reading = (o = {}) => ({ infusion: unit('running', { updatedBy: 'device' }), cfg: { rxMlHr: 100, devPct: 30, lowPct: 10, volumeMl: 500 }, vitalsOn: true, bpOn: false, ...o })

test('infusion: applied when rev matches and updatedBy is web; overtaken by a newer device change', () => {
  const e = { key: 'infusion', expected: { rev: 7 }, sentAt: 0 }
  assert.equal(evaluateWrite(e, reading(), 1000, false), 'waiting')
  assert.equal(evaluateWrite(e, reading({ infusion: unit('running', { rev: 7, updatedBy: 'web' }) }), 1000, false), 'applied')
  assert.equal(evaluateWrite(e, reading({ infusion: unit('running', { rev: 8, updatedBy: 'device' }) }), 1000, false), 'overtaken')
  assert.equal(evaluateWrite(e, reading({ infusion: unit('running', { rev: 7, updatedBy: 'device' }) }), 1000, false), 'waiting')
})

test('no confirmation: plain retry after 15 s, but an offline unit is not called a failure', () => {
  const e = { key: 'cfg', expected: { rxMlHr: 90, devPct: 30, lowPct: 10, volumeMl: 500 }, sentAt: 0 }
  assert.equal(evaluateWrite(e, reading(), CONFIRM_TIMEOUT_MS - 1, false), 'waiting')
  assert.equal(evaluateWrite(e, reading(), CONFIRM_TIMEOUT_MS, false), 'timeout')
  assert.equal(evaluateWrite(e, reading(), CONFIRM_TIMEOUT_MS * 4, true), 'offline')
  assert.equal(evaluateWrite(e, reading({ cfg: { ...e.expected } }), 100, false), 'applied')
})

test('switches and cuff calibration', () => {
  assert.equal(evaluateWrite({ key: 'vitalsOn', expected: { v: false }, sentAt: 0 }, reading({ vitalsOn: false }), 10, false), 'applied')
  assert.equal(evaluateWrite({ key: 'vitalsOn', expected: { v: false }, sentAt: 0 }, reading({ vitalsOn: true }), 10, false), 'waiting')
  assert.equal(evaluateWrite({ key: 'bpOn', expected: { v: true }, sentAt: 0 }, reading({ bpOn: true }), 10, false), 'applied')
  const cal = { key: 'bpCal', expected: {}, prior: 111, sentAt: 0 }
  assert.equal(evaluateWrite(cal, reading({ bpOn: false }), 10, false), 'saved')
  assert.equal(evaluateWrite(cal, reading({ bpOn: true, bpEst: { sys: 1, dia: 1, calAt: 111 } }), 10, false), 'waiting')
  assert.equal(evaluateWrite(cal, reading({ bpOn: true, bpEst: { sys: 1, dia: 1, calAt: 222 } }), 10, false), 'applied')
})

test('store: sending -> sent -> applied, and buttons stay off while waiting', async () => {
  const { writer } = recorder()
  const store = createWriteStore({ writer, ts: () => TS, now: () => 5000 })
  const p = store.send('bed-01', 'infusion', { state: 'running', doseVolumeMl: 100, dosesTotal: 4, dosesDone: 2 }, { rev: 6 })
  assert.equal(store.getState()['bed-01/infusion'].phase, 'sending')
  assert.equal(isPending(store.getState()['bed-01/infusion']), true)
  await p
  assert.equal(store.getState()['bed-01/infusion'].phase, 'sent')
  assert.equal(isPending(store.getState()['bed-01/infusion']), true)
  const bed = (inf) => [{ id: 'bed-01', unitOffline: false, reading: reading({ infusion: inf }) }]
  store.watch(bed(unit('running', { rev: 6, updatedBy: 'device' })), 6000)
  assert.equal(store.getState()['bed-01/infusion'].phase, 'sent')
  store.watch(bed(unit('running', { rev: 7, updatedBy: 'web' })), 7000)
  assert.equal(store.getState()['bed-01/infusion'].phase, 'applied')
  assert.equal(isPending(store.getState()['bed-01/infusion']), false)
  store.watch(bed(unit('running', { rev: 9, updatedBy: 'device' })), 9000) // latched: later changes do not reopen it
  assert.equal(store.getState()['bed-01/infusion'].phase, 'applied')
})

test('demo stand-in unit applies a write to the demo bed, and nothing else changes', () => {
  const m = createMockControl()
  const raw = { 'bed-01': { cfg: { rxMlHr: 100, devPct: 30, lowPct: 10, volumeMl: 100 }, infusion: { state: 'running', elapsedSec: 100, startedAt: 5, doseVolumeMl: 100, dosesTotal: 4, dosesDone: 1, rev: 3 }, vitalsOn: true }, 'bed-02': { cfg: { rxMlHr: 50 } } }
  m.apply('bed-01', 'infusion', buildInfusion({ state: 'running', doseVolumeMl: 100, dosesTotal: 4, dosesDone: 4 }, 3, 9), 9)
  const out = m.merge(raw, 9)
  assert.equal(out['bed-01'].infusion.state, 'done') // the unit, not the web, decides done
  assert.equal(out['bed-01'].infusion.updatedBy, 'web')
  assert.equal(out['bed-01'].infusion.rev, 4)
  assert.deepEqual(out['bed-02'], raw['bed-02'])
})

// --- hardware test (Settings) --------------------------------------------------------

test('test: 11 phrases and 6 colours, ids unique', () => {
  assert.equal(TEST_PHRASES.length, 11)
  assert.equal(TEST_COLORS.length, 6)
  assert.equal(new Set(TEST_PHRASES.map((p) => p.id)).size, 11)
})

test('test payload: valid say and led pass, wrong ids and numbers fail', () => {
  const ok = (kind, id, n = 5) => validatePayload('test', buildTest({ kind, id, n }, TS)).ok
  assert.equal(ok('say', 'bag_empty'), true)
  assert.equal(ok('led', 'purple'), true)
  assert.equal(ok('say', 'red'), false)
  assert.equal(ok('led', 'bag_empty'), false)
  assert.equal(ok('beep', 'red'), false)
  assert.equal(ok('say', 'bag_empty', 0), false)
  assert.equal(ok('say', 'bag_empty', 2_147_483_648), false)
  assert.equal(ok('say', 'bag_empty', 1.5), false)
  assert.equal(validatePayload('test', { ...buildTest({ kind: 'say', id: 'bag_empty', n: 5 }, TS), extra: 1 }).ok, false)
})

test('test nonce is a whole number in range', () => {
  assert.equal(newTestNonce(() => 0), 1)
  const top = newTestNonce(() => 0.9999999999)
  assert.ok(Number.isInteger(top) && top <= 2_147_483_647)
})

test('test confirm: matching ack applies, other results pass through, old ack waits', () => {
  const entry = { key: 'test', expected: { kind: 'say', id: 'bag_empty', n: 42 }, sentAt: 0 }
  assert.equal(evaluateWrite(entry, { testAck: { n: 42, r: 'done' } }, 1000, false), 'applied')
  assert.equal(evaluateWrite(entry, { testAck: { n: 42, r: 'no-voice' } }, 1000, false), 'no-voice')
  assert.equal(evaluateWrite(entry, { testAck: { n: 42, r: 'busy' } }, 1000, false), 'busy')
  assert.equal(evaluateWrite(entry, { testAck: { n: 7, r: 'done' } }, 1000, false), 'waiting')
  assert.equal(evaluateWrite(entry, {}, CONFIRM_TIMEOUT_MS, false), 'timeout')
})

test('writer accepts test under control/', async () => {
  const calls = []
  const w = makeWriter({ set: async (path, v) => calls.push([path, v]), now: () => 10_000 })
  const r = await w.write('bed-01', 'test', buildTest({ kind: 'led', id: 'green', n: 9 }, TS))
  assert.equal(r.ok, true)
  assert.equal(calls[0][0], 'control/bed-01/test')
})
