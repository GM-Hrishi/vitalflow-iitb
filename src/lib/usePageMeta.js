import { useEffect } from 'react'

function setMeta(selector, attribute, value) {
  document.querySelector(selector)?.setAttribute(attribute, value)
}

/**
 * Unique title and description per page, also fed to the social preview tags.
 * Pages with patient-related content pass noindex.
 *
 * @param {string} title  Without the product name.
 * @param {string} description
 * @param {{ noindex?: boolean }} [options]
 */
export function usePageMeta(title, description, { noindex = false } = {}) {
  useEffect(() => {
    const full = `${title} | VitalFlow`
    document.title = full
    setMeta('meta[name="description"]', 'content', description)
    setMeta('meta[property="og:title"]', 'content', full)
    setMeta('meta[property="og:description"]', 'content', description)
    setMeta('meta[name="robots"]', 'content', noindex ? 'noindex, nofollow' : 'index, follow')
  }, [title, description, noindex])
}
