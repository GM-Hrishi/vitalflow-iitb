// Contrast check for the design tokens, both themes. Usage: node tools/contrast/check-contrast.mjs
// Reads src/styles/tokens.css, so it checks the values the app really ships.
import { readFileSync } from 'node:fs'

const css = readFileSync(new URL('../../src/styles/tokens.css', import.meta.url), 'utf8')

function tokensIn(block) {
  const out = {}
  for (const m of block.matchAll(/--([\w-]+):\s*(#[0-9a-fA-F]{6})\b/g)) out[m[1]] = m[2]
  return out
}
const lightBlock = css.slice(css.indexOf(':root, [data-theme="light"]'), css.indexOf('[data-theme="night"]'))
const nightBlock = css.slice(css.indexOf('[data-theme="night"]'), css.indexOf(':root {', css.indexOf('[data-theme="night"]')))
const themes = { light: tokensIn(lightBlock), night: { ...tokensIn(lightBlock), ...tokensIn(nightBlock) } }

function lum(hex) {
  const c = [1, 3, 5].map((i) => parseInt(hex.slice(i, i + 2), 16) / 255)
  const [r, g, b] = c.map((v) => (v <= 0.03928 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4))
  return 0.2126 * r + 0.7152 * g + 0.0722 * b
}
export function ratio(a, b) {
  const [hi, lo] = [lum(a), lum(b)].sort((x, y) => y - x)
  return (hi + 0.05) / (lo + 0.05)
}

// [foreground, background, minimum ratio, what it is]
const TEXT = 4.5
const UI = 3
const PAIRS = [
  ['ink', 'bg', TEXT], ['ink', 'surface', TEXT], ['ink', 'sunken', TEXT], ['ink', 'raised', TEXT],
  ['ink-muted', 'bg', TEXT], ['ink-muted', 'surface', TEXT], ['ink-muted', 'sunken', TEXT],
  ['primary', 'bg', TEXT], ['primary', 'surface', TEXT], ['primary', 'primary-tint', TEXT],
  ['on-primary', 'primary', TEXT], ['on-primary', 'primary-hover', TEXT],
  ['ink', 'primary-tint', TEXT],
  ['ok', 'ok-tint', TEXT], ['ok', 'surface', TEXT],
  ['caution', 'caution-tint', TEXT], ['caution', 'surface', TEXT], ['caution', 'bg', TEXT],
  ['on-caution', 'caution-fill', TEXT], ['ink', 'caution-tint', TEXT],
  ['critical', 'critical-tint', TEXT], ['critical', 'surface', TEXT], ['critical', 'bg', TEXT],
  ['on-critical', 'critical-fill', TEXT], ['ink', 'critical-tint', TEXT],
  ['offline', 'offline-tint', TEXT], ['offline', 'surface', TEXT], ['ink', 'offline-tint', TEXT],
  ['ink-muted', 'offline-tint', TEXT], ['ink-muted', 'caution-tint', TEXT], ['ink-muted', 'critical-tint', TEXT],
  ['line-strong', 'surface', UI], ['line-strong', 'bg', UI], ['focus', 'bg', UI], ['focus', 'surface', UI],
]

let failures = 0
for (const [theme, t] of Object.entries(themes)) {
  for (const [fg, bg, min] of PAIRS) {
    const r = ratio(t[fg], t[bg])
    const ok = r >= min
    if (!ok) failures++
    console.log(`${ok ? 'pass' : 'FAIL'}  ${theme.padEnd(5)}  ${fg} on ${bg}  ${r.toFixed(2)}:1  (need ${min})`)
  }
}
console.log(failures ? `\n${failures} pair(s) below the minimum.` : '\nAll pairs meet the minimum.')
process.exit(failures ? 1 : 0)
