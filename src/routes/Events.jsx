import { SkeletonPanel } from '../components/Skeleton.jsx'
import { usePageMeta } from '../lib/usePageMeta.js'

export function Component() {
  usePageMeta('Unusual flow events', 'Times when flow ran too fast, too slow, stopped or jumped, per bed.', { noindex: true })
  return (
    <>
      <div className="vf-pagehead">
        <h1>Events</h1>
      </div>
      <SkeletonPanel label="Loading events" rows={2} />
    </>
  )
}
