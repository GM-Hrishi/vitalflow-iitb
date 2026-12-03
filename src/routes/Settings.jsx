import { SkeletonPanel } from '../components/Skeleton.jsx'
import { usePageMeta } from '../lib/usePageMeta.js'

export function Component() {
  usePageMeta('Bed settings', 'Prescribed rate, alarm limits, vitals and blood pressure estimate switches for one bed.', { noindex: true })
  return (
    <>
      <div className="vf-pagehead">
        <h1>Settings</h1>
      </div>
      <SkeletonPanel label="Loading settings" rows={2} />
    </>
  )
}
