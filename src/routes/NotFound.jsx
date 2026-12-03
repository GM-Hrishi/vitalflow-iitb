import { Link } from 'react-router'

import { usePageMeta } from '../lib/usePageMeta.js'

export function Component() {
  usePageMeta('Page not found', 'This page does not exist.', { noindex: true })
  return (
    <div className="vf-empty vf-narrow">
      <h1 className="vf-title-l">Page not found</h1>
      <p className="vf-small vf-muted">There is nothing at this address. The ward overview lists every bed.</p>
      <Link className="vf-btn vf-btn-primary" to="/">
        Go to the ward
      </Link>
    </div>
  )
}
