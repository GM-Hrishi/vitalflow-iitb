import { createBrowserRouter } from 'react-router'
import { RouterProvider } from 'react-router/dom'

import { AppChrome } from './components/AppChrome.jsx'
import { TelemetryProvider } from './lib/telemetry.jsx'
import { ErrorPage } from './routes/ErrorPage.jsx'

/** Each route is its own chunk. `lazy` expects the module's `Component` export. */
const router = createBrowserRouter([
  {
    path: '/',
    element: <AppChrome />,
    errorElement: <ErrorPage />,
    children: [
      { index: true, lazy: () => import('./routes/Ward.jsx') },
      { path: 'bed/:id', lazy: () => import('./routes/Bed.jsx') },
      { path: 'events', lazy: () => import('./routes/Events.jsx') },
      { path: 'settings', lazy: () => import('./routes/Settings.jsx') },
      { path: '*', lazy: () => import('./routes/NotFound.jsx') },
    ],
  },
])

export default function App() {
  return (
    <TelemetryProvider>
      <RouterProvider router={router} />
    </TelemetryProvider>
  )
}
