/**
 * Write status per sub-object ("Sending", "Sent", "Applied by unit", ...).
 * A small store outside React so the status survives navigating between pages.
 * The writer and clock are injected, so tests run without Firebase.
 */
import { buildBpCal, buildCfg, buildInfusion, buildSwitch, buildTest, evaluateWrite } from './control.js'

/** @typedef {'sending' | 'sent' | 'applied' | 'saved' | 'overtaken' | 'no-voice' | 'busy' | 'timeout' | 'failed'} Phase */

export function createWriteStore({ writer, ts, now = Date.now }) {
  /** @type {Record<string, { key: string, phase: Phase, expected: any, prior?: any, sentAt: number, unitOffline: boolean, message?: string }>} */
  let state = {}
  const listeners = new Set()
  const emit = (next) => {
    state = next
    for (const l of listeners) l()
  }
  const put = (path, entry) => emit({ ...state, [path]: entry })

  return {
    getState: () => state,
    subscribe(l) {
      listeners.add(l)
      return () => listeners.delete(l)
    },

    /**
     * Build the whole sub-object and send it. `rev` is the unit's current infusion rev
     * (infusion only); `prior` is whatever the unit showed before (bpCal only).
     * @returns {Promise<{ ok: boolean, reason?: string }>}
     */
    async send(bedId, key, fields, { rev = 0, prior } = {}) {
      const stamp = ts()
      const payload =
        key === 'infusion' ? buildInfusion(fields, rev, stamp)
        : key === 'cfg' ? buildCfg(fields, stamp)
        : key === 'bpCal' ? buildBpCal(fields, stamp)
        : key === 'test' ? buildTest(fields, stamp)
        : buildSwitch(fields.v, stamp)
      const path = `${bedId}/${key}`
      const t = now()
      // Expected values for the "applied" check. A server timestamp is not a number yet, so it is left out.
      const expected = key === 'infusion' ? { rev: payload.rev } : key === 'bpCal' ? {} : { ...fields }  // test: { kind, id, n }
      put(path, { key, phase: 'sending', expected, prior, sentAt: t, unitOffline: false })
      const result = await writer.write(bedId, key, payload)
      if (result.ok) {
        put(path, { ...state[path], phase: 'sent', sentAt: now() })
      } else {
        if (result.reason === 'failed') console.error('control write failed', result.error?.code ?? result.error)
        put(path, {
          ...state[path],
          phase: 'failed',
          message: result.reason === 'throttled' ? 'Wait a second, then try again.' : 'The change could not be sent. Check the connection and try again.',
        })
      }
      return result
    },

    /** Re-check every write that is waiting for the unit. Called when readings change. */
    watch(beds, nowMs) {
      let next = null
      for (const [path, entry] of Object.entries(state)) {
        if (entry.phase !== 'sent') continue
        const bed = beds.find((b) => b.id === path.split('/')[0])
        if (!bed) continue
        const verdict = evaluateWrite(entry, bed.reading, nowMs, bed.unitOffline)
        const phase = verdict === 'waiting' || verdict === 'offline' ? 'sent' : verdict
        const unitOffline = verdict === 'offline'
        if (phase !== entry.phase || unitOffline !== entry.unitOffline) {
          next ??= { ...state }
          next[path] = { ...entry, phase, unitOffline }
        }
      }
      if (next) emit(next)
    },

    dismiss(bedId, key) {
      const { [`${bedId}/${key}`]: _gone, ...rest } = state
      emit(rest)
    },
  }
}

/** True while a change to this sub-object is in flight or not yet confirmed: the buttons stay off. */
export function isPending(entry) {
  return Boolean(entry) && (entry.phase === 'sending' || (entry.phase === 'sent' && !entry.unitOffline))
}
