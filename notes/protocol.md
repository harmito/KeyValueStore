# jomakv protocol (draft for report section 4)

`⏎` stands for the two bytes `\r\n`. C is the client (`joma`), S is the server (`jomad`).

## Shape

- **Request:** `<tag> <COMMAND> [arguments...] [{n}]⏎`. If the last word is `{n}`, exactly n raw bytes follow, then `⏎`.
- **Reply:** `<tag> OK|NO|BAD [...]⏎`, with the same tag as the request.
  - `OK`: it worked.
  - `NO`: the request was understood, but it failed.
  - `BAD`: the request could not be understood, and nothing happened.
- **Untagged line:** `* ...⏎`, sent by the server on its own (events, multi-line answers, goodbye).
- **A value in a reply** uses the same `{n}` form: `a3 OK {5}⏎hello⏎`.
- **Inside a literal nothing is special.** `hello world⏎` as a value is `{13}` followed by those 13 bytes.

## Decisions

| question | decision | why |
|---|---|---|
| Tags | 1 to 32 letters or digits, chosen by the client. `*` is never a tag | so a reply can never look like an untagged line |
| Longest line | 8 KB, longer is `BAD line-too-long` and the connection is closed | the server can't resynchronise inside a line it refused to read |
| Largest value | 1 MB in Layer 0, larger is `BAD value-too-large` and the connection is closed | keeps one request's memory bounded; the server can't tell where the next request starts |
| Case | command names are case-insensitive (`put` = `PUT`); keys and tags are case-sensitive | friendly to humans typing in `joma`, exact for data |
| Keys | 1 to 512 bytes of printable ASCII (`!` to `~`), no spaces, not starting with `{`, no `*` or `?` | a key must be one word, and must never be mistaken for a literal; `*` and `?` are the wildcards of SCAN and WATCH patterns, so a pattern never has to tell a wildcard from a key character |
| Where the TTL goes | optional `TTL <ms>` after the key, value always last: `PUT k TTL 500 {5}` | the literal is always the last word, so the parser never looks past it |
| Time unit | milliseconds, whole numbers | one unit everywhere, no fractions |
| Reason words after NO / BAD | one lowercase word with dashes (`not-found`) | programs can compare them; humans can read them |
| Multi-line answers | zero or more `* ...` lines, then the tagged `OK` that ends the answer | the client knows the answer is complete when it sees its tag |
| QUIT | the server replies `OK BYE`, then closes the connection | the client gets a confirmation before the close |
| The server closing on its own | `* BYE <reason>⏎`, then close (`shutdown`, `slow-consumer`, `line-too-long`) | the client learns why |

## Commands

| command | arguments | possible replies | example |
|---|---|---|---|
| PING | none | `OK PONG` | `a1 PING` → `a1 OK PONG` |
| QUIT | none | `OK BYE`, then the server closes | `a2 QUIT` → `a2 OK BYE` |
| PUT | `<key> [TTL <ms>] {n}` + value | `OK` | `a3 PUT user:7 TTL 60000 {3}⏎ana⏎` → `a3 OK` |
| GET | `<key>` | `OK {n}` + value; `NO not-found` (also for an expired key) | `a4 GET user:7` → `a4 OK {3}⏎ana⏎` |
| DEL | `<key>` | `OK`; `NO not-found` | `a5 DEL user:9` → `a5 NO not-found` |
| INSERT | `<key> [TTL <ms>] {n}` + value | `OK`; `NO exists` | `a6 INSERT user:7 {3}⏎ion⏎` → `a6 NO exists` |
| REPLACE | `<key> [TTL <ms>] {n}` + value | `OK`; `NO not-found` | `a7 REPLACE user:7 {3}⏎ion⏎` → `a7 OK` |
| INCRBY | `<key> <amount>` (a signed 64-bit integer) | `OK <new value>`; `NO not-integer`; `NO overflow`. A missing key counts as 0 | `a8 INCRBY visits 5` → `a8 OK 5` |
| TOUCH | `<key> <ms>` or `<key> NEVER` | `OK`; `NO not-found` | `a9 TOUCH user:7 NEVER` → `a9 OK` |
| TTL | `<key>` | `OK <ms left>`; `OK NEVER`; `NO not-found` | `b1 TTL user:7` → `b1 OK 59874` |
| SCAN | `<pattern> [LIMIT <count>]` (`*` and `?` wildcards) | `* KEY <key>` per match, then `OK <count>` | `b2 SCAN user:*` → `* KEY user:7`, `b2 OK 1` |
| BEGIN | none | `OK`; `NO in-transaction` | `b3 BEGIN` → `b3 OK` |
| COMMIT | none | `OK`; `NO conflict`; `NO failed`; `NO no-transaction` | `b4 COMMIT` → `b4 NO conflict` |
| ABORT | none | `OK`; `NO no-transaction` | `b5 ABORT` → `b5 OK` |
| WATCH | `<pattern>` | `OK`, then `* EVENT ...` lines at any time | `b6 WATCH user:*` → `b6 OK` |
| UNWATCH | `<pattern>` | `OK`; `NO not-watching` | `b7 UNWATCH user:*` → `b7 OK` |
| STATS | none | `* STAT <name> <value>` per counter, then `OK` | `b8 STATS` → `* STAT keys 2`, `* STAT connections 1`, `b8 OK` |
| ROOT | none | `OK <hash in hex>` | `b9 ROOT` → `b9 OK 3fa1c2…` |

