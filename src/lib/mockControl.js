/**
 * Demo mode only: stands in for the unit so the controls can be tried without
 * hardware. Writes go nowhere; this applies them to the demo beds locally, a
 * moment later, the way a unit would. The UI says "Demo only, not sent to a unit".
 */
export const MOCK_APPLY_DELAY_MS = 1500

export function createMockControl() {
  /** @type {Record<string, Record<string, any>>} */
  const overrides = {}
  return {
    apply(bedId, key, payload, nowMs) {
      overrides[bedId] ??= {}
      overrides[bedId][key] = { ...payload, appliedAt: nowMs }
    },

    /** Return the demo nodes with the applied writes laid over them. */
    merge(rawBeds, nowMs) {
      const out = { ...rawBeds }
      for (const [bedId, o] of Object.entries(overrides)) {
        const base = out[bedId]
        if (!base) continue
        const next = { ...base }
        if (o.cfg) next.cfg = { rxMlHr: o.cfg.rxMlHr, devPct: o.cfg.devPct, lowPct: o.cfg.lowPct, volumeMl: o.cfg.volumeMl }
        if (o.vitalsOn) {
          next.vitalsOn = o.vitalsOn.v
          if (!o.vitalsOn.v) Object.assign(next, { signal: 'off', finger: false, heartRate: undefined, spo2: undefined, rhythm: undefined })
          else if (base.vitalsOn === false) Object.assign(next, { signal: 'ok', finger: true, heartRate: 74, spo2: 97, rhythm: 'regular' })
        }
        if (o.bpOn) next.bpOn = o.bpOn.v
        if (o.test) next.testAck = { n: o.test.n, r: 'done' }
        if (o.bpCal && next.bpOn) {
          // A made-up trend near the cuff reading, enough to see the screen work.
          next.bpEst = { sys: o.bpCal.sys + 2, dia: o.bpCal.dia - 1, calAt: o.bpCal.at, experimental: true }
        } else if (!next.bpOn) delete next.bpEst
        if (o.infusion) {
          const i = o.infusion
          const finished = i.dosesDone >= i.dosesTotal
          const state = finished ? 'done' : i.state
          const running = state === 'running'
          next.infusion = {
            ...base.infusion,
            state,
            doseVolumeMl: i.doseVolumeMl,
            dosesTotal: i.dosesTotal,
            dosesDone: i.dosesDone,
            rev: i.rev,
            updatedAt: i.appliedAt,
            updatedBy: 'web',
            elapsedSec: state === 'idle' ? 0 : (base.infusion?.elapsedSec ?? 0) + (running ? Math.floor((nowMs - i.appliedAt) / 1000) : 0),
            startedAt: state === 'idle' ? 0 : (base.infusion?.startedAt || i.appliedAt),
          }
        }
        out[bedId] = next
      }
      return out
    },
  }
}
