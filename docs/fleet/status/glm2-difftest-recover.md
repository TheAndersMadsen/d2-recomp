# status — glm2-difftest-recover (wave 44)

Lane: same-lane successor to glm2-difftest-scale (terminal). Three
increments on the differential track, all landed:

1. **Lift-trap recovered → corpus has no UNSUPPORTED-OPS row.**
   `tools/ghidra/export_pcode.py` now emits per-function `jumptables`
   (`{pc, targets[], resolved}` per BRANCHIND, targets from Ghidra's jump
   references — same source as the JSONL exporter), and
   `scale.py prepare` carries them into the harness JSONL (lifter side
   unchanged). dsetup `FUN_0040abd0` re-exported (filtered, 40-entry
   export, 3 s): all 16 BRANCHIND sites resolve (70 targets), all 4 seeds
   pass → VERIFIED-IDENTICAL.
2. **Third module — stormcrypto.** Storm.dll 1.14b has ZERO named
   exports; selected ordinals 501–518 (community-documented SStr
   string/hash family) via `pe.py`'s export-directory parse, exported
   filtered (18 functions, 3,950 ops, 28 distinct op types), prepared and
   run: **18/18 VERIFIED-IDENTICAL** (4 seeds each, mean oracle coverage
   81%).
3. **UNTRIAGED-LIVENESS rule.** `compare.dead_flag_prefix` + new outcome
   `untriaged-liveness` (prefix-only differences that are provably
   liveness-elided dead flag writes: lockstep pc/register/write/call
   stream, constant intervals, overwrite witness; intervals opening at
   the last compared pre-state stay `fail`, preserving the
   boundary-witness tests). `scale.py` reports it as its own
   UNTRIAGED-LIVENESS category. `__chkstk 0x00407e50` is the first
   classified instance: corpus seeds 0–3 → 3× untriaged-liveness + 1×
   pass; the row moved DIVERGED → UNTRIAGED-LIVENESS (note: "PF/ZF").
   12-seed diagnosis: 8 liveness / 2 pass / 2 fail (the 2 fails are CF —
   the loop-live flag — differing first at the unwitnessed boundary;
   policy keeps them failed by design).

## Corpus after the lane

78 functions / 312 seeds / 3 modules:
**77 VERIFIED-IDENTICAL (98.7%), 1 UNTRIAGED-LIVENESS, 0 DIVERGED,
0 UNSUPPORTED-OPS**; op-type coverage 100% on all three modules
(dsetup 40/40, storm 17/17, stormcrypto 28/28).

## Verification (all green, see outbox for full output)

- `python3 tools/recomp/difftest/test_difftest.py` → 23 tests OK
- `python3 tests/glm_wave2/difftest_scale_test.py` → 6 tests OK
- `python3 tests/glm_wave2/difftest_recover_test.py` → 12 tests OK (new)
- `python3 tools/repo_guard.py tree` → clean
- `make poc test runtime` → green (no C sources touched)

No git writes, no boot, priv/ read-only; all run artifacts under
build/glm2-difftest-recover/ (gitignored, unique per-run dirs).
