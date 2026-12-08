# REVIEW_SLICE2-3 — adversarial review of realm slices 2+3 (2026-10-15)

Scope: commits `9cd94b91` (slice 2: char surface + ticket reality) and
`20ad1f2c` (slice 3: dataProfile pins + membership heartbeat + D2Net join
design) — `tools/realm/{d2s_meta,tickets,wire,dataprofile,hosting,
membership,d2net_join,loopback,messages,session}.py` + `tests/realm/`,
checked against this tree's pinned facts: `runtime/include/d2r/d2s.h` +
`runtime/src/d2s.c` (the .d2s oracle), `runtime/src/excel_compile.c`
`k_schemas[]`, `docs/research/formats.md` §8, `docs/fleet/
PROVENANCE_114D.md`, and the adoption pins in SLICE2.md/SLICE3.md.

Verdict: **three proven defects fixed with tests this review**
(commits `ec99cf9f`, `6deb54a4`); everything else attacked and held, with
documentation findings recorded unfixed (owner-level, no runtime reach).
Two further hardening fixes (`ce7244f5` name-leg, `bf4d8b4f` cross-game
presence) landed from the same findings in a parallel review during this
window and are reflected in the table. The 1.14b-meets-1.14d
refuse-by-default policy refuses the mixed case at the hash leg with the
identity legs as belt and braces; the upgrade path is consistent with
PROVENANCE_114D except for one missing caveat (finding 5).

