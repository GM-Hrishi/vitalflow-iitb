/** One of the design system's stroke icons. Decorative: always pair with a word or an aria-label on the parent. */
export function Icon({ name, size }) {
  const sizeClass = size === 's' ? ' vf-i-s' : size === 'l' ? ' vf-i-l' : ''
  return <span className={`vf-i vf-i-${name}${sizeClass}`} aria-hidden="true" />
}
