# Status — w39-provider-headers

Task: successor terminal to w36-headers-cine. Extended the established
C11/C++ real-link public-header checks to the three completed cine public
APIs — `cine_binding` (both documented forms: lifecycle-only with no flag
and no new deps; opt-in playback with the exact flag
`-DD2R_CINE_BINDING_PLAYBACK`), `cine_playback_provider` (same exact flag,
which its implementation `#error`s without) and `cine_surface_owner` —
with real published implementation sources only, preserving the ten prior
modules and all fail-closed semantics. No header edits. The newly active
w39 bridge/session/runtime APIs were NOT tested. No metadata-census
references were added (tracked checker token lines unchanged, still
registered; see outbox FYI to w39-caller-ci).

## Files (complete and green)

- `tests/astra_wave21/public_header_verify.py` — extended: 14 module
  entries over 13 headers; additive `probe_cflags` mechanism (exact
  opt-in flags applied to every authored TU of a module; default empty so
  the ten prior modules are untouched); four new PROBES / LINK_MAINS on
  documented no-input paths only; run namespace moved to
  `build/w39-provider-headers/`.
- `docs/fleet/PUBLIC_HEADER_VERIFICATION.md` — rewritten for the 14-module
  scope: exact opt-in flags and closures, wave-39 link-main evidence,
  negative controls extended to 14 (A–I inherited one-for-one, J–N new),
  honest mid-wave drift note (dispatch.c/user32shim.c/winshim.c changed
  between runs; both sides frozen green), history and limitations.
- `docs/fleet/status/w39-provider-headers.md` (this file)
- `docs/fleet/outbox/w39-provider-headers.md` (one non-blocking FYI to
  w39-caller-ci)

Private, gitignored (not for commit): `build/w39-provider-headers/` (run
dirs, `negative_ctrl.py` 14-control driver, `neg_inputs/`, draft/).

## Last verified results

1. `python3 tests/astra_wave21/public_header_verify.py`
   → run `build/w39-provider-headers/run-1791407688-697157-cubmh5e5`,
   all 14 modules PASS (C11 gcc+clang, contract C++ g+++clang++, C++→C
   link and run for every contract-stated module), `frozen source drift:
   none`, `overall: PASS`, exit 0. Ten prior modules PASS unchanged;
   wave-31/36 closure hashes byte-identical to the w36 freeze.
2. `python3 build/w39-provider-headers/negative_ctrl.py`
   → `controls caught: 14/14`, exit 0. Includes the two new exact-opt-in-
   flag families: M (provider impl compiled without
   `-DD2R_CINE_BINDING_PLAYBACK` → compile-impl FAIL with the exact
   `#error`) and N (authored TUs without the flag → all four probe
   compiles FAIL on undeclared `d2r_cine_binding_create_playback` while
   the lifecycle module still PASSes).
3. `python3 tools/repo_guard.py tree` → `repo_guard: clean — no Blizzard
   binaries/assets tracked (0 violations)`, exit 0.

Drift honesty: between runs 1's predecessor (`run-1791406565-...`) and the
current run, `runtime/src/dispatch.c`, `runtime/src/user32shim.c` and
`runtime/src/winshim.c` were changed by their active owners. The earlier
run froze and passed the old bytes; the current run re-froze the new
bytes (`dispatch.c d758edd4`, `user32shim.c 9488ffa1`, `winshim.c
58d01fa3`) and passes with zero drift. Results are valid for the frozen
hashes in each run's `results.json`; peers' later edits are unaccepted
drift by definition — re-run to refresh.

## READY TO COMMIT

Files:
- tests/astra_wave21/public_header_verify.py
- docs/fleet/PUBLIC_HEADER_VERIFICATION.md
- docs/fleet/status/w39-provider-headers.md
- docs/fleet/outbox/w39-provider-headers.md

Verify commands for the orchestrator:

```sh
python3 tests/astra_wave21/public_header_verify.py   # expect overall: PASS, exit 0
python3 build/w39-provider-headers/negative_ctrl.py  # expect: controls caught: 14/14, exit 0
python3 tools/repo_guard.py tree                     # expect: clean, exit 0
```
