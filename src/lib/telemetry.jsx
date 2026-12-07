import { createContext, useCallback, useContext, useEffect, useMemo, useState } from 'react'
import { limitToLast, onValue, orderByKey, query, ref, startAt } from 'firebase/database'

import {
  BEDS_PATH,
  CONTROL_PATH,
  EVENTS_PATH,
  HISTORY_PATH,
  PATIENTS_PATH,
  ensureSignedIn,
  isMockMode,
  rtdb,
} from './firebase.js'
import { deriveBedState, ingestBeds, resetSeen, sortBeds } from './bedState.js'
import { mergeLoggedHistory } from './flowHistory.js'
import { mockUnit } from './controlClient.js'
import { createMockControl } from './mockControl.js'
import { mockBeds, mockEvents, mockHistory, mockPatients } from './mockWard.js'
import { mockPatientStore } from './patientClient.js'
import { normalizePatients } from './patients.js'
import { normalizeEvent, normalizeHistorySample } from './reading.js'

/**
 * Live ward data. One provider owns every source so all screens agree on what is true.
 *
 *   beds/<bed>      live reading, replaced by the unit every 300 ms (read only)
 *   control/<bed>   what the web asked for (the only place the web writes, see control.js)
 *   events/<bed>    unusual-flow events (read only)
 *   history/<bed>   logged seconds, used for the longer chart window (read only)
 *   patients/<bed>  hospital patient ID, written by the website (see patientClient.js)
 *
 * Mock mode (no Firebase config) feeds made-up beds through the same pipeline.
 * It is never a fallback: with config present and the database unreachable, the
 * provider reports `unreachable` and shows no beds.
 */

/** How long the first connection may take before the dashboard says it cannot reach the database. */
export const CONNECT_TIMEOUT_MS = 10_000

/** The chart shows one hour; there is no point reading more history than that. */
const HISTORY_READ_MS = 60 * 60 * 1000

/** Most recent events read per bed. */
const EVENTS_READ_LIMIT = 100

/** Keys that came from the database are used in paths only if they look like plain ids. */
const SAFE_ID = /^[A-Za-z0-9_-]{1,48}$/

/**
 * @typedef {'mock' | 'connecting' | 'ready' | 'unreachable'} DataStatus
 *   mock: demo data, no config. connecting: waiting for the first bed snapshot.
 *   ready: live. unreachable: config present but no data within 10 s (or sign-in failed).
 */

const TelemetryContext = createContext(null)

const EMPTY = { readings: {}, history: {}, trackers: {} }

