# Jay App repository guidelines

Read the [wiki index](wiki/index.md) and relevant architecture pages before changing behavior. Update the affected page alongside the change.

Keep each feature's QML view and presentation model together. Wire dependencies in the application entry point and keep the daemon transport out of QML. The frontend and Jay Core communicate through the documented UNIX socket contract.

Write source identifiers, diagnostics, interface copy, and documentation in English. Use comments for non-obvious constraints. Format changed C++ files with clang-format and build with CMake.
