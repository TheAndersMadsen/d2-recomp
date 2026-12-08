# REVIEW_SLICE1 — adversarial review of realm slice 1 (2026-10-15)

Scope: commits `e9393ca0` (skeleton + datahash), `281f3a30` (framing
carrier), `a73f5f8a` (0x53 snapshot codec) — `tools/realm/` +
`tests/realm/` — checked against the pinned layouts in
`docs/fleet/REALM_PROTOCOL_ADOPTION.md` §4/§6 and their clean-room source
`docs/fleet/RESEARCH_BROWSER_D2_BUNDLES.md` §1.4/§1.7/§1.7.4. Plus:
`tools/fleet/lane_run.sh` build-copy parity + single-writer/fifo deadlock
review, and the repo's fast aggregate gates.

Verdict: **no proven defects; zero code changes.** Every pinned byte, the
hash construction, the carrier guards, and both deadlock paths were
attacked and held. Findings below; two LOW informational items and two
NOTEs are recorded unfixed with reasons.

## Findings

| # | Severity | File | Fix? | Why |
|---|---|---|---|---|
| 1 | PASS | `tools/realm/snapshot.py` | no | Byte layout verified field-by-field against BUNDLES §1.7.4 (see table below): 7 + 16N, `<IHHBBHBBBB` record = exactly the pinned offsets/order, LE throughout, 23-name mode enum verbatim (index = wire value), dir 0..63, animRate<<2 range-guarded at 0..63 pre-shift, hp 0..255. Strict decoder rejects bad magic, truncated header, count/size mismatch both directions (incl. u16 count inflation). Max-valued record (all-0xFF + reserved 0xAA) decodes and re-encodes **byte-identical** — no normalization loss. |
| 2 | PASS | `tools/realm/datahash.py` | no | FNV-1a-32 with the public constants (basis 2166136261 = 0x811C9DC5, prime 16777619): matches published vectors (`b""`, `"a"`, `"foobar"` = 0xBF9CF968) and a 1 MiB bulk run vs an inline reference loop. `data_hash()` chaining is exactly FNV over the concatenation (`data_hash([a,b]) == fnv1a32(a+b)`, order-sensitive), rendered 8 lowercase hex. Table/order policy correctly left at the call site (ADOPTION §9 Q9). |
| 3 | PASS | `tools/realm/framing.py` | no | Carrier header (kind@+0, u32 LE len@+1..4) is correctly declared OUR shim (TODO, ADOPTION §9 Q13) — the layout test is skipped as never-spec-pinned, which is the honest posture; the spec-pinned properties (two frame kinds; no MAC/checksum field, BUNDLES §1.7) are asserted. 1 MiB guard is symmetric encode/decode (exactly-MAX legal both ways); framer buffer provably bounded (header + one ≤1 MiB frame); unknown kind / oversized declared length / truncated tail at EOF all raise. |
| 4 | LOW | `tools/realm/__init__.py` (e9393ca0) | no (report) | Dangling doc pointer: docstring cites `docs/realm/SLICE1.md`, but `docs/realm/` does not exist anywhere in history. The slice-1 report belongs to the owning lane (messages/session/loopback are still in flight in that tree), so the reviewer does not author it; this review lands `docs/realm/REVIEW_SLICE1.md` instead. Owner should land SLICE1.md or repoint. |
| 5 | LOW | `tools/fleet/lane_run.sh` | no (report) | Classic flock+unlink race: `rm -f "$LOCK"` (line 185) releases the name before postmortem/archive finish, so a second runner can flock a fresh inode while the first is still archiving — two holders of "the" lock on different inodes. **Benign as wired**: that window only touches the finished run's own `$RUNDIR`/`$ARCH` paths, and same-name reuse is refused by the `[ -e "$LANE/$NAME" ]` pre-check (safe direction). Fix = stop unlinking the lock (stale-pid policy change) — a lane-owner call, not reviewable-in-place with run56 in flight. |
| 6 | PASS (deadlock) | `tools/fleet/lane_run.sh` | no | No blocking path found. Lock file is a REGULAR file (`exec 9>` never blocks); `flock -n` is non-blocking (loser exits 2 immediately); lane_run never opens the fifo (only `[ -p ]` probes it); the attach retry is hard-bounded at 120 × 1 s and **times out to a WARNING + gamectl skip**, not a wait; and gamectl.py opens the fifo `O_WRONLY\|O_NONBLOCK`, refusing on ENXIO ("control fifo has no reader"). `wait` blocks only on the runner, which carries its own watchdog (`--guest-s`). |
| 7 | PASS (parity) | `build/w82-run3/lane_run.sh` | no | Byte-identical to the canonical tracked copy `tools/fleet/lane_run.sh` (both sha256 `c6a2f3ba494f490101fcf9a718110562ceac71c73e18ffe8449c4c9d99505221`); tracked copy unchanged since 98c6f05a. Verified read-only (`cmp`/`sha256sum`) — the lane is owned by an active run, nothing regenerated. |
| 8 | NOTE | `tools/realm/snapshot.py` | no | `quantize_hp` uses Python `round()` = round-half-EVEN; its own docstring says "round-half" and already TODO-marks the rounding mode as unpinned. Spec (§1.7.4 "hp fraction (0..255)") pins no rounding. No contract to violate. |
| 9 | NOTE | `tools/realm/framing.py` | no | `Frame.json()` on an invalid-JSON text payload raises `json.JSONDecodeError`, not `FramingError` (both are `ValueError` subclasses). The docstring contract promises only envelope decoding; no test claims `FramingError` for malformed JSON (only for non-object valid JSON, which it does raise). Wrap only if/when a caller needs the narrower type. |