**Merge note (13:41).** The parallel review's probes independently proved
findings 1-3 and added what this review had missed; both lanes wrote a
REVIEW_SLICE2-3.md in the same window and the parallel writer's commit
`9868537e` briefly overwrote THIS document (written first at `12592ebe`/
`951719f2`). The file below is the `951719f2` text restored byte-exact and
extended with the parallel review's unique findings — **13 (host-restart
seq freeze), 14 (the slice ledgers' skip double-count), 15 (hosting
deliver's raw next()), 16 (welcome_ctx publish order)** — plus the
suite-convention correction in §Suite. No finding of either review was
dropped; numbering 1-12 is unchanged (the fix commits' messages cite it).

## Findings

| # | Severity | File | Fix? | Why |
|---|---|---|---|---|
| 1 | MEDIUM | `tools/realm/membership.py` | **FIXED** (`ec99cf9f`) | `MembershipBoard.apply` diffed (account, char) PAIRS while presence is ACCOUNT-keyed. A same-account char-swap rejoin ("pal" -> "sor" in one full-state report — the reporter's own documented reconnect path) appeared in BOTH pair-diff legs: the apply set the InGame bit then cleared it in the same breath, and **no heartbeat healed it** — the truth stops changing, so every later report diffs clean; the bit stayed wrong until a leave+join cycle. Broke the module's "full-state, self-healing" claim exactly where slice 3 moved the §1.7.3 bit to the host's word. Proven by probe; diff legs are account-level now; regression test in `membership_test.BoardTests`. |
| 2 | MEDIUM (LOW reach) | `tools/realm/loopback.py` | **FIXED** (`6deb54a4`) | The co-located `open_game_socket` welcome-cls lookup scanned ALL accounts (`for acct in self.chars.values()`), but `createChar`'s uniqueness check is per-account — two accounts may each hold "hero". Account b's ticket then got its `cls` vouched from account **a**'s blob (probe: b's ama blob welcomed as `pal`). The hosted lane scopes correctly (`hosting.py` deliver reads `realm.chars[grant.account]`); the two paths disagreed. Fixed: scoped to `grant.account` + test. |
| 3 | LOW | `tools/realm/loopback.py` | **FIXED** (`6deb54a4`) | Char deleted between mint and presentation: the same lookup raised a raw `StopIteration` (an uncaught ValueError) out of the join boundary AND left `game_open` set. Now refuses `TicketRefused("unknown")` — the same posture as the missing-game refusal two lines above — and closes the socket unopened. Proven by probe; test asserts reason + `game_open` False. |
| 4 | MEDIUM (docs) | `tools/realm/d2s_meta.py` | no (owner) | The `created @0x30 / saved @0x34` pin **contradicts the module's named oracle**: `d2s.h`/`d2s.c` pin ONE `timestamp` @0x30 ("time() at last save", read at d2s.c:1026) and `unknown_34[4]` @0x34 — an explicitly OPAQUE field "preserved verbatim on round trip"; `formats.md` §8 pins only "time u32 @0x30". d2s_meta (inheriting `run_postmortem.py`'s `OFF_CREATED/OFF_SAVED` reading) labels 0x30 as first-creation and 0x34 as last-save. No wire reach today (`envelope()` excludes both fields; nothing consumes them), but d2s_meta is the designated "one home" for these offsets — the mislabel would propagate to run_postmortem/wp_check adoption. Not fixed here: renaming dataclass fields is an adoption-level API decision that should follow a §9-Q7-style verification against REAL fleet saves (the oracle disclaims 0x34; community format docs read both as time_t — the tree must pick with evidence). Recorded; owner to reconcile. |
| 5 | MEDIUM (docs) | `tools/realm/dataprofile.py`, SLICE3.md | no (owner) | The dataProfile story cites "PROVENANCE_114D's manifests" as the `mpq` identity source without that doc's central caveat: the 1.14d `patch_d2.mpq` was a **local rebuild whose live layer was proven corrupt** (armor.txt/weapons.txt malformed — stale-reader extraction; 138 members byte-identical 1.14b; 1,085 unproven), then re-extracted clean (G1 closed, `7eaa18f9`). Consequence: `mpq="lod-114d"/version="1.14d"` is an identity LABEL, not a bytes guarantee — a corrupt-generation corpus and a fixed one both honestly declare the same profile yet hash differently. The GATE still refuses correctly in every such case (hash leg — see finding 8), so this is a diagnosability gap, not an admission hole: `gate_refusal`'s advice ("recompile against the realm's MPQ set") can point an operator TOWARD a corrupt realm corpus, and the profile story nowhere says a same-set hash mismatch is exactly what corrupt-vs-fixed looks like (resolution: same PROVENANCE generation, i.e. the G1 pipeline — not merely the same set name). Recommend one provenance paragraph in the profile docstring/SLICE doc at owner level. |
| 6 | LOW | `tools/realm/hosting.py` | no (design) | The §5.2 ordering guarantee is ONE-SIDED: P1 delivers the grant on the lane before the gameTicket reply (same thread, holds), but on P2 the lane ingress (`read_lane` thread) and the game-socket accept (`_serve` thread) are independent sockets with no cross-socket order — a presentation CAN in principle reach `validator.validate` before `read_lane` publishes the grant, refusing a legitimate client `unknown`. Unreachable in the shipped wiring (`host.start()` runs only after the walk completes, long after the lane frame landed) and the failure direction is refuse-closed (an early presentation is "indistinguishable from a forgery", as SLICE2.md says). No fix at harness scale; the real gate (D2NET_JOIN.md §4/§7) should carry the presentation only after the lane handoff or ack the delivery — worth adding to §7's owed list. |
| 7 | NOTE | `tools/realm/tickets.py` | no | `TicketValidator.validate` single-use is check-then-act (`token in self._used` then `add`) — not atomic. Unreachable today: every caller is single-threaded (`GameHost._serve` handles connections sequentially in its accept thread; the loopback boundary is single-threaded; `read_lane` only `publish`es, and dict get/set under the GIL is safe). Becomes real the moment a future slice serves game sockets concurrently — wrap in a lock then. |
| 8 | PASS | `tools/realm/dataprofile.py` | no | Refuse-by-default DOES refuse the 1.14b-meets-1.14d mixed case, at every layer: different corpus -> different .bin bytes -> `hash` leg (the admission decision proper); a coincidental hash tie still fails `policy`/`mpq`/`version` legs in order; an OLD client omitting mpq/version fails the `mpq` leg (`mismatch_leg` uses `.get()` — the realm refuses what it cannot read), and the envelope schema additionally requires all five keys client-side. `k_schemas[]` parity verified line-by-line against `excel_compile.c:1819`: 36 entries, alphabetical with misc/weapons appended — `CANONICAL_TABLES` matches exactly (order IS the pinned byte stream). `REAL_CORPUS_CANDIDATES` match `excel_compile_test.c`'s `OUT_DIR`/`BINS_DIR` (one wording nit: the code comment says "BINS_DIR then OUT_DIR" but the tuple probes acceptance-run/OUT_DIR first — SLICE3.md matches the tuple). |
| 9 | PASS (name legs hardened mid-review) | `tools/realm/d2s_meta.py` | no | Decode attacked per the brief: truncated blobs refused at every size (0/4/19/36/764 B); a v89 (1.00-era) save refused at the version leg exactly as `d2r_d2s_verify`'s `D2R_D2S_ERR_VERSION`; corruption refused via the whole-blob checksum walk, with `verify_checksum=False` surfacing `checksum_ok`. **Checksum proven byte-exact against the C oracle**: `d2r_d2s_checksum` compiled verbatim from `d2s.c`, 300 randomized blobs (incl. junk in the 0x0C..0x0F window and header-shaped cases) — 300/300 identical. Offsets/bits verified against d2s.h: name 16 B @0x14, status @0x24 (bit2 HC 0x04, bit3 died 0x08, bit5 expansion 0x20), class @0x28, level @0x2B. The NAME field: this review's probes of the slice-2 code found the hostile shapes (all-NUL field, 16-byte unterminated name, 8-bit bytes silently replaced to U+FFFD so two distinct blobs collide on one derived name) passed through to the chars element; `ce7244f5` — landed during this review window, from the same findings — made the name a refusal leg (1..15 ASCII, `d2s.h D2R_D2S_MAX_NAME` + the write side's own `synthetic_save` pin), so at HEAD those shapes refuse instead of parse. Note the adopted call: d2s.h's `NAME_LEN` comment says "not always terminated", but the game's 15-char cap means byte 16 stays NUL on any real save — refusing is the strict side and matches the writer. |
| 10 | PASS | `tools/realm/tickets.py` + `hosting.py` | no | The lane's threat posture is refuse-closed everywhere: double-mint yields two distinct 128-bit tokens, both delivered and both valid (correct — two joins); expiry is checked at the boundary (`now >= issued+ttl`, deterministic clock-tested); process death between mint and validate loses the RAM-only grant -> restart refuses `unknown` (no persistence claimed); reconnect re-mints fresh (consumed tokens refuse replay). Replay of an expired+used token reports `expired` (first-failure-wins: unknown -> expired -> replay -> wrong-game) — a defensible closed vocabulary, machine-readable throughout. The registry-count claim is proven cross-process: the mint writes zero and only the boundary's membership report makes `players` 1 (`registry_acks` in the twoprocess lane). |
| 11 | NOTE | `tools/realm/membership.py` | no | (a) `MembershipReporter(clock=...)` and `D2NetJoinGate(clock=...)` are accepted but never used (the validator owns time; the gate passes `now=None`) — misleading knobs; (b) `_emit_locked` invokes `send()` under the reporter lock: with today's non-blocking sinks (queue put / direct board call) fine, but a blocking sink (direct lane write) would freeze the boundary thread inside `join()`; (c) `from_wire` accepts duplicate accounts in one report (inflates `players`) — trusted server-private lane, the reporter cannot emit dupes; (d) cross-game presence: an account in g1+g2 had its bit cleared by g1's leave report with no g2 heartbeat re-setting it — recorded here as an out-of-scope note and **fixed mid-review** by `bf4d8b4f` (the clear is now gated on a re-check across every view; last membership leaving still clears), building on this review's account-level diff. |
| 12 | NOTE | `tools/realm/loopback.py` | no | Harness-scale leftovers, all in the co-located topology only: `close_game` reports the leave of ONE `_admitted` slot (a double admission leaves the second member InGame in the registry forever — the hosted `GameHost` reports per-connection leaves correctly); `welcome_ctx`/`_grants`/`_used` grow unbounded; inbound realm envelopes are indexed (`env["t"]`, `env["dataHash"]`) without schema validation, so a malformed client envelope crashes the pump (KeyError) instead of an error envelope — the `badMessage`-family codes are TODO-pinned (SLICE2), so this is the documented boundary, not a defect. |
| 13 | MEDIUM | `tools/realm/membership.py` | no (record) | **Host restart freezes the registry forever** (parallel review). `MembershipReporter._seq` is per-PROCESS: a gamehost that dies and is re-hosted restarts at seq 1 while the board's view holds a higher seq — EVERY report from the live new host is `stale`-rejected (probe: `applied=False`, `players` frozen at pre-crash values), no `membership-ack` is ever sent (the new host sees zero acks — a diagnosable symptom), and `stale()` reports the view but nothing acts. Not §9 Q3's eviction question: a LIVE host cannot update its own view, contradicting "full-state truth, self-healing" and "the registry count is the HOST's word". Fix needs an identity decision: an epoch/boot-id field in the report (schema is ours; the board re-baselines on epoch change) or a staleness-gated re-baseline (accept `seq <= view.seq` only when `view.seen` is older than `HEARTBEAT_STALE_S` — self-heals within stale+1 beat, but conflates partition with restart and can briefly apply a stale full-state after a >15 s partition). Both are adoption-level schema/rule changes — recommend the epoch; owner's call. |
| 14 | MEDIUM (docs) | `docs/realm/SLICE2.md`, `SLICE3.md`, both slice commit messages | no (report) | **Both slice ledgers double-count skipped tests** (parallel review; measured from isolated `git archive` checkouts of the committed trees): `9cd94b91` = **Ran 177, skipped 3** (174 passed + 3 skipped), not "177 passed + 3 skipped (180 total)"; `20ad1f2c` = **Ran 225, skipped 4** (221 + 4), not "225 passed + 4 skipped (229 total)". The per-suite rows ("dataprofile 17+1 skip") treated the `Ran N` total — which INCLUDES skips — as the passed count, inflating each skip-bearing suite by its skip and the headline total by exactly the skip count (4 / 3). The docs' own reproduction comments ("# 177+3 skip") are correct and contradict the headlines. Suite counts are this project's honesty instrument; both commit messages embed the inflated totals. Owner should correct the two docs and note the convention (`Ran N` = total). The §Suite table below uses the correct convention. |
| 15 | LOW | `tools/realm/hosting.py` | no (report) | `run_realm_process.deliver()` uses a raw `next()` over the account's chars — a vanished selected record between selectChar and createGame would raise StopIteration INSIDE `authority.mint` and kill P1's serve loop: the cross-process variant of finding 3's crash class (fixed at the game boundary by `6deb54a4`). Unreachable via the protocol as wired (deleteChar clears `conn.char` → createGame refuses `noChar` first; P1 serves ONE connection) — apply the same `next((…), None)` + refusal treatment when hosting grows a second connection or an admin path. |
| 16 | NOTE | `tools/realm/hosting.py` | no | `read_lane` publishes the grant into `validator._grants` BEFORE setting `welcome_ctx[token]` (different threads): a validate landing between the two statements would consume the grant then KeyError out of `_one_connection` — and KeyError is NOT in `_serve`'s except tuple, killing the accept loop. Unreachable today (finding 6's ordering analysis: the delivery precedes any presentation by a whole walk), and it is a narrower window than finding 6 — one-line hardening when touched: set `welcome_ctx` first. Distinct from finding 6, recorded so the future concurrent-serving slice picks up both. |

## Evidence

### The .d2s decode (finding 9, 4)

Probe results (reviewer-run): all refusals fire with `D2sMetaError` at the
documented legs; the checksum cross-check harness (C `d2r_d2s_checksum`
verbatim from `runtime/src/d2s.c:42` vs `d2s_meta.checksum`) agreed on
300/300 randomized inputs, including cases with non-zero junk in the
checksum window (both implementations zero it) and 765-byte header shapes.
The only decode-surface defect is finding 4's timestamp-field semantics —
a documentation contradiction with the oracle, not a decode error (the
u32 reads themselves are at the right offsets; the LABELS are the issue).

### The two-process ticket lane (findings 6, 7, 10)

Walkthrough of every attack in the brief: double-mint (distinct tokens,
both honored — correct), expiry mid-handshake (the TTL is a mint->validate
budget; consumption happens only at the boundary check), process death
between mint and validate (RAM-only grants, refuse-closed on restart),
reconnect reattach (fresh mint per join; replay refused). The one genuine
gap is finding 6's one-sided ordering — a lane-vs-game-socket ingress race
inside P2 that the shipped wiring makes unreachable but the design doc
should own explicitly.

### The dataHash policy (findings 5, 8)

The mixed case (1.14b client meets 1.14d realm) is refused — by the hash
leg on bytes, by the identity legs on names, by the mpq leg for an old
client that sends no profile identity. The upgrade path (operator
recompile named in the refusal) is consistent with PROVENANCE_114D's
verdicts in the admission direction, with the caveat of finding 5: the
named set's patch layer was corrupt-then-fixed, so set-name identity does
not certify bytes — the profile story should say so (and the refusal
message's advice is only as good as the realm's own corpus provenance).

### Membership clock/ordering (findings 1, 11)

Probes: same-account char-swap rejoin (the defect — bit cleared, never
healed), heartbeat-after-swap (no heal — motivated the fix), cross-game
leave (clears a bit another game set — out-of-scope note), duplicate
account rows in one wire report (accepted; trusted lane). Clock: the
board's injectable clock drives `seen`/`stale()` consistently
(strictly-greater 15 s threshold, per-game views); the reporter's clock
param is dead (note 11a). Seq ordering: `seq <= view["seq"]` rejected as
`stale`, gaps tolerated (full-state), per-game monotonic — sound.

### Suite (at HEAD, post-review — repository root)

Counts use unittest's own convention (`Ran N` = total, INCLUDING skips) —
the convention finding 14 shows the slice docs missed.

```
python3 -m unittest discover -s tests/realm -p "*_test.py"
  -> Ran 232, OK (skipped=4)   # = 228 passed + 4 skipped, 0 failures
     per-suite: d2net_join 14; d2s_meta 15; datahash 8; dataprofile 17+1s;
     framing 16+1s; loopback 35; membership 21; messages 40+1s; session 26;
     snapshot 19+1s; tickets 12; twoprocess 1; wire 8
     (slice-3 commit + both lanes' fixes: +3 tests from ec99cf9f/6deb54a4,
      +4 from ce7244f5/bf4d8b4f)
python3 tests/realm/twoprocess_test.py  -> OK
for m in datahash dataprofile d2s_meta tickets framing snapshot messages
         session loopback wire membership d2net_join   # tools self-checks
  -> 12/12 ok
python3 tools/repo_guard.py tree  -> clean
```

Committed-tree reproduction (finding 14's evidence; `git archive` of each
commit's `tools/realm` + `tests/realm` into a scratch dir, same command):
`9cd94b91` -> **Ran 177, skipped 3**; `20ad1f2c` -> **Ran 225, skipped 4**.

The four skips are the documented ones (framing carrier header §9 Q13,
snapshot +15 §9 Q1, realm welcome payload §1.7.1, real-corpus end-to-end
absent run-lane artifacts).

## Review commits

| Commit | Contents |
|---|---|
| `ec99cf9f` | Finding 1 fix: account-level presence diff + regression test |
| `6deb54a4` | Findings 2+3 fix: account-scoped cls vouch, clean deleted-char refusal + tests |
| `ce7244f5` | (parallel reviewer, same review window) the name field became a verify leg — see finding 9 |
| `bf4d8b4f` | (parallel reviewer) cross-game InGame-bit clear gated on every view — see finding 11d |
| `12592ebe` / `951719f2` | this document (findings 1-12, the probe evidence, the C-oracle checksum proof) |
| `9868537e` | the parallel writer's doc — briefly overwrote this file; restored + merged (see the merge note) |
| (merge commit) | findings 13-16 + the suite-convention correction folded in; text of `951719f2` preserved byte-exact |

(A parallel review worker landed `ce7244f5`/`bf4d8b4f` against these
findings while this document was being written; their commit messages
number them "finding 1/2" of their own table. The concurrent fleet
worker's `46e1d5c5`/`f78f1163` are unrelated to the realm slices.)
