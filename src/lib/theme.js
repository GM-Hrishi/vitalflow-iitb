import { useSyncExternalStore } from 'react'

/**
 * Light or night theme. The inline script in index.html sets the first value
 * before paint; this keeps it in step with the switch and with localStorage.
 * @typedef {'light' | 'night'} Theme
 */

const KEY = 'vf-theme'
const listeners = new Set()

/** @returns {Theme} */
function current() {
  return document.documentElement.getAttribute('data-theme') === 'night' ? 'night' : 'light'
}

/** @param {Theme} theme */
export function setTheme(theme) {
  document.documentElement.setAttribute('data-theme', theme)
  try {
    localStorage.setItem(KEY, theme)
  } catch {
    // Storage blocked: the choice lasts for this visit only.
  }
  for (const listener of listeners) listener()
}

/** @returns {Theme} */
export function useTheme() {
  return useSyncExternalStore(
    (listener) => {
      listeners.add(listener)
      return () => listeners.delete(listener)
    },
    current,
    () => 'light',
  )
}
