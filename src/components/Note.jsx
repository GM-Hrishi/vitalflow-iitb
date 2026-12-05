import { Icon } from './Icon.jsx'

const ICON = { info: 'info', error: 'high', offline: 'offline', change: 'sync', ok: 'ok' }

/**
 * Inline message. tone: info | error | offline | change | ok.
 * Errors are announced (role alert); the others are plain text.
 */
export function Note({ tone = 'info', children, role }) {
  return (
    <div className={`vf-note vf-note-${tone}`} role={role ?? (tone === 'error' ? 'alert' : undefined)}>
      <Icon name={ICON[tone]} />
      <div>{children}</div>
    </div>
  )
}
