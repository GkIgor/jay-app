# ADR 0001: Qt Quick and feature composition

Use Qt Quick for declarative layout, logical coordinates, animation, and translucent surfaces. Keep the initial desktop surface opaque so readability does not depend on the compositor. Validate native window transparency on each target platform before using it.

Use C++ presentation models with explicit ownership and dependencies. Group views and models by feature. Standard Qt build integration keeps the QML module and its C++ types discoverable from one manifest.
