import { useEffect } from 'react'
import { Link, useRouteError } from 'react-router'

import { Icon } from '../components/Icon.jsx'
import { usePageMeta } from '../lib/usePageMeta.js'

/** Route error screen. The user sees one plain sentence; the detail goes to the console only. */
export function ErrorPage() {
  const error = useRouteError()
  usePageMeta('Something went wrong', 'The page could not be shown.', { noindex: true })
  useEffect(() => {
    console.error('Route error', error)
  }, [error])
  return (
    <div className="vf vf-app vf-main">
      <div className="vf-note vf-note-error vf-narrow" role="alert">
        <Icon name="high" />
        <div className="vf-stack">
          <h1 className="vf-title-m">Something went wrong</h1>
          <p>This page could not be shown. Reload it, or go back to the ward.</p>
          <div className="vf-actions">
            <button type="button" className="vf-btn vf-btn-secondary" onClick={() => window.location.reload()}>
              Reload
            </button>
            <Link className="vf-btn vf-btn-primary" to="/">
              Go to the ward
            </Link>
          </div>
        </div>
      </div>
    </div>
  )
}
