# Registry verification recipe — portable, fresh-checkout (wave32)

How to verify the typed registry codec and its runner guard in a **fresh
checkout**: tracked repo files, `gcc` + `clang` (C11, pthread), python3
stdlib. No `priv/` game bytes, no boot, no ignored private evidence scripts.
All writes stay under gitignored `build/` in unique per-run directories; the
existing wave26 test already compiles its copies with `nice -n 10`, one
compiler at a time.

## Background

The accepted wave26 closure (`docs/fleet/status/w26-registry-reload.md`) is
sealed under gitignored `build/w26-registry-reload/`; its private
`verify.py` / `verify_final.py` re-check replay evidence (sandbox states,
save checksums, screenshots, the frozen `libgame114b.a` archive) that a
fresh checkout does not have. The codec/verifier portion needs none of that:
the authored test lifts the exact production registry functions out of
`platform/host/boot_probe.c` verbatim (sliced between the
`static FILE           *g_reglog;` and `/* Optional: the guest` anchors),
compiles them standalone behind a stub `d2r_registry_import`, and exercises
the runner guard from `tools/recomp/run_boot.py` directly. No separate
standalone codec helper was written — the existing harness already compiles
the exact production code without the private game, so the mission's
"own new helper only if genuinely needed" clause does not trigger.

## Steps (fresh checkout)

```
python3 tools/repo_guard.py tree
```

Hygiene first: must print `repo_guard: clean`.

```
python3 tests/astra_wave26/test_registry_roundtrip.py
```

The full typed-registry closure. Expect the line
`PASS exact type/length/bytes: 72 roundtrips; legacy forms; malformed/unsupported/oversize rejection`
once per compiler (gcc, then clang) and `Ran 2 tests ... OK`. Covered:
72 roundtrips (registry types 0..11 x six payload shapes, including
REG_MULTI_SZ, embedded NUL, nonprintable/unterminated strings, empty values
and the 512-byte limit); legacy `sz:`/`expand:`/`bin:`/`dword:` seed forms;
malformed/unsupported/oversize seed rejection; `reg_export` bounds; and the
runner's export-error guard, including literal `=export-error:` string
payloads and no-overwrite of existing state on rejection.

```
python3 tests/astra_wave32/test_registry_verifier_portability.py
```

The portability proof this recipe adds: it stages exactly the tracked files
(`git ls-files`, worktree contents) into a unique
`build/w32-registry-portable/fresh-*` tree and reruns the previous step
there, proving nothing outside tracked files is required and that the codec
anchors have not drifted. On failure it keeps and prints the staged tree for
inspection; on success it removes it.

## Transitional note

Until the orchestrator commits the pending authored files (the wave26 test,
this recipe and its test), a literal fresh checkout lacks them: the
portability test then copies the pending test from the worktree, records
that deviation in `STAGING-NOTES.txt`, and still proves no ignored file is
needed. After the commit, the staged tree is exactly the tracked set. The
codec itself lives in tracked-but-uncommitted `boot_probe.c` worktree state;
a fresh checkout of current `HEAD` predates the whole feature.

## What stays private

`build/w26-registry-reload/verify_final.py` remains the read-only deep check
for the full-state replay evidence (typed bytes through the real guest,
save checksums, screenshots). It requires the sealed private run, cannot run
in a fresh checkout, and its absence does not block the steps above.
