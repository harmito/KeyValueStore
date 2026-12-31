#!/usr/bin/env bash
# Layer 3 smoke test: a watcher is told about every put, delete and expiry that
# matches its pattern, in order, and about nothing else.
#   demo/layer-3.sh [build dir]        default: build-tsan
#   PORT and KEYS can be set in the environment.
set -u
cd "$(dirname "$0")/.."

BUILD=${1:-build-tsan}
PORT=${PORT:-5198}
KEYS=${KEYS:-500}                      # per writer
LOG=$(mktemp -d)
RUN="setarch $(uname -m) -R"           # TSan needs ASLR off on newer kernels
failed=0
watcher=

fail(){ echo "FAIL: $*"; failed=1; }
pass(){ echo "ok:   $*"; }
joma(){ timeout 60 $RUN "$BUILD/joma" -p "$PORT" "$@"; }
# wait_for <line> <file>: up to 10 s for that exact line to appear
wait_for(){
    for _ in $(seq 100); do grep -qxF -- "$1" "$2" && return 0; sleep 0.1; done
    return 1
}
# writer <name>: PUT then DEL, KEYS times
writer(){ for i in $(seq "$KEYS"); do echo "PUT user:$1$i \"v\""; echo "DEL user:$1$i"; done | joma; }
expected(){ for i in $(seq "$KEYS"); do echo "* EVENT put user:$1$i"; echo "* EVENT del user:$1$i"; done; }

cmake --build "$BUILD" --target jomad joma -j >/dev/null || { echo "build failed"; exit 1; }

$RUN "$BUILD/jomad" -p "$PORT" >/dev/null 2>"$LOG/jomad.err" &
server=$!
trap 'kill $watcher $server 2>/dev/null; wait 2>/dev/null' EXIT

for _ in $(seq 50); do
    (exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null && break
    sleep 0.1
done

$RUN "$BUILD/joma" -p "$PORT" watch 'user:*' >"$LOG/watch.out" 2>"$LOG/watch.err" &
watcher=$!
for _ in $(seq 50); do grep -q '^a1 OK' "$LOG/watch.out" && break; sleep 0.1; done
grep -q '^a1 OK' "$LOG/watch.out" && pass "joma watch: subscribed" || fail "joma watch: no OK"

# 1. Two clients write at once; each one's events arrive complete and in order.
writer a >"$LOG/a.out" & wa=$!
writer b >"$LOG/b.out" & wb=$!
wait "$wa" "$wb"
wait_for "* EVENT del user:a$KEYS" "$LOG/watch.out"
wait_for "* EVENT del user:b$KEYS" "$LOG/watch.out"
for w in a b; do
    if grep " user:$w" "$LOG/watch.out" | diff - <(expected $w) >"$LOG/$w.diff"; then
        pass "writer $w: $((2 * KEYS)) events, in order"
    else
        fail "writer $w: events missing or out of order, see $LOG/$w.diff"
    fi
done

# 2. A key expires and no client asks for it.
joma PUT user:ttl TTL 300 '"x"' >/dev/null
wait_for "* EVENT expire user:ttl" "$LOG/watch.out" && pass "expiry: event arrived by itself" \
                                                   || fail "expiry: no event"

# 3. Things a watcher of user:* must not hear about. user:end marks the end.
printf '%s\n' 'PUT car:1 "x"' 'PUT user:t "x"' 'TOUCH user:t 60000' 'GET user:t' \
              'DEL user:none' 'PUT user:end "x"' | joma >/dev/null
wait_for "* EVENT put user:end" "$LOG/watch.out" || fail "no event for user:end"
if sed -n '/ expire user:ttl$/,$p' "$LOG/watch.out" | tail -n +2 \
        | diff -q - <(printf '* EVENT put user:%s\n' t end) >/dev/null; then
    pass "no event for car:1, TOUCH, GET or a failed DEL"
else
    fail "unexpected events at the end of $LOG/watch.out"
fi

# 4. Two patterns match dup:1: one event. After both UNWATCHes: none.
printf '%s\n' 'WATCH dup:*' 'WATCH *:1' 'PUT dup:1 "x"' 'UNWATCH dup:*' 'PUT dup:1 "x"' \
              'UNWATCH *:1' 'UNWATCH *:1' 'PUT dup:1 "x"' 'PING' | joma >"$LOG/dup.out"
if cut -d' ' -f1-4 "$LOG/dup.out" | sed 's/^\(a[12] OK\).*/\1/' | diff - <(printf '%s\n' \
        'a1 OK' 'a2 OK' '* EVENT put dup:1' 'a3 OK' 'a4 OK' '* EVENT put dup:1' 'a5 OK' \
        'a6 OK' 'a7 NO not-watching' 'a8 OK' 'a9 OK PONG') >"$LOG/dup.diff"; then
    pass "overlapping patterns: one event each time; UNWATCH stops them"
else
    fail "overlapping patterns or UNWATCH, see $LOG/dup.diff"
fi

# 5. The watcher dies. The next client may get its descriptor, but not its events.
kill -9 "$watcher"; wait "$watcher" 2>/dev/null
watcher=
sleep 0.3
printf '%s\n' 'PUT user:late "x"' 'PING' | joma >"$LOG/late.out"
if diff -q "$LOG/late.out" <(printf '%s\n' 'a1 OK' 'a2 OK PONG') >/dev/null; then
    pass "watcher killed: the server goes on, the next client inherits nothing"
else
    fail "after the watcher died, see $LOG/late.out"
fi

kill "$server" 2>/dev/null; wait "$server" 2>/dev/null
trap - EXIT
if grep -q "ThreadSanitizer" "$LOG/jomad.err" "$LOG/watch.err"; then
    fail "ThreadSanitizer report in $LOG"
else
    pass "ThreadSanitizer quiet"
fi

[ "$failed" = 0 ] && echo "PASS" || echo "FAILED (logs in $LOG)"
exit "$failed"
