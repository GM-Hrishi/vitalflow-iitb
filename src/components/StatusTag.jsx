import { Icon } from './Icon.jsx'

/** @param {{ variant?: 'normal' | 'caution' | 'critical' | 'offline' | 'neutral' | 'exp', icon?: string, children: any }} props */
export function StatusTag({ variant = 'neutral', icon, children }) {
  return (
    <span className={`vf-tag vf-tag-${variant}`}>
      {icon && <Icon name={icon} size="s" />}
      {children}
    </span>
  )
}
