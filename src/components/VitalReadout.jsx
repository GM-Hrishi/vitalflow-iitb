import { Icon } from './Icon.jsx'

/**
 * One live vital. `value` undefined shows the reason in `foot`, never a zero.
 * @param {{ icon?: string, label: string, value?: number | string, unit?: string, foot?: string,
 *   sev?: 'caution' | 'critical', big?: boolean, muted?: boolean }} props
 */
export function VitalReadout({ icon, label, value, unit, foot, sev, big = true, muted = false }) {
  const has = value !== undefined && value !== null
  return (
    <div className="vf-vital" data-sev={sev} data-state={muted || !has ? 'stale' : undefined}>
      <span className="vf-vital-head">
        {icon && <Icon name={icon} size="s" />}
        {label}
      </span>
      <span className="vf-vital-val">
        <span className={big ? 'vf-num-l' : 'vf-num-m'}>{has ? value : '—'}</span>
        {unit && <span className="vf-unit">{unit}</span>}
      </span>
      {foot && <span className="vf-vital-foot">{foot}</span>}
    </div>
  )
}
