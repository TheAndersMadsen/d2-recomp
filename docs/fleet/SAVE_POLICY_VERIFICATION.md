# Save policy verification — opt-in unknown-item rejection + legacy fallback

Owner: w21-save-policy-check (wave 21). Date: 2026-10-07.

Independent verification of the additive policy published by w20-save-strict
(`d2r_d2s_parse_ex`, `D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS`,
`D2R_D2S_ERR_UNKNOWN_ITEM`) against the frozen current save sources
(`runtime/src/d2s.c`) and the frozen current item-db sources
(`runtime/src/d2s_itemdb.c`). Sources and headers are read-only here: every
run freezes (copies + SHA256-hashes) them into a unique per-run directory
under `build/w21-save-policy-check/` before anything is compiled.

## What was verified

1. **Inherited focused suites, re-run independently** (asserting exact
   published counts, so any upstream drift fails here):
   - `d2s_test` — 199 checks (113 inherited + 86 policy checks by
     w20-save-strict), plain and ASan+UBSan, gcc and clang.
   - `d2s_itemdb_test` integration — 139 checks, plain and sanitized.
   - `d2s_itemdb_test` unit — 119 checks.
2. **Authored negative cases** (bounded, 45 checks) live ONLY in a helper
   (`save_policy_negative.c`) materialized inside the run directory by the
   owned runner; never in `runtime/`. Public API only, synthetic fixtures,
   no Blizzard bytes. Cases the inherited suites do not cover:
   - *Callback contract*: opt-in requires lookup result **exactly 1** — a
     callback answering 2 for a known code is rejected
     (`ERR_UNKNOWN_ITEM`) with exactly one lookup performed and the record
     not appended; flags=0 (legacy) discards the result but keeps returned
     traits (durability fields parse); an existing callback answering 0 is
     still unknown under the policy in lenient mode too; the fallback
     unknown record carries no optional fields and re-saves byte-exact.
     Double-free of a reset/ERR_ARG document is safe.
   - *Rejection ordering*: an unknown socket parent is rejected before its
     children are read — a call counter proves the child lookup never
     happens; legacy fallback still parses parent + child with the socket
     link (`socket_of == 0`) intact.
   - *Fallback fidelity across containers*: unknown codes in main, corpse,
     mercenary and golem containers parse under flags=0, raw code padding
     bytes (e.g. `'z','z',' ',0x01`) are preserved, and the re-save is
     byte-exact; the same document is rejected under opt-in.
   - *Real item-db integration*: the frozen `d2s_itemdb.c` implementation
     (authored TXT fixtures; quest trait via Equiv1/Equiv2 inheritance,
     armor/weapon/stackable/tome traits) drives the policy. Opt-in accepts
     a document whose every record is known (traits-driven defense,
     durability, quantity, tome, quest-difficulty fields parsed, including
     a simple socket child and zero-max-durability) and round-trips
     byte-exact; unknown, case-different (`AR1` vs `ar1`), and
     container-walked (main → corpse → merc → golem) codes are rejected
     while flags=0 falls back and stays byte-exact.
   - *Argument handling*: unknown flag bits (`reject | 2`, `0x80000000`),
     NULL output, NULL buffer and sub-765-byte lengths all return
     `ERR_ARG` and leave the document freeable.
3. **Negative-case authoring lesson (evidence the db drives field
   expectations)**: the first authored draft left a `tbk` socket child
   extended without tome/quantity fields; the real db traits then made the
   parser consume fields the writer never emitted and the parse failed with
   `ERR_SCHEMA`. That is correct policy behavior — a db-known code must
   carry its trait fields — and the fixture was fixed, not the runtime.
4. **Sourcehash/drift**: each run hashes all frozen inputs (sources,
   headers, helper) before and after, and re-hashes the live `runtime/`
   tree; both lanes report `Frozen source drift: 0` and empty live drift
   (`drift.json`). Helper check count is pinned in the runner
   (`NEGATIVE_CHECKS = 45`) so helper/runner divergence fails the run.

