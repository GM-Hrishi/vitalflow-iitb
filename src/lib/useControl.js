import { useCallback, useEffect, useState, useSyncExternalStore } from 'react'

import { adoptUnitValue, initialForm, markClean, setField, syncForm } from './formSync.js'
import { writes } from './controlClient.js'

/** Write status of one sub-object of one bed, or undefined. */
export function useWrite(bedId, key) {
  const all = useSyncExternalStore(writes.subscribe, writes.getState)
  return all[`${bedId}/${key}`]
}

/**
 * Form state that follows the unit without ever overwriting what is being typed.
 * @param {Record<string, string>} unit  The unit's current values as strings.
 */
export function useSyncedForm(unit) {
  const [form, setForm] = useState(() => initialForm(unit))
  const signature = JSON.stringify(unit)
  useEffect(() => {
    setForm((f) => syncForm(f, JSON.parse(signature)))
  }, [signature])
  return {
    form,
    set: useCallback((name, value) => setForm((f) => setField(f, name, value)), []),
    adopt: useCallback((name) => setForm((f) => adoptUnitValue(f, name)), []),
    clean: useCallback(() => setForm((f) => markClean(f, JSON.parse(signature))), [signature]),
  }
}