export function TelemetryProvider({ children }) {
  const [data, setData] = useState(EMPTY)
  const [control, setControl] = useState(/** @type {Record<string, any>} */ ({}))
  const [events, setEvents] = useState(/** @type {Record<string, any[]>} */ ({}))
  const [patients, setPatients] = useState(/** @type {Record<string, string>} */ ({}))
  const [conn, setConn] = useState({
    /** @type {DataStatus} */
    status: isMockMode ? 'mock' : 'connecting',
    // False while the browser itself has lost the database: offline detection pauses then.
    connected: isMockMode,
  })
  // Which beds have had their first history answer (even an empty one), so the chart can tell loading from empty.
  const [trendReady, setTrendReady] = useState(/** @type {Record<string, true>} */ ({}))
  const [attempt, setAttempt] = useState(0)
  const [now, setNow] = useState(() => Date.now())

  // One clock for "updated Xs ago" and offline detection, so every row ages in step.
  useEffect(() => {
    const timer = setInterval(() => setNow(Date.now()), 1000)
    return () => clearInterval(timer)
  }, [])

  // --- Demo data (no config only) ---------------------------------------------
  useEffect(() => {
    if (!isMockMode) return undefined
    const startedAt = Date.now()
    const unit = createMockControl()
    mockUnit.apply = (bedId, key, payload, at) => unit.apply(bedId, key, payload, at)
    const tick = () => {
      const t = Date.now()
      setData((prev) => ingestBeds(prev, unit.merge(mockBeds(t, startedAt), t), t))
    }
    tick()
    // Demo trend: about an hour of made-up flow, so the chart has something to draw.
    const trend = {}
    for (const [id, raw] of Object.entries(mockBeds(startedAt, startedAt))) {
      trend[id] = mockHistory(id, raw.flowRateMlPerHr ?? 0, startedAt)
    }
    setData((prev) => mergeLoggedHistory(prev, trend))
    setTrendReady(Object.fromEntries(Object.keys(trend).map((id) => [id, true])))
    const timer = setInterval(tick, 1000)
    setEvents(parseEvents(mockEvents(startedAt)))
    setPatients(mockPatients())
    mockPatientStore.apply = (bedId, id) =>
      setPatients((prev) => {
        const next = { ...prev }
        if (id) next[bedId] = id
        else delete next[bedId]
        return next
      })
    return () => {
      clearInterval(timer)
      mockUnit.apply = null
      mockPatientStore.apply = null
    }
  }, [])

  // --- Firebase: sign in, then watch beds/ ---------------------------------------
  useEffect(() => {
    if (isMockMode || !rtdb) return undefined
    let cancelled = false
    const unsubscribers = []
    setConn({ status: 'connecting', connected: false })

    const giveUp = setTimeout(() => {
      setConn((c) => (c.status === 'connecting' ? { ...c, status: 'unreachable' } : c))
    }, CONNECT_TIMEOUT_MS)

    ensureSignedIn().then((result) => {
      if (cancelled) return
      if (!result.ok) {
        clearTimeout(giveUp)
        setConn({ status: 'unreachable', connected: false })
        return
      }
      unsubscribers.push(
        onValue(ref(rtdb, '.info/connected'), (snap) => {
          const connected = snap.val() === true
          setConn((c) => ({ ...c, connected }))
          if (connected) setData((prev) => ({ ...prev, trackers: resetSeen(prev.trackers, Date.now()) }))
        }),
      )
      unsubscribers.push(
        onValue(
          ref(rtdb, BEDS_PATH),
          (snap) => {
            clearTimeout(giveUp)
            setConn((c) => ({ ...c, status: 'ready' }))
            setData((prev) => ingestBeds(prev, snap.val(), Date.now()))
          },
          (error) => {
            console.error('beds/ read failed', error?.code)
            clearTimeout(giveUp)
            setConn((c) => ({ ...c, status: 'unreachable' }))
          },
        ),
      )
      // Not fatal if denied (rules not deployed yet): beds still show, just without IDs.
      unsubscribers.push(
        onValue(
          ref(rtdb, PATIENTS_PATH),
          (snap) => setPatients(normalizePatients(snap.val())),
          (error) => console.error('patients/ read failed', error?.code),
        ),
      )
    })

    return () => {
      cancelled = true
      clearTimeout(giveUp)
      for (const unsubscribe of unsubscribers) unsubscribe()
    }
  }, [attempt])

  const retry = useCallback(() => setAttempt((n) => n + 1), [])

  // --- Firebase: control, events and history for every bed seen ---------------------
  const bedIds = useMemo(
    () => Object.keys(data.readings).filter((id) => SAFE_ID.test(id)).sort().join('|'),
    [data.readings],
  )
  useEffect(() => {
    if (isMockMode || !rtdb || conn.status !== 'ready' || !bedIds) return undefined
    const unsubscribers = []
    const since = String(Date.now() - HISTORY_READ_MS)
    for (const id of bedIds.split('|')) {
      unsubscribers.push(
        onValue(
          ref(rtdb, `${CONTROL_PATH}/${id}`),
          (snap) => setControl((prev) => ({ ...prev, [id]: snap.val() ?? null })),
          () => {},
        ),
        onValue(
          query(ref(rtdb, `${EVENTS_PATH}/${id}`), orderByKey(), limitToLast(EVENTS_READ_LIMIT)),
          (snap) => setEvents((prev) => ({ ...prev, [id]: parseEvents({ [id]: snap.val() })[id] ?? [] })),
          () => {},
        ),
        // Keys are the epoch ms the unit measured each second at. Not fatal if denied: the live buffer still draws.
        onValue(
          query(ref(rtdb, `${HISTORY_PATH}/${id}`), orderByKey(), startAt(since)),
          (snap) => {
            const samples = Object.values(snap.val() ?? {})
              .map((raw) => normalizeHistorySample(raw))
              .filter(Boolean)
              .sort((a, b) => a.t - b.t)
            setData((prev) => mergeLoggedHistory(prev, { [id]: samples }))
            setTrendReady((prev) => (prev[id] ? prev : { ...prev, [id]: true }))
          },
          () => setTrendReady((prev) => (prev[id] ? prev : { ...prev, [id]: true })),
        ),
      )
    }
    return () => {
      for (const unsubscribe of unsubscribers) unsubscribe()
    }
  }, [bedIds, conn.status])

  // --- Merge ---------------------------------------------------------------------
  const beds = useMemo(
    () =>
      Object.values(data.readings).map((reading) => ({
        ...deriveBedState(reading, data.trackers[reading.id], now, { connected: conn.connected }),
        history: data.history[reading.id] ?? [],
        trendReady: Boolean(trendReady[reading.id]),
        events: events[reading.id] ?? [],
        control: control[reading.id] ?? null,
        patientId: patients[reading.id] ?? null,
      })),
    [data, control, events, patients, trendReady, now, conn.connected],
  )

  const value = useMemo(
    () => ({
      status: conn.status,
      mock: isMockMode,
      /** False when the browser lost the database after it had connected. */
      connected: conn.connected,
      beds,
      sorted: sortBeds(beds),
      /** { bedId: 'patient ID' } for every bed that has one, for the duplicate check. */
      patients,
      now,
      retry,
    }),
    [conn, beds, patients, now, retry],
  )

  return <TelemetryContext.Provider value={value}>{children}</TelemetryContext.Provider>
}

/** { 'bed-01': { '<ms>': {...} } } to { 'bed-01': [event, ...] } newest first. */
function parseEvents(byBed) {
  const out = {}
  for (const [bed, nodes] of Object.entries(byBed ?? {})) {
    out[bed] = Object.entries(nodes ?? {})
      .map(([key, raw]) => normalizeEvent(key, raw))
      .filter(Boolean)
      .sort((a, b) => b.t - a.t)
  }
  return out
}

/**
 * @returns {{
 *   status: DataStatus, mock: boolean, connected: boolean,
 *   beds: any[], sorted: any[], patients: Record<string, string>, now: number, retry: () => void,
 * }}
 */
export function useTelemetry() {
  const ctx = useContext(TelemetryContext)
  if (!ctx) throw new Error('useTelemetry must be used inside <TelemetryProvider>')
  return ctx
}
