/**
 * The one module that talks to control/ in the database. Real mode: set() under
 * control/<bed>/<key> with a server timestamp. Demo mode: nothing leaves the browser.
 */
import { ref, serverTimestamp, set } from 'firebase/database'

import { ensureSignedIn, isMockMode, rtdb } from './firebase.js'
import { makeWriter } from './control.js'
import { MOCK_APPLY_DELAY_MS } from './mockControl.js'
import { createWriteStore } from './writes.js'

/** Demo mode: telemetry.jsx plugs the in-browser stand-in unit in here. */
export const mockUnit = { apply: null }

async function realSet(path, value) {
  const signedIn = await ensureSignedIn()
  if (!signedIn.ok) throw new Error('not signed in')
  await set(ref(rtdb, path), value)
}

function mockSet(path, value) {
  const [, bedId, key] = path.split('/')
  setTimeout(() => mockUnit.apply?.(bedId, key, value, Date.now()), MOCK_APPLY_DELAY_MS)
  return Promise.resolve()
}

export const writes = createWriteStore({
  writer: makeWriter({ set: isMockMode ? mockSet : realSet }),
  ts: isMockMode ? () => Date.now() : () => serverTimestamp(),
})
