/**
 * Patient IDs, kept at patients/<bed> as { id, updatedAt, updatedBy: 'web' }.
 * A hospital ID only: letters, digits and hyphens, 1 to 20 characters. No names.
 * Pure, so tests can run it in node. The same pattern is in database.rules.json.
 */

export const PATIENT_ID_MAX = 20
export const PATIENT_ID_RE = /^[A-Za-z0-9-]{1,20}$/

/** @returns {{ ok: true, value: string } | { ok: false, error: string }} */
export function validatePatientId(raw) {
  const value = String(raw ?? '').trim()
  if (value === '') return { ok: false, error: 'Enter a patient ID.' }
  if (value.length > PATIENT_ID_MAX) return { ok: false, error: `Use ${PATIENT_ID_MAX} characters or fewer.` }
  if (!PATIENT_ID_RE.test(value)) return { ok: false, error: 'Use letters, numbers and hyphens only.' }
  return { ok: true, value }
}

/** The node the website writes. `ts` is the server timestamp in real mode, a number in the demo. */
export function buildPatient(id, ts) {
  return { id, updatedAt: ts, updatedBy: 'web' }
}

/** patients/ as read from the database to { bedId: 'ID' }. Anything malformed is dropped. */
export function normalizePatients(raw) {
  const out = {}
  if (!raw || typeof raw !== 'object') return out
  for (const [bed, node] of Object.entries(raw)) {
    const id = node?.id
    if (typeof id === 'string' && PATIENT_ID_RE.test(id)) out[bed] = id
  }
  return out
}

/** The other bed already holding this ID, if any (compared without case). */
export function bedHolding(patients, id, exceptBedId) {
  const want = String(id).toLowerCase()
  for (const [bed, held] of Object.entries(patients ?? {})) {
    if (bed !== exceptBedId && String(held).toLowerCase() === want) return bed
  }
  return null
}
