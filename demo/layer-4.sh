#!/usr/bin/env bash
# Layer 4 smoke test: INSERT, REPLACE and INCRBY, and transactions that apply
# completely or not at all.
#   demo/layer-4.sh [build dir]        default: build-tsan
#   PORT and TXNS can be set in the environment.
set -u
cd "$(dirname "$0")/.."

BUILD=${1:-build-tsan}
PORT=${PORT:-5199}
TXNS=${TXNS:-1000}                     # per client
LOG=$(mktemp -d)
RUN="env -u LD_PRELOAD setarch $(uname -m) -R"   # TSan needs ASLR off on newer kernels
failed=0
watcher=

fail(){ echo "FAIL: $*"; failed=1; }
pass(){ echo "ok:   $*"; }
joma(){ timeout 60 $RUN "$BUILD/joma" -p "$PORT" "$@"; }
# check <name> <expected replies, one per argument>: runs the commands on stdin
check(){
    local name=$1; shift
    if joma | sed 's/^a[0-9]* //' | diff - <(printf '%s\n' "$@") >"$LOG/diff"; then pass "$name"
    else fail "$name"; cat "$LOG/diff"; fi
}
# A connection that stays open: ask <fd> <command>, the reply without its tag is in $R
ask(){ printf 't %s\r\n' "$2" >&"$1"; IFS= read -t 10 -r R <&"$1"; R=${R%$'\r'}; R=${R#t }; }
# adder <name>: TXNS transactions of one INCRBY, each repeated until it commits
adder(){
    local done=0 tries=0
    exec 9<>"/dev/tcp/127.0.0.1/$PORT"
    while [ "$done" -lt "$TXNS" ] && [ "$tries" -lt $((TXNS * 50)) ]; do
        tries=$((tries + 1))
        ask 9 BEGIN; ask 9 'INCRBY sum 1'; ask 9 COMMIT
        [ "$R" = OK ] && done=$((done + 1))
    done
    echo "$done $((tries - done))" >"$LOG/$1"
}

cmake --build "$BUILD" --target jomad joma -j >/dev/null || { echo "build failed"; exit 1; }

$RUN "$BUILD/jomad" -p "$PORT" >/dev/null 2>"$LOG/jomad.err" &
server=$!
trap 'kill $watcher $server 2>/dev/null; wait 2>/dev/null' EXIT

for _ in $(seq 50); do
    (exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null && break
    sleep 0.1
done

# 1. The three commands on their own.
check "INSERT: only a missing key" OK 'NO exists' 'OK {1}' x <<'C'
INSERT i "x"
INSERT i "y"
GET i
C
check "REPLACE: only an existing key" 'NO not-found' OK OK 'OK {1}' y <<'C'
REPLACE r "x"
PUT r "x"
REPLACE r "y"
GET r
C
check "INCRBY: missing is 0, negative, not a number, overflow" \
      'OK 5' 'OK -2' OK 'NO not-integer' OK 'NO overflow' 'OK {19}' 9223372036854775807 <<'C'
INCRBY n 5
INCRBY n -7
PUT s "12x"
INCRBY s 1
PUT m "9223372036854775807"
INCRBY m 1
GET m
C
left=$(printf '%s\n' 'PUT d TTL 60000 "1"' 'INCRBY d 1' 'TTL d' | joma | sed -n 's/^a3 OK //p')
[[ $left =~ ^[0-9]+$ ]] && [ "$left" -gt 50000 ] && pass "INCRBY: keeps the deadline" \
                                                 || fail "INCRBY: TTL is '$left'"

# 2. The course's case: a delete, then a failed add. The watcher must hear nothing.
printf '%s\n' 'PUT tx:a "1"' 'PUT tx:b "2"' | joma >/dev/null
$RUN "$BUILD/joma" -p "$PORT" watch 'tx:*' >"$LOG/watch.out" 2>"$LOG/watch.err" &
watcher=$!
for _ in $(seq 50); do grep -q '^a1 OK' "$LOG/watch.out" && break; sleep 0.1; done
check "DEL then a failed INSERT: rolled back" \
      OK OK 'NO exists' 'NO failed' 'OK {1}' 1 'OK {1}' 2 <<'C'
BEGIN
DEL tx:a
INSERT tx:b "9"
COMMIT
GET tx:a
GET tx:b
C
check "the same with a free key: both applied" OK OK OK OK 'NO not-found' 'OK {1}' 9 <<'C'
BEGIN
DEL tx:a
INSERT tx:c "9"
COMMIT
GET tx:a
GET tx:c
C
for _ in $(seq 50); do grep -q 'put tx:c' "$LOG/watch.out" && break; sleep 0.1; done
if tail -n +2 "$LOG/watch.out" | diff - <(printf '* EVENT %s\n' 'del tx:a' 'put tx:c') >"$LOG/diff"; then
    pass "events: none for the failed transaction, two for the committed one"
else
    fail "events"; cat "$LOG/diff"
fi

# 3. Two transactions read the same counter: the first COMMIT wins.
exec 5<>"/dev/tcp/127.0.0.1/$PORT" 6<>"/dev/tcp/127.0.0.1/$PORT"
ask 5 BEGIN; ask 6 BEGIN
ask 5 'INCRBY c 1'; ask 6 'INCRBY c 1'
ask 5 COMMIT; first=$R
ask 6 COMMIT; second=$R
ask 5 'INCRBY c 0'
[ "$first/$second/$R" = "OK/NO conflict/OK 1" ] && pass "conflict: the second COMMIT is refused" \
                                               || fail "conflict: $first / $second / $R"
exec 5>&- 6>&-

# 4. No lost updates: two clients with transactions, one with plain INCRBYs, at once.
adder A & a=$!
adder B & b=$!
for _ in $(seq "$TXNS"); do echo 'INCRBY sum 1'; done | joma >/dev/null & c=$!
wait "$a" "$b" "$c"
sum=$(joma INCRBY sum 0 | sed 's/.*OK //')
read -r _ ca <"$LOG/A"; read -r _ cb <"$LOG/B"
[ "$sum" = $((3 * TXNS)) ] && pass "3 x $TXNS increments = $sum ($((ca + cb)) conflicts retried)" \
                           || fail "sum is $sum, not $((3 * TXNS))"

kill "$watcher" "$server" 2>/dev/null; wait 2>/dev/null
trap - EXIT
if grep -qE "Sanitizer|runtime error" "$LOG/jomad.err" "$LOG/watch.err"; then
    fail "sanitizer report in $LOG"
else
    pass "sanitizer quiet"
fi

[ "$failed" = 0 ] && echo "PASS" || echo "FAILED (logs in $LOG)"
exit "$failed"
