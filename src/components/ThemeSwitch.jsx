import { setTheme, useTheme } from '../lib/theme.js'
import { Icon } from './Icon.jsx'

export function ThemeSwitch() {
  const theme = useTheme()
  const next = theme === 'night' ? 'light' : 'night'
  return (
    <button
      type="button"
      className="vf-btn vf-btn-icon"
      onClick={() => setTheme(next)}
      aria-label={next === 'night' ? 'Switch to night theme' : 'Switch to light theme'}
    >
      <Icon name={theme === 'night' ? 'sun' : 'moon'} size="l" />
    </button>
  )
}
