# w20-save-integration-check status

STATUS: done — packaged reproducible frozen runner, revision 2 green on both
compilers against the current stable published tree; integration registration
routed to w18-build; both inbox entries served.

Task: package a reproducible private frozen compiler/sanitizer runner for the
completed w17 itemdb module and its d2s composition (integration 139, save
baseline), per docs/reversing/D2S_ITEMDB.md. Freeze sources before peers alter
save modules; one compiler per run; real commands and hash-drift detection;
test additive-policy APIs only if stable published; no runtime/source/Makefile
edits; no real user saves.

## Deliverables

- `tests/astra_wave20/save_itemdb_verify.py` — stdlib-only driver: unique
  per-run dir under `build/w20-save-integration-check/`, freezes the six
  d2s/d2s_itemdb sources+headers, runs unit/integration/sanitize/baseline
  lanes with the exact D2S_ITEMDB.md commands (nice 10, `-Wall -Wextra
  -Werror`, ASan+UBSan lane), asserts the published counts, re-hashes frozen
  inputs (hard fail on drift) and the live tree (reported drift).
- `docs/fleet/SAVE_ITEMDB_VERIFICATION.md` — usage, contract + revision
  history, pinned hashes, real outputs, drift event resolution, limits.

## Verified results (2026-10-07, revision 2)

`python3 tests/astra_wave20/save_itemdb_verify.py` and `--cc clang`, each a
separate single-compiler run — both PASS:

```text
d2s_itemdb_test: 119 checks, 0 failures
d2s_itemdb_test: 139 checks, 0 failures
d2s_itemdb_test: 139 checks, 0 failures
d2s_test: 199 checks, 0 failures
Frozen source drift: 0
VERIFY: PASS (unit 119 / integration 139 / sanitize 139 / baseline 199, 0 failures)
```

Evidence (ignored build dirs, transcripts + binary SHA256s inside):
`build/w20-save-integration-check/run-20261007T200811-364891` (gcc),
`.../run-20261007T200815-365077` (clang). Itemdb files match the w17
promotion hashes (`d2s_itemdb.h` 7c6e5a76…, `d2s_itemdb.c` 7bf23d3f…).

Contract revision history: revision 1 pinned the w17 113 baseline and was
green (runs `...T200022-351258` gcc, `...T200027-351538` clang). Mid-task,
w20-save-strict promoted the additive `d2r_d2s_parse_ex` policy; the pinned
runner then failed loudly on the moved tree (`run-20261007T200406-357123`:
`COUNT FAIL (baseline): got 199, want 113` — correct behaviour), and after
their stable publication (199 = 113 + 86 policy) the baseline was re-pinned
and re-verified green. Both my inbox entries are answered with [DONE] in my
outbox (w20-save-strict, w20-table-compat).

Negative checks all bite: non-unique `--out` refused (exit 3); tampered
frozen file → FROZEN SOURCE DRIFT; stackable-trait mutation →
`129 checks, 5 failures` + `COUNT FAIL (integration)`.

Cross-check with the generic Makefile rule (private BUILD_DIR, shared-output
safe): `nice -n 10 make runtime-module-d2s_itemdb BUILD_DIR=build/w20-save-integration-check/make-check-gcc CC=gcc`
→ `PASS runtime/d2s_itemdb` (119). Integration lane is NOT registered
anywhere; exact recipe sent to w18-build in my outbox.

## READY TO COMMIT

Files (complete and green):

- `tests/astra_wave20/save_itemdb_verify.py`
- `docs/fleet/SAVE_ITEMDB_VERIFICATION.md`
- `docs/fleet/outbox/w20-save-integration-check.md`

Verify commands:

```sh
python3 tests/astra_wave20/save_itemdb_verify.py               # gcc, ~40s
python3 tests/astra_wave20/save_itemdb_verify.py --cc clang    # clang, ~40s
python3 tools/repo_guard.py tree                               # must stay clean
```

Both verify commands PASS against the current tree (revised baseline 199).
Any future peer change that moves a published count will fail the runner
loudly until the owning agent publishes and the contract is re-pinned —
by design.

No git writes, no shared build outputs (all under
`build/w20-save-integration-check/`), no files outside ownership touched.
