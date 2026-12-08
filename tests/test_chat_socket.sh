#!/usr/bin/env bash
# Run the real Qt/Unix-socket check without connecting to a user's Jay session.
set -euo pipefail
if [[ $# != 1 ]]; then
    echo "Usage: $0 /path/to/compiled/jayd" >&2
    exit 2
fi
jayd=$(realpath "$1")
cd "$(dirname "$0")/.."
out=$(mktemp -d /tmp/jay-chat-e2e.XXXXXX)
trap 'echo "Test outputs: $out"' EXIT
build="${JAY_APP_BUILD_DIR:-build-debug}"
cmake -S . -B "$build"
cmake --build "$build" -j "${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
mapfile -d '' objects < <(find "$build/CMakeFiles/jay-app.dir" -name '*.o' ! -name main.cpp.o -print0)
# Qt's flags are space-separated; compiled object paths are passed as array entries.
# shellcheck disable=SC2046
c++ -fPIC -std=c++20 -Isrc/features/connection \
    $(pkg-config --cflags Qt6QuickControls2 Qt6Network Qt6Test) \
    tests/chat_socket_e2e.cpp "${objects[@]}" \
    $(pkg-config --libs Qt6QuickControls2 Qt6Network Qt6Test) -o "$out/check"
python3 tests/chat_socket_e2e.py "$jayd" "$out/check" "$out"
cat "$out/result.log"
