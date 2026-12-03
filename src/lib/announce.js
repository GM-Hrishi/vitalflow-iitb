/**
 * Screen-reader announcements for alarm changes. Pure: the component only
 * feeds it the bed list and speaks what it returns.
 */

/** @param {{ id: string, label: string, alarms: { kind: string, tier: string, label: string }[] }[]} beds */
export function alarmMap(beds) {
  const map = new Map()
  for (const bed of beds) {
    for (const alarm of bed.alarms) {
      map.set(`${bed.id}:${alarm.kind}`, { bed: bed.label, tier: alarm.tier, label: alarm.label })
    }
  }
  return map
}

/**
 * What changed between two alarm maps.
 * @returns {{ high: string[], medium: string[], cleared: string[] }}
 *   high and medium: newly raised alarms; cleared: alarms that ended.
 */
export function diffAlarms(prev, next) {
  const out = { high: [], medium: [], cleared: [] }
  for (const [key, a] of next) {
    if (!prev.has(key)) out[a.tier === 'high' ? 'high' : 'medium'].push(`${a.bed}: ${a.label}`)
  }
  for (const [key, a] of prev) {
    if (!next.has(key)) out.cleared.push(`${a.bed}: ${a.label}`)
  }
  return out
}

/** "High alarm. Bed 05: Bottle empty." Long lists are cut so a burst does not become a speech. */
export function sentence(prefix, items, max = 3) {
  if (items.length === 0) return ''
  const shown = items.slice(0, max).join('. ')
  const more = items.length > max ? `. And ${items.length - max} more` : ''
  return `${prefix}. ${shown}${more}.`
}
