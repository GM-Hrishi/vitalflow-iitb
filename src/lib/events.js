/** Words and filtering for the unusual-flow events log. Pure. The unit owns the thresholds, so none appear here. */

export const EVENT_TYPES = {
  fast: { label: 'Flow too fast', icon: 'fast', filter: 'Too fast' },
  slow: { label: 'Flow too slow', icon: 'slow', filter: 'Too slow' },
  stalled: { label: 'Flow stopped', icon: 'stalled', filter: 'Stopped' },
  jump: { label: 'Sudden jump', icon: 'jump', filter: 'Jump' },
}

/** Flat list across beds, newest first. */
export function allEvents(beds) {
  return beds
    .flatMap((b) => b.events.map((e) => ({ ...e, bedId: b.id, bedLabel: b.label })))
    .sort((a, b) => b.t - a.t || a.bedLabel.localeCompare(b.bedLabel, undefined, { numeric: true }))
}

/** @param {{ bedId: string, type: string }[]} events @param {{ bed?: string, type?: string }} f */
export function filterEvents(events, { bed, type } = {}) {
  return events.filter((e) => (!bed || e.bedId === bed) && (!type || e.type === type))
}

/** "Highest 188 mL/h" for fast, "Lowest 36 mL/h" for slow. Nothing for the other types: the contract defines no extreme for them. */
export function actualText(e) {
  if (!Number.isFinite(e.peakFlow)) return null
  if (e.type === 'fast') return `Highest ${Math.round(e.peakFlow)} mL/h`
  if (e.type === 'slow') return `Lowest ${Math.round(e.peakFlow)} mL/h`
  return null
}

export function expectedText(e) {
  if (!Number.isFinite(e.expectedFlow)) return null
  return e.expectedFlow > 0 ? `Ordered ${Math.round(e.expectedFlow)} mL/h` : 'No rate ordered'
}
