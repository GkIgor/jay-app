# Feature boundaries

Use feature slices with MVVM at the presentation boundary. A QML view binds to a typed C++ presentation model and calls named actions. The model translates integration results into UI state. When a feature is mounted, the entry point owns its model and injects it into the root window.

| Directory | Responsibility |
| --- | --- |
| `src/app` | Startup, dependency wiring, and window composition |
| `src/features/connection` | Connection presentation state and its view |
| `src/infrastructure/ipc` | The local socket and its endpoint |
| `src/ui` | Shared visual tokens |

A feature owns its state. The shell composes views through explicit properties. Share infrastructure through named dependencies at composition time when multiple features need it.

## UI theme

The QML Theme singleton owns shared colors and spacing. The window maps the palette to Qt Quick Controls using the Basic style so desktop style selection does not change the app's palette. Feature components use the shared tokens for custom surfaces.
