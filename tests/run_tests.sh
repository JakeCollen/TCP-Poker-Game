#!/usr/bin/env bash
#
# run_tests.sh -- build the server and run every test.
#
#   Unit tests (C):     test the game engine directly, no networking.
#   Network tests (Python 3): start a real server on a local port and
#                       connect to it over TCP exactly like `nc` does.
#
# Usage (from the project folder):   make test
#                               or:  bash tests/run_tests.sh
#
# Set PORT_BASE to use different ports if 9700-9703 are busy:
#   PORT_BASE=9800 make test

set -u
cd "$(dirname "$0")/.."

PORT_BASE=${PORT_BASE:-9700}
CC=${CC:-gcc}
CFLAGS="-std=c11 -Wall -Wextra -O2 -Iinclude"
ENGINE="src/game/deck.c src/game/hand_eval.c src/game/betting.c src/game/game.c"
BIN=build/tests
failed=0

mkdir -p "$BIN"

echo "== Building the server"
make -s || exit 1

echo
echo "== Unit tests (game engine)"
for t in test_hand_eval test_side_pots test_engine_sim; do
    $CC $CFLAGS -o "$BIN/$t" "tests/unit/$t.c" $ENGINE || { failed=1; continue; }
    "$BIN/$t" || failed=1
    echo
done

echo "test_hand_eval_bruteforce"
$CC $CFLAGS -o "$BIN/dump_hands" tests/unit/dump_hands.c $ENGINE &&
    "$BIN/dump_hands" 200000 7 | python3 tests/unit/reference_eval.py || failed=1

# Start a fresh server, run one network test against it, stop the server.
#   $1 = test file   $2 = port   $3.. = server arguments after the port
run_net_test() {
    local test=$1 port=$2
    shift 2
    ./build/server "$port" "$@" > "$BIN/server_$port.log" 2>&1 &
    local pid=$!
    sleep 0.5
    if ! kill -0 "$pid" 2>/dev/null; then
        echo "  FAIL  server did not start on port $port (see $BIN/server_$port.log)"
        failed=1
        return
    fi
    python3 "tests/net/$test" "$port" || failed=1
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    echo
}

echo
echo "== Network tests (players connect over TCP like nc)"
#            test file              port               turn  pause
run_net_test test_basic.py          $((PORT_BASE))     30    1
run_net_test test_full_hands.py     $((PORT_BASE + 1)) 30    1
run_net_test test_edge_cases.py     $((PORT_BASE + 2)) 30    0
run_net_test test_random_play.py    $((PORT_BASE + 3)) 1     1

if [ "$failed" -eq 0 ]; then
    echo "== ALL TESTS PASSED"
else
    echo "== SOME TESTS FAILED"
fi
exit "$failed"
