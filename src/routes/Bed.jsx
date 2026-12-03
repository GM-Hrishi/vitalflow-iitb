import { Link, useParams } from 'react-router'

import { Icon } from '../components/Icon.jsx'
import { SkeletonPanel } from '../components/Skeleton.jsx'
import { usePageMeta } from '../lib/usePageMeta.js'

export function Component() {
  const { id } = useParams()
  usePageMeta('Bed detail', 'Live flow, bottle level, vitals, infusion timer and alarms for one bed.', { noindex: true })
  return (
    <>
      <Link className="vf-crumb" to="/">
        <Icon name="back" />
        Ward
      </Link>
      <div className="vf-pagehead">
        <h1>Bed {id}</h1>
      </div>
      <SkeletonPanel label="Loading bed" />
    </>
  )
}
