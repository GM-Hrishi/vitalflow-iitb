import { NavLink, Outlet } from 'react-router'

import { isFirebaseConfigured } from '../lib/firebase.js'
import { AlarmAnnouncer } from './AlarmAnnouncer.jsx'
import { Icon } from './Icon.jsx'
import { ThemeSwitch } from './ThemeSwitch.jsx'
import { WriteWatcher } from './WriteWatcher.jsx'

const TABS = [
  { to: '/', label: 'Ward', icon: 'bed', end: true },
  { to: '/events', label: 'Events', icon: 'list' },
  { to: '/settings', label: 'Settings', icon: 'gear' },
]

/** Shown whenever the app runs without Firebase config. Never hidden. */
function DemoBadge() {
  return (
    <span className="vf-tag vf-tag-exp" title="No database is configured. Beds on screen are made-up examples.">
      <Icon name="flask" size="s" />
      Demo data
    </span>
  )
}

/** Top bar, page outlet and bottom tabs. Tabs move to the top bar from 720 px (container query). */
export function AppChrome() {
  return (
    <div className="vf vf-app vf-shell">
      <a className="vf-btn vf-btn-primary vf-skip" href="#main">
        Skip to content
      </a>
      <header className="vf-top">
        <NavLink className="vf-brand" to="/" aria-label="VitalFlow, ward overview">
          <span className="vf-brand-mark" aria-hidden="true" />
          VitalFlow
        </NavLink>
        <nav className="vf-tabs" aria-label="Main">
          {TABS.map((tab) => (
            <NavLink key={tab.to} to={tab.to} end={tab.end}>
              {tab.label}
            </NavLink>
          ))}
        </nav>
        <span className="vf-top-spacer" />
        {!isFirebaseConfigured && <DemoBadge />}
        <ThemeSwitch />
      </header>
      <AlarmAnnouncer />
      <WriteWatcher />
      <main id="main" className="vf-main" tabIndex={-1}>
        <Outlet />
      </main>
      <footer className="vf-footer">
        © {new Date().getFullYear()} Team VitalFlow. A prototype for the IITB-Honeywell hackathon, not a certified medical device.
      </footer>
      <nav className="vf-tabbar" aria-label="Main">
        {TABS.map((tab) => (
          <NavLink key={tab.to} to={tab.to} end={tab.end}>
            <Icon name={tab.icon} size="l" />
            {tab.label}
          </NavLink>
        ))}
      </nav>
    </div>
  )
}
