/**
 * The one module that writes patients/ in the database. Real mode: set() or remove()
 * at patients/<bed>, stamped with the server time. Demo mode: nothing leaves the browser.
 */
import { ref, remove, serverTimestamp, set } from 'firebase/database'

import { PATIENTS_PATH, ensureSignedIn, isMockMode, rtdb } from './firebase.js'
import { buildPatient, validatePatientId } from './patients.js'

/** Demo mode: telemetry.jsx plugs its patient list in here. */
export const mockPatientStore = { apply: null }

/** Same plain-id rule telemetry uses before putting a key in a path. */
const SAFE_BED = /^[A-Za-z0-9_-]{1,48}$/

async function signedInRef(bedId) {
  if (!SAFE_BED.test(bedId)) throw new Error('bad bed id')
  const signedIn = await ensureSignedIn()
  if (!signedIn.ok) throw new Error('not signed in')
  return ref(rtdb, `${PATIENTS_PATH}/${bedId}`)
}

/** Resolves when the database has the new ID. Rejects on a bad ID, no sign-in, or a rules refusal. */
export async function savePatientId(bedId, raw) {
  const check = validatePatientId(raw)
  if (!check.ok) throw new Error(check.error)
  if (isMockMode) {
    mockPatientStore.apply?.(bedId, check.value)
    return
  }
  await set(await signedInRef(bedId), buildPatient(check.value, serverTimestamp()))
}

/** Removes the bed's patient ID. */
export async function clearPatientId(bedId) {
  if (isMockMode) {
    mockPatientStore.apply?.(bedId, null)
    return
  }
  await remove(await signedInRef(bedId))
}