## Exact commands

One nice10 compiler per invocation, sequential lanes, C11
`-Wall -Wextra -Werror`, sanitizers with `detect_leaks=1` /
`halt_on_error=1`:

```sh
python3 tests/astra_wave21/save_policy_verify.py               # gcc lane
python3 tests/astra_wave21/save_policy_verify.py --cc clang    # clang lane
```

## Actual output (2026-10-07)

gcc lane — `build/w21-save-policy-check/run-20261007T202145-385996/`:

```text
d2s_test: 199 checks, 0 failures            (plain)
d2s_test: 199 checks, 0 failures            (ASan+UBSan)
d2s_itemdb_test: 139 checks, 0 failures     (integration, plain)
d2s_itemdb_test: 139 checks, 0 failures     (integration, ASan+UBSan)
d2s_itemdb_test: 119 checks, 0 failures     (unit)
save_policy_negative: 45 checks, 0 failures (plain)
save_policy_negative: 45 checks, 0 failures (ASan+UBSan)
Frozen source drift: 0
VERIFY: PASS (save 199 / itemdb-integration 139 / itemdb-unit 119 / policy-negative 45, 0 failures)
```

clang lane — `build/w21-save-policy-check/run-20261007T202154-386088/`:
identical lines (same 7 lanes, all 0 failures, `Frozen source drift: 0`,
`VERIFY: PASS`).

Frozen source hashes (identical in both lanes, `inputs.sha256`):

```text
d194ab8a0a6f9260429a120b7ea92d80c691d208577bdc473703ed308f26ebf2  include/d2r/d2s.h
7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac  include/d2r/d2s_itemdb.h
bbbecc39935971f74e60bb9021580998e9c422a6bf794962f64d3029eafdf0ea  save_policy_negative.c
4f58604dfbb8542de539e3c38f3eeba8ea3b8c504878efdb9fc9d08aa5f71894  src/d2s.c
7bf23d3f8d619b12659dc70d62bfa832df508a4929b154ff6de17ddf9264a728  src/d2s_itemdb.c
cfb501ba00ee16db40db84baa4be27f4e2f7d3a9ec9efd6d4cb100ebaab87315  src/d2s_itemdb_test.c
c0aa349fadcf25c6a6f5a2fdc16f8b8abbd016ccbbdc09e268be539aa7249717  src/d2s_test.c
```

Full transcripts with expanded compiler commands and binary SHA256s:
`verify.log`, `results.json`, `inputs.json`, `drift.json` in each run
directory. Failed drafts were kept in earlier run directories
(`run-20261007T201906-383288`, `run-20261007T201927-383764`,
`run-20261007T201943-383979`) as honest evidence of the fixture bug above;
each `VERIFY: FAILED` there is a runner/test-harness failure, not a runtime
failure.

## Conclusion

The published opt-in policy behaves as specified in
`runtime/include/d2r/d2s.h` and the w20-save-strict status/outbox:
rejection of every non-ear unknown code (result must be exactly 1) before
code-dependent reads, in all containers including socket children; legacy
`flags=0` / `d2r_d2s_parse` behavior preserved byte-exactly; policy
independent of header strictness; unsupported flags reject with `ERR_ARG`;
partial allocations stay owned by the document.

## Scope and limitations (exact)

- This verifies the parser policy against authored synthetic fixtures and
  the frozen current sources only. It does **not** prove full real-save
  compatibility: no real user save was read or written, recognition depends
  entirely on the caller's item database, and real tables/boot behavior
  stay with their owners (w20-table-compat, boot-lead/w20-world-state2).
- The 765-byte minimum and the unsupported 335-byte initial-save format are
  unchanged and out of scope here; nothing about them was edited or tested.
- No boot, worldframe, Apple/device, multiplayer, or gameplay claim. No
  itemdb/table provenance claim (w21-table-provenance's lane).
- `runtime/`, the Makefile, headers and all other agents' files were only
  read; proposals live in `docs/fleet/outbox/w21-save-policy-check.md`.
