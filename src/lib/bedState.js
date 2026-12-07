/**
 * Pure bed logic: unit offline detection, the per-bed alarm list and ward order.
 * No React, no Firebase, no import.meta.env, so tests can run it in plain node.
 */
import { UNIT_OFFLINE_AFTER_MS } from './constants.js'
import { TIER_RANK, bedAlarms, topTier } from './alarms.js'
import { mergeReadings } from './flowHistory.js'
import { normalizeReading } from './reading.js'

/**
 * Record when the browser last saw a unit's `lastUpdated` value change.
 * The time is the browser's own receive time. The device clock is never compared
 * with the browser clock, so a unit with a wrong clock is still online.
 *
 * @param {{ stamp: number | undefined, seenAt: number } | undefined} prev
 * @param {number | undefined} stamp  The raw lastUpdated value just received.
 * @param {number} nowMs              Browser time of receipt.
 */
export function noteReceive(prev, stamp, nowMs) {
  if (!prev || prev.stamp !== stamp) return { stamp, seenAt: nowMs }
  return prev
}

/**
 * After the browser itself was disconnected, "unchanged for 15 s" says nothing
 * about the units. Start the clock again from the moment the connection returned.
 */
export function resetSeen(trackers, nowMs) {
  const next = {}
  for (const [id, t] of Object.entries(trackers)) next[id] = { ...t, seenAt: nowMs }
  return next
}

/**
 * Take a snapshot of `beds/` and fold it into the in-browser state: normalized
 * readings, receive trackers and the live trend buffer.
 *
 * @param {{ readings: Record<string, any>, history: Record<string, any[]>, trackers: Record<string, any> }} prev
 * @param {Record<string, unknown> | null} rawBeds  snapshot.val() of beds/
 * @param {number} nowMs
 */
export function ingestBeds(prev, rawBeds, nowMs) {
  const readings = {}
  const trackers = {}
  const forTrend = {}
  for (const [id, raw] of Object.entries(rawBeds ?? {})) {
    if (!raw || typeof raw !== 'object') continue
    const reading = normalizeReading(raw, id, nowMs)
    readings[id] = reading
    trackers[id] = noteReceive(prev.trackers[id], reading.stamp, nowMs)
    if (Number.isFinite(reading.lastUpdated)) forTrend[id] = reading
  }
  const merged = mergeReadings({ readings: prev.readings, history: prev.history }, forTrend)
  const history = {}
  for (const id of Object.keys(readings)) history[id] = merged.history[id] ?? []
  return { readings, history, trackers }
}

/**
 * Everything the screens need to know about one bed right now.
 *
 * @param {ReturnType<typeof normalizeReading>} reading
 * @param {{ seenAt: number } | undefined} tracker
 * @param {number} nowMs
 * @param {{ connected?: boolean }} [options]  connected: false while the browser itself has lost the database.
 */
export function deriveBedState(reading, tracker, nowMs, { connected = true } = {}) {
  // While the browser is disconnected it cannot tell which units went quiet.
  const unitOffline = connected && tracker !== undefined && nowMs - tracker.seenAt >= UNIT_OFFLINE_AFTER_MS
  const vitalsOff = reading.vitalsOn === false
  const loadCellOffline = reading.sensorOnline === false
  // Only when the unit says so (newer firmware). A dead weight sensor wins: then nothing is known.
  const noBottle = !loadCellOffline && reading.bottlePresent === false
  const alarms = bedAlarms({
    deviceAlarms: reading.alarms,
    unitOffline,
    vitalsOff,
    loadCellOffline,
    noBottle,
    reading,
  })
  return {
    id: reading.id,
    label: reading.label,
    reading,
    unitOffline,
    /** Browser time of the last update, for "last update 2 min ago". */
    lastSeenAt: tracker?.seenAt ?? null,
    vitalsOff,
    loadCellOffline,
    noBottle,
    alarms,
    tier: topTier(alarms),
  }
}

/**
 * Worst alarm first: high, then medium (an offline unit first, since nothing about
 * it is known), then calm beds. Ties keep bed order so rows do not jump around.
 *
 * @template {{ tier: 'high' | 'medium' | 'none', unitOffline: boolean, label: string }} T
 * @param {T[]} beds
 * @returns {T[]}
 */
export function sortBeds(beds) {
  return [...beds].sort(
    (a, b) =>
      TIER_RANK[b.tier] - TIER_RANK[a.tier] ||
      Number(b.unitOffline) - Number(a.unitOffline) ||
      a.label.localeCompare(b.label, undefined, { numeric: true }),
  )
}