## Layout evidence (finding 1)

Spec table (BUNDLES §1.7.4, adopted verbatim by ADOPTION §4) vs
`encode_snapshot`/`decode_snapshot` via `struct "<IHHBBHBBBB"` per record:

| offset | size | spec field | implementation | verdict |
|---|---|---|---|---|
| 0 | 1 | magic 0x53 | `<B` 0x53 | ✓ |
| 1 | 4 | tick u32 LE | `<I` @1 | ✓ |
| 5 | 2 | unitCount u16 LE | `<H` @5 | ✓ |
| +0 | 4 | id u32 | `I` | ✓ |
| +4 / +6 | 2/2 | x,y u16 /16 | `H H` (subtiles<<4, ≤4095 pre-shift) | ✓ |
| +8 | 1 | dir 0..63 | `B`, range-enforced | ✓ |
| +9 | 1 | mode enum idx | `B`, 23-name enum, verbatim order | ✓ |
| +10 | 2 | anim frame u16 | `H` | ✓ |
| +12 | 1 | animRate<<2 | `B` (unshifted guarded ≤63) | ✓ |
| +13 | 1 | hp 0..255 | `B` | ✓ |
| +14 | 1 | flags | `B` | ✓ |
| +15 | 1 | UNNAMED (spec fields sum to 15) | reserved=0, TODO offset, test skipped (ADOPTION §9 Q1) | honest |

## Test evidence

- `tests/realm/` discovery (`python3 -m unittest discover -s tests/realm`):
  **77 tests, 71 passed, 6 skipped, 0 failures.** Of these, the three
  reviewed files account for **43 tests / 2 skips** (datahash 8; framing
  16 incl. the Q13 layout skip; snapshot 19 incl. the Q1 reserved-byte
  skip) — both skips are the TODO-offset rule applied honestly. The
  remaining 34 tests / 4 skips are the untracked in-flight
  `messages_test.py`, outside this review's commits.
- Adversarial probes (reviewer-run, all pass): bounded framer buffer
  under a partially-delivered max frame; exactly-MAX round-trip; max-valued
  0x53 record decode→re-encode byte-identical with reserved preserved;
  1 MiB FNV bulk vs inline reference; unitCount=0 with trailing garbage
  rejected; u32-max tick accepted; UTF-8 multibyte JSON across a split
  feed.
- Fast aggregate gate `tests/glm_wave2/canonical_corpus_report_test.py`:
  `OK (skipped=1)` — setUpClass skips because its frozen verdict-set
  evidence under `build/` was pruned in the storage cleanup (commit
  8ddf30c8); expected on this tree, not a regression.
- `python3 tools/repo_guard.py staged`: clean (this commit adds one
  Markdown doc only).
