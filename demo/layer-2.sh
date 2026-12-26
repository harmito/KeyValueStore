#!/usr/bin/env bash
# Layer 2 smoke test: keys expire on time without anyone asking, an overwrite
# or a TOUCH moves the deadline, and every change is reported once.
#   demo/layer-2.sh [build dir]        default: build-tsan
#   PORT and KEYS can be set in the environment.
set -u
cd "$(dirname "$0")/.."

BUILD=${1:-build-tsan}
PORT=${PORT:-5199}
KEYS=${KEYS:-10000}
LOG=$(mktemp -d)
RUN="setarch $(uname -m) -R"           # TSan needs ASLR off on newer kernels
failed=0

fail(){ echo "FAIL: $*"; failed=1; }
pass(){ echo "ok:   $*"; }
joma(){ timeout 60 $RUN "$BUILD/joma" -p "$PORT" "$@"; }
expired(){ grep -c "^updated expire $1" "$LOG/jomad.err"; }

cmake --build "$BUILD" --target jomad joma -j >/dev/null || { echo "build failed"; exit 1; }

$RUN "$BUILD/jomad" -p "$PORT" -v >/dev/null 2>"$LOG/jomad.err" &
server=$!
trap 'kill $server 2>/dev/null; wait $server 2>/dev/null' EXIT

for _ in $(seq 50); do
    (exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null && break
    sleep 0.1
done

# 1. A new PUT or a TOUCH replaces the old deadline.
printf '%s\n' 'PUT a TTL 100 "old"' 'PUT a TTL 60000 "new"' \
              'PUT b TTL 100 "kept"' 'TOUCH b NEVER' | joma >/dev/null
sleep 0.3
joma GET a | grep -qx new && pass "overwrite: a outlived its first TTL" || fail "overwrite: a is gone"
joma GET b | grep -qx kept && pass "TOUCH NEVER: b outlived its TTL" || fail "TOUCH NEVER: b is gone"

# 2. A short TTL wakes the ticker, although a's deadline is a minute away.
joma PUT c TTL 300 '"x"' >/dev/null
sleep 0.6
[ "$(expired 'c$')" = 1 ] && pass "c expired by itself" || fail "c did not expire by itself"

# 3. Many keys. The log is counted, not a SCAN: SCAN removes expired keys itself.
for i in $(seq "$KEYS"); do echo "PUT k$i TTL 1000 \"v\""; done | joma >"$LOG/puts.out"
stored=$(grep -c ' OK' "$LOG/puts.out")
[ "$stored" = "$KEYS" ] || fail "only $stored of $KEYS PUTs answered OK"
sleep 1.2
n=$(expired k)
[ "$n" = "$KEYS" ] && pass "$n of $KEYS keys expired within 1.2 s of the last PUT" \
                   || fail "$n of $KEYS keys expired"

# 4. The hook reports what changed, and nothing else.
printf '%s\n' 'PUT h "1"' 'TOUCH h 60000' 'GET h' 'DEL h' 'DEL h' 'TOUCH h 5' | joma >/dev/null
if grep ' h$' "$LOG/jomad.err" | diff -q - <(printf 'updated %s h\n' put touch del) >/dev/null; then
    pass "hook: put, touch and del reported once, failed commands not at all"
else
    fail "hook: wrong lines for h, see $LOG/jomad.err"
fi

kill "$server" 2>/dev/null; wait "$server" 2>/dev/null
trap - EXIT
if grep -q "ThreadSanitizer" "$LOG/jomad.err"; then
    fail "ThreadSanitizer report in $LOG/jomad.err"
else
    pass "ThreadSanitizer quiet"
fi

[ "$failed" = 0 ] && echo "PASS" || echo "FAILED (logs in $LOG)"
exit "$failed"
