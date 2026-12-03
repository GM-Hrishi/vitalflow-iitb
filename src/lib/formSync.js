/**
 * Keeps a form honest when the unit changes a value while someone is typing.
 *
 * `draft` is what is in the fields (strings), `baseline` what the unit showed
 * when the field was last in step with it. A field is dirty when draft differs
 * from baseline. A clean field follows the unit silently. A dirty field keeps
 * the typed text and gets a conflict, so nothing typed is ever overwritten.
 */

/** @param {Record<string, string>} unit */
export function initialForm(unit) {
  return { draft: { ...unit }, baseline: { ...unit }, conflicts: {} }
}

/**
 * Fold the unit's current values into the form.
 * @param {{ draft: Record<string,string>, baseline: Record<string,string>, conflicts: Record<string,string> }} form
 * @param {Record<string, string>} unit
 */
export function syncForm(form, unit) {
  const draft = { ...form.draft }
  const baseline = { ...form.baseline }
  const conflicts = { ...form.conflicts }
  let changed = false
  for (const name of Object.keys(unit)) {
    const u = unit[name]
    const dirty = form.draft[name] !== form.baseline[name]
    if (u === form.baseline[name] || u === form.conflicts[name]) continue
    changed = true
    if (!dirty || form.draft[name] === u) {
      draft[name] = u
      baseline[name] = u
      delete conflicts[name]
    } else {
      // Typed text stays; the unit's value is offered, not forced. The baseline stays put so the field stays dirty.
      conflicts[name] = u
    }
  }
  return changed ? { draft, baseline, conflicts } : form
}

/** "Use unit value": take the unit's value for one field and clear its notice. */
export function adoptUnitValue(form, name) {
  const u = form.conflicts[name]
  if (u === undefined) return form
  const { [name]: _gone, ...conflicts } = form.conflicts
  return { draft: { ...form.draft, [name]: u }, baseline: { ...form.baseline, [name]: u }, conflicts }
}

export function setField(form, name, value) {
  const draft = { ...form.draft, [name]: value }
  // Typing the unit's own value back resolves the conflict.
  const conflicts = form.conflicts[name] === value ? (({ [name]: _g, ...rest }) => rest)(form.conflicts) : form.conflicts
  return { ...form, draft, conflicts }
}

/** After a successful apply the unit and the form agree: nothing is dirty. */
export function markClean(form, unit) {
  return { draft: { ...unit }, baseline: { ...unit }, conflicts: {} }
}

export const isDirty = (form) => Object.keys(form.draft).some((k) => form.draft[k] !== form.baseline[k])
