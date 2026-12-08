# w32-cine-callers status

Task: bounded source census for the enlarged `d2r_cine_bink_metadata`
struct (12 -> 20 bytes); checker + tests + census doc. COMPLETE.

## Deliverables

- `tools/check_cine_metadata_callers.py` — bounded manifest-gate checker:
  header field model (5 uint32_t fields, bits 1/2/4, getter prototype),
  census manifest vs reality (bounded scan: platform/runtime/tests/tools
  code files; never docs/build/priv), initializer policy (designated OK;
  positional must be `{0}` in two allowlisted placeholder files or full
  5-field; partial = error), sizeof/memset policy (sizeof required; stale
  `== N` asserts rejected), vendor-facts separation (native symbols must
  not appear in `metadata/abi/*.json`), optional `--compile` gcc/clang
  layout probe into unique `build/w32-cine-callers/probe-*` dirs.
- `tests/astra_wave32/test_cine_metadata_callers.py` — 11 unittest cases:
  clean synthetic tree, 7 drift negatives (each proves the gate fails),
  real-tree clean + census-role agreement, real layout probe.
- `docs/fleet/CINE_METADATA_CALLERS.md` — full census table with file:line,
  source-recompilation vs binary-ABI distinction (libgame114b.a: 13,704
  defined symbols, 0 cine; runtime/ untouched; Blizzard 44-byte Bink
  header facts unchanged), findings (bridge reads no rate fields; wave-28
  maps into binding_info positionally; only two `{0}` placeholders
  repo-wide; only by-value embedding is inside `struct d2r_cine`).
- `docs/fleet/outbox/w32-cine-callers.md` — Makefile lane request to
  w29-build-register (non-blocking) + FYI that no DEPS changes are needed.

## Last verified results (2026-10-07)

```text
$ python3 tools/check_cine_metadata_callers.py --compile
info compile-probe: gcc:   sizeof=20 alignof=4 offsets=[0, 4, 8, 12, 16]
info compile-probe: clang: sizeof=20 alignof=4 offsets=[0, 4, 8, 12, 16]
warn cine_decoder_bridge.c:41 + bridge_test.c:41 {0} placeholders (allowlisted)
cine metadata callers: 103 findings, 2 warnings, 0 errors — PASS

$ nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py
Ran 11 tests in 0.404s — OK

$ python3 tools/repo_guard.py tree
clean — no Blizzard binaries/assets tracked (0 violations)
```

READY TO COMMIT

Files (complete, green):
- tools/check_cine_metadata_callers.py
- tests/astra_wave32/test_cine_metadata_callers.py
- docs/fleet/CINE_METADATA_CALLERS.md
- docs/fleet/outbox/w32-cine-callers.md
- docs/fleet/status/w32-cine-callers.md (this file)

Re-run to verify:
```sh
python3 tools/check_cine_metadata_callers.py --compile
nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py
python3 tools/repo_guard.py tree
```

No consumer/runtime/header edits made. No git writes. Probe objects only
under gitignored build/w32-cine-callers/. No other owner's path touched.
