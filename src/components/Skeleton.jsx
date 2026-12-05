/** Loading placeholder. Parent sets aria-busy; this only draws bars. */
export function SkeletonBar({ width = '100%', height = 14 }) {
  return <span className="vf-skel" style={{ width, height }} />
}

/** A panel of skeleton rows, for lists and detail pages while data loads. */
export function SkeletonPanel({ label = 'Loading', rows = 3 }) {
  return (
    <div className="vf-panel vf-stack" aria-busy="true" aria-label={label} role="status">
      {Array.from({ length: rows }, (_, i) => (
        <div key={i} className="vf-stack">
          <SkeletonBar width="40%" height={20} />
          <SkeletonBar height={10} />
          <SkeletonBar width="70%" />
        </div>
      ))}
    </div>
  )
}
