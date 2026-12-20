#!/usr/bin/env bash
# Layer 1 smoke test: three clients doing PUT/GET in parallel while
# a few hundred idle connections stay open, against the TSan build.
#   demo/layer-1.sh [build dir]        default: build-tsan
#   PORT, IDLE and ROUNDS can be set in the environment.
set -u
cd "$(dirname "$0")/.."

BUILD=${1:-build-tsan}
PORT=${PORT:-5199}
IDLE=${IDLE:-300}
ROUNDS=${ROUNDS:-200}
LOG=$(mktemp -d)
RUN="setarch $(uname -m) -R"           # TSan needs ASLR off on newer kernels
failed=0

fail(){ echo "FAIL: $*"; failed=1; }
pass(){ echo "ok:   $*"; }

cmake --build "$BUILD" --target jomad joma -j >/dev/null || { echo "build failed"; exit 1; }

$RUN "$BUILD/jomad" -p "$PORT" 2>"$LOG/jomad.err" &
server=$!
trap 'kill $server 2>/dev/null; wait $server 2>/dev/null' EXIT

for _ in $(seq 50); do
    (exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null && break
    sleep 0.1
done

for _ in $(seq "$IDLE"); do
    exec {fd}<>"/dev/tcp/127.0.0.1/$PORT" || { fail "could not open idle connection"; break; }
done
pass "$IDLE idle connections open"

client(){
    for j in $(seq "$ROUNDS"); do
        echo "PUT c$1 \"v$j\""
        echo "GET c$1"
    done | timeout 60 $RUN "$BUILD/joma" -p "$PORT" >"$LOG/client-$1.out"
}

pids=()
for c in 1 2 3; do client "$c" & pids+=($!); done
for c in 1 2 3; do
    wait "${pids[$((c - 1))]}" || fail "client $c exited with $? (124 = timed out)"
done

for c in 1 2 3; do
    if grep -x 'v[0-9]*' "$LOG/client-$c.out" | diff -q - <(seq -f 'v%g' "$ROUNDS") >/dev/null; then
        pass "client $c: every GET saw the PUT just before it ($ROUNDS rounds)"
    else
        fail "client $c: GET values out of order, see $LOG/client-$c.out"
    fi
done

if $RUN "$BUILD/joma" -p "$PORT" GET c1 >/dev/null; then
    pass "server still answers with $IDLE idle connections open"
else
    fail "server stopped answering"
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
