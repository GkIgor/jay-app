# Adding a feature

1. Define the interaction and identify the state that the view needs.
2. Add the view and its feature-specific model under `src/features/<name>`.
3. Expose UI state and actions through typed properties and methods. Put wire details in the IPC adapter.
4. Register the sources with CMake and inject the feature model where the application composes the view.
5. Walk the interaction from input through state update and check existing callers before changing a shared contract.
