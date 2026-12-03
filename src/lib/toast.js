import { useSyncExternalStore } from 'react'

/**
 * One short message at a time, so every action gets visible success or error
 * feedback. Rendered by <Toaster /> in App.jsx.
 */

const SHOW_MS = 4000

/** @type {{ message: string, tone: 'success' | 'error' } | null} */
let current = null
let timer
const listeners = new Set()

function emit() {
  for (const listener of listeners) listener()
}

/**
 * @param {string} message
 * @param {'success' | 'error'} [tone]
 */
export function notify(message, tone = 'success') {
  current = { message, tone }
  clearTimeout(timer)
  timer = setTimeout(() => {
    current = null
    emit()
  }, SHOW_MS)
  emit()
}

export function useToast() {
  return useSyncExternalStore(
    (listener) => {
      listeners.add(listener)
      return () => listeners.delete(listener)
    },
    () => current,
  )
}
