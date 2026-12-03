/**
 * Small derived values shared by the ward cards, the bed page and the family
 * view, so every screen quotes the same "empty in" figure.
 */

/** Hours and minutes from a duration in ms, e.g. "1 h 07 m" or "42 m". */
export function formatDuration(ms) {
  if (!Number.isFinite(ms) || ms < 0) return '—'
  const totalMin = Math.max(0, Math.round(ms / 60_000))
  const h = Math.floor(totalMin / 60)
  const m = totalMin % 60
  return h > 0 ? `${h} h ${String(m).padStart(2, '0')} m` : `${m} m`
}

/** Short seconds-aware duration for alert timings, e.g. "4 s", "2 m 05 s". */
export function formatShort(ms) {
  if (!Number.isFinite(ms) || ms < 0) return '—'
  const s = Math.round(ms / 1000)
  if (s < 60) return `${s} s`
  const m = Math.floor(s / 60)
  if (m < 60) return `${m} m ${String(s % 60).padStart(2, '0')} s`
  return `${Math.floor(m / 60)} h ${String(m % 60).padStart(2, '0')} m`
}

/** mL still in the bottle, from the unit's calibration or the registered size. */
export function remainingMl(reading, volumeMl) {
  if (Number.isFinite(reading?.fluidMl)) return reading.fluidMl
  const pct = reading?.bottlePercentRemaining
  return Number.isFinite(pct) ? (pct / 100) * volumeMl : NaN
}

/** Milliseconds until the bottle is empty at the current flow, or NaN when not flowing. */
export function timeToEmptyMs(reading, volumeMl) {
  const flow = reading?.flowRateMlPerHr
  const left = remainingMl(reading, volumeMl)
  return Number.isFinite(flow) && flow > 1 && Number.isFinite(left) ? (left / flow) * 3_600_000 : NaN
}

/**
 * Short code in the family link, so a bed's page is not guessable from its id.
 * This is a convenience, not security: there is no login in this build.
 */
export function familyCode(bedId) {
  let h = 2166136261
  for (const ch of `vitalflow:${bedId}`) h = Math.imul(h ^ ch.charCodeAt(0), 16777619)
  return (h >>> 0).toString(36).slice(0, 6)
}