### Inside a transaction

- **After `BEGIN`, writes go to a private copy.** Every command still answers at once, and reads see the transaction's own writes.
- **A write that answers `NO` dooms the transaction.** `COMMIT` then answers `NO failed` and applies nothing.
- **`COMMIT` answers `NO conflict`** when another client changed a key the transaction relied on. Nothing is applied.
- **Events are sent only after a successful `COMMIT`.**

```
C: c1 BEGIN⏎               S: c1 OK⏎
C: c2 DEL a⏎               S: c2 OK⏎
C: c3 INSERT b {1}⏎x⏎      S: c3 NO exists⏎
C: c4 COMMIT⏎              S: c4 NO failed⏎        (a is still there)
```

### Events (after WATCH)

| line | sent when |
|---|---|
| `* EVENT put <key>` | a matching key was written (PUT, INSERT, REPLACE, INCRBY, or a commit) |
| `* EVENT del <key>` | a matching key was deleted |
| `* EVENT expire <key>` | a matching key expired |

### Server to server

Only peers send these, after `HELLO`. A client that sends them gets `NO not-a-peer`.

| command | arguments | possible replies | example |
|---|---|---|---|
| HELLO | `<node-id>` | `OK <own node-id>`; `NO bad-node` | `p1 HELLO n2` → `p1 OK n1` |
| APPLY | `<key> <version> PUT [TTL <ms>] {n}` + value, or `<key> <version> DEL` | `OK` (kept only if the version is newer) | `p2 APPLY user:7 1733400000123.4.n2 DEL` → `p2 OK` |
| TREE | `<node position>` | `OK <child hashes, space-separated>` | `p3 TREE 0` → `p3 OK 9c1e… 77ab…` |
| PULL | `<leaf position>` | `* ENTRY <key> <version> {n}` + value, or `* ENTRY <key> <version> DEL`, per entry, then `OK <count>` | `p4 PULL 13` → `* ENTRY user:7 …`, `p4 OK 1` |

A version is `<physical ms>.<logical counter>.<node-id>` (a hybrid logical clock). The newer version wins; on a tie, the larger node id wins.

## Errors every command can get

| reply | when |
|---|---|
| `BAD unknown-command` | the command name isn't in the tables above |
| `BAD wrong-arguments` | too few or too many arguments, or an argument of the wrong kind (a non-number where a number is needed) |
| `BAD bad-key` | the key breaks the key rules |
| `BAD bad-tag` | the tag breaks the tag rules (the reply then uses `*` instead of the tag) |
| `BAD line-too-long` | the line is over 8 KB; the tag is unknown, so the reply is `* BAD line-too-long`, then `* BYE line-too-long`, and the server closes the connection |
| `BAD value-too-large` | `{n}` is over the limit; the server then closes the connection |
| `BAD bad-literal` | the n bytes of a literal are not followed by `⏎`; the server then closes the connection, since it no longer knows where requests start |
| `NO not-a-peer` | a server-to-server command from a client that didn't send `HELLO` |

## Layer 0 (Homework 1)

The server stores nothing yet. Every request that parses gets `<tag> OK recognised <COMMAND> <what was parsed>`, and everything else gets the `BAD` (or `NO not-a-peer`) replies above. `QUIT` is the exception: it already does what it says, `OK BYE`, then close.

```
C: a2 PUT greeting {11}⏎hello world⏎
S: a2 OK recognised PUT key=greeting bytes=11⏎
C: a5 FLY away⏎
S: a5 BAD unknown-command⏎
```

What "what was parsed" holds, per command (code: `src/proto/Recognizer.h`):

| command | confirmation |
|---|---|
| PING, BEGIN, COMMIT, ABORT, STATS, ROOT | `OK recognised PING` (nothing after the name) |
| GET, DEL, TTL | `key=<key>` |
| PUT, INSERT, REPLACE | `key=<key> [ttl=<ms>] bytes=<n>` |
| INCRBY | `key=<key> amount=<amount>` |
| TOUCH | `key=<key> ms=<ms>` or `ms=NEVER` |
| SCAN | `pattern=<pattern> [limit=<count>]` |
| WATCH, UNWATCH | `pattern=<pattern>` |
| HELLO | `node=<node-id>` |
| APPLY | `key=<key> version=<version> op=PUT [ttl=<ms>] bytes=<n>` or `op=DEL` |
| TREE, PULL | `position=<n>` |

Details the parser settles:

- Words are separated by one or more spaces; blank lines are ignored.
- `TTL`, `LIMIT` and `NEVER` are case-insensitive, like command names, and are echoed in capitals.
- Numbers (`ms`, `count`, positions) are 1 to 18 digits, so they fit in 64 bits; `INCRBY`'s amount is a signed 64-bit integer; `LIMIT 0` is `wrong-arguments`.
- A `{n}` with more than 7 digits is `value-too-large` without being converted, so `{4294967295}` can't overflow or reserve memory.
- A literal sent to a command that takes no value is `wrong-arguments` (its bytes are still read, so the stream stays in step).
