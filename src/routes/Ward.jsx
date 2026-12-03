import { SkeletonPanel } from '../components/Skeleton.jsx'
import { usePageMeta } from '../lib/usePageMeta.js'

export function Component() {
  usePageMeta('Ward overview', 'Every bed on the ward, worst alarm first, with bottle level, flow and heart rate.', { noindex: true })
  return (
    <>
      <div className="vf-pagehead">
        <h1>Ward</h1>
      </div>
      <SkeletonPanel label="Loading beds" />
    </>
  )
}
