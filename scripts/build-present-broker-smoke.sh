#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
cxx="${BROKER_CXX:-i686-w64-mingw32-g++-posix}"
mkdir -p build/broker-smoke
flags=(-std=c++17 -O2 -Wall -Wextra -Werror -Wno-misleading-indentation -Wno-cast-function-type -Ivendor -static)
"$cxx" "${flags[@]}" -shared -DBROKER_TEST_ID=1 tests/present_broker_fixture.cpp -Wl,--kill-at -o build/broker-smoke/fixture-visual.dll -luuid
"$cxx" "${flags[@]}" -shared -DBROKER_TEST_ID=2 tests/present_broker_fixture.cpp -Wl,--kill-at -o build/broker-smoke/fixture-dango.dll -luuid
"$cxx" "${flags[@]}" -shared -DBROKER_TEST_ID=3 tests/present_broker_fixture.cpp -Wl,--kill-at -o build/broker-smoke/fixture-third.dll -luuid
"$cxx" "${flags[@]}" tests/present_broker_smoke.cpp -o build/broker-smoke/present-broker-smoke.exe
