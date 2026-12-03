/** Display formatting. Pure, so tests can run it in node. */

/** Seconds as hh:mm:ss, e.g. 2712 -> "00:45:12". */
export function formatElapsed(totalSec) {
  if (!Number.isFinite(totalSec) || totalSec < 0) return '—'
  const s = Math.floor(totalSec)
  const pad = (n) => String(n).padStart(2, '0')
  return `${pad(Math.floor(s / 3600))}:${pad(Math.floor((s % 3600) / 60))}:${pad(s % 60)}`
}

/** 24-hour local clock time, "~" in front when the unit's clock was only an estimate. */
export function formatClock(epochMs, approx = false) {
  if (!Number.isFinite(epochMs) || epochMs <= 0) return '—'
  const d = new Date(epochMs)
  const pad = (n) => String(n).padStart(2, '0')
  return `${approx ? '~' : ''}${pad(d.getHours())}:${pad(d.getMinutes())}`
}

/** "just now", "4 s ago", "3 min ago", "1 h 05 min ago". Input is a duration in ms. */
export function formatAgo(ms) {
  if (!Number.isFinite(ms)) return '—'
  const s = Math.max(0, Math.round(ms / 1000))
  if (s < 2) return 'just now'
  if (s < 60) return `${s} s ago`
  const min = Math.floor(s / 60)
  if (min < 60) return `${min} min ago`
  return `${Math.floor(min / 60)} h ${String(min % 60).padStart(2, '0')} min ago`
}

/** A live value for display: rounded, or the em dash when unknown. Never a made-up zero. */
export function formatValue(value, digits = 0) {
  return Number.isFinite(value) ? value.toFixed(digits) : '—'
}

/** Words for the infusion state. */
export const INFUSION_WORD = { idle: 'Not started', running: 'Running', paused: 'Paused', done: 'Done' }
