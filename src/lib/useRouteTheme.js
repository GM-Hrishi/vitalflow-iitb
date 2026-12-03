import { useEffect } from 'react'

/** VitalFlow is light only. Kept as a hook so the call site stays stable. */
export function useRouteTheme() {
  useEffect(() => {
    document.documentElement.dataset.theme = 'light'
  }, [])
}
