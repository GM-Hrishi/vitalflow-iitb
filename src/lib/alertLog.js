/**
 * Alert log: every alert episode a bed has raised, with when the dashboard
 * first saw it and when staff acknowledged it.
 *
 * "Detected in" is the gap between the unit's own reading timestamp (the
 * reading that first satisfied the condition) and the moment this dashboard
 * first evaluated it. It measures delivery delay from unit to screen, and is
 * only as accurate as the unit's clock (the firmware syncs it over NTP).
 * Persisted in this browser, capped, so a reload keeps the history.
 */

const STORAGE_KEY = 'vitalflow.alerts.v1'
const MAX_ENTRIES = 300

/**
 * @typedef {Object} AlertEntry
 * @property {string} id
 * @property {string} bedId
 * @property {string} bedLabel
 * @property {boolean} [simulated]  Raised by a simulated bed.
 * @property {string} ward
 * @property {string} kind
 * @property {'critical' | 'caution' | 'offline'} severity
 * @property {string} reason
 * @property {number} raisedAt   Unit reading time that first showed the condition.
 * @property {number} seenAt     When the dashboard first saw it.
 * @property {number | null} ackAt
 * @property {number | null} clearedAt
 */

/** @returns {AlertEntry[]} */
export function loadAlertLog() {
  try {
    const raw = localStorage.getItem(STORAGE_KEY)
    const parsed = raw ? JSON.parse(raw) : []
    return Array.isArray(parsed) ? parsed : []
  } catch {
    return []
  }
}

export function saveAlertLog(log) {
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(log))
  } catch {
    // Storage full or blocked: the log keeps working in memory.
  }
}

/**
 * Fold the current alerts of every bed into the log. Returns the same array
 * when nothing changed, so callers can skip a re-render.
 *
 * @param {AlertEntry[]} prev
 * @param {import('./telemetry.jsx').WardBed[]} beds
 * @param {number} now
 * @returns {AlertEntry[]}
 */
export function updateAlertLog(prev, beds, now) {
  const open = new Map()
  for (const entry of prev) {
    if (entry.clearedAt === null) open.set(`${entry.bedId}:${entry.kind}`, entry)
  }

  const present = new Set()
  const added = []
  const patches = new Map()

  for (const bed of beds) {
    // No reading yet means "still connecting", not "went offline".
    if (bed.paused || !bed.reading) continue
    const items =
      bed.channel === 'offline'
        ? [{ kind: 'sensor-offline', severity: 'offline', reason: 'Unit offline' }]
        : bed.alerts
    for (const alert of items) {
      const key = `${bed.id}:${alert.kind}`
      present.add(key)
      if (!open.has(key)) {
        // A condition that flickers (or the page reloading) must not spawn a
        // new row each time: reopen an episode cleared in the last 30 s.
        const recent = [...prev].reverse().find((e) => `${e.bedId}:${e.kind}` === key && e.clearedAt !== null && now - e.clearedAt < 30_000)
        if (recent) {
          patches.set(recent.id, { clearedAt: null })
          continue
        }
        const unitTime = bed.reading?.lastUpdated
        added.push({
          id: `${key}:${now}`,
          bedId: bed.id,
          bedLabel: bed.label,
          simulated: Boolean(bed.simulated),
          ward: bed.ward ?? 'Unassigned',
          kind: alert.kind,
          severity: alert.severity,
          reason: alert.reason,
          raisedAt: Number.isFinite(unitTime) ? Math.min(unitTime, now) : now,
          seenAt: now,
          ackAt: null,
          clearedAt: null,
        })
      }
    }
    const top = bed.alerts[0]
    if (bed.acknowledged && top) {
      const key = `${bed.id}:${top.kind}`
      const entry = open.get(key)
      if (entry && entry.ackAt === null) patches.set(entry.id, { ackAt: bed.acknowledgedAt ?? now })
    }
  }

  for (const [key, entry] of open) {
    if (!present.has(key) && !patches.has(entry.id)) patches.set(entry.id, { clearedAt: now })
    else if (!present.has(key)) patches.set(entry.id, { ...patches.get(entry.id), clearedAt: now })
  }

  if (added.length === 0 && patches.size === 0) return prev
  const next = prev.map((entry) => (patches.has(entry.id) ? { ...entry, ...patches.get(entry.id) } : entry))
  const merged = [...next, ...added]
  return merged.length > MAX_ENTRIES ? merged.slice(merged.length - MAX_ENTRIES) : merged
}

/** Mean of a list of numbers, or NaN for an empty list. */
function mean(values) {
  return values.length ? values.reduce((a, b) => a + b, 0) / values.length : NaN
}

/** Headline numbers for the Alerts page. */
export function alertStats(log, now) {
  const dayStart = new Date(now)
  dayStart.setHours(0, 0, 0, 0)
  const clinical = log.filter((e) => e.severity !== 'offline')
  return {
    todayCount: log.filter((e) => e.seenAt >= dayStart.getTime()).length,
    avgDetectMs: mean(clinical.map((e) => Math.max(0, e.seenAt - e.raisedAt))),
    avgAckMs: mean(clinical.filter((e) => e.ackAt !== null).map((e) => Math.max(0, e.ackAt - e.raisedAt))),
  }
}

/** CSV text for download. */
export function alertLogCsv(log) {
  const header = ['Bed', 'Ward', 'Alert', 'Severity', 'Raised', 'Detected in (s)', 'Acknowledged after (s)', 'Cleared']
  const iso = (ms) => (ms ? new Date(ms).toISOString() : '')
  const rows = log.map((e) => [
    e.bedLabel,
    e.ward,
    e.reason,
    e.severity,
    iso(e.raisedAt),
    Math.max(0, Math.round((e.seenAt - e.raisedAt) / 1000)),
    e.ackAt === null ? '' : Math.max(0, Math.round((e.ackAt - e.raisedAt) / 1000)),
    iso(e.clearedAt),
  ])
  const cell = (v) => `"${String(v).replace(/"/g, '""')}"`
  return [header, ...rows].map((r) => r.map(cell).join(',')).join('\n')
}
