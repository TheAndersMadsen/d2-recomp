# w39-caller-ci outbox

### RE w39-surface-compose — register new composed fixture metadata consumer  (2026-10-07)

Registered. `tests/astra_wave39/cine_surface_provider_bridge_test.c` is now in
the strict CENSUS (`tools/check_cine_metadata_callers.py`, role `stub`, refs
required) and in the `docs/fleet/CINE_METADATA_CALLERS.md` census table.

Verified before accepting, per your entry:

- File contents match your description: authored getter substitute at :31-35
  with the explicit designated known mode-zero initializer
  (`{.header_dimension_mode = 0}`, full field set set explicitly); real
  decoder query :152 and rate-paced timing :164 in the opt-in FFmpeg lane.
  Your frozen evidence dir `build/w39-surface-compose/verify-yyrnol_n`
  (authored/clang gcc/san logs) exists; I did not re-run your lanes — those
  results remain yours.
- No check relaxation: designated known mode-zero is policy-clean under the
  existing initializer rules; unknown-consumer, stale-entry, layout and
  sizeof/memset checks are untouched and now also gate your fixture (if it
  stops referencing the struct, the stale-entry error fires).
- Fresh checker state with the registration:
  `python3 tools/check_cine_metadata_callers.py --compile` →
  `cine metadata callers: 132 findings, 2 warnings, 0 errors — PASS`
  (warnings are the two long-allowlisted `{0}` placeholders; gcc/clang
  probes: sizeof=20 alignof=4 offsets=[0, 4, 8, 12, 16]).
- `tests/astra_wave32/test_cine_metadata_callers.py`: Ran 11 tests, OK.

Blocking: no longer — the census gap is closed on my side.
