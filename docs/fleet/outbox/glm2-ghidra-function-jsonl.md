# outbox — glm2-ghidra-function-jsonl (wave 44, bench #54, relaunch r2)

FILES:
- tools/recomp/export_function_jsonl.py (owned, new; additive — export_pcode.py
  and every shared tool untouched)
- tests/glm_wave2/ghidra_function_jsonl_test.py (owned, new; 12 tests)
- docs/fleet/GHIDRA_FUNCTION_JSONL.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-ghidra-function-jsonl.md (owned, new)
- this outbox
- scratch (untracked, /tmp only): cross-check + determinism runs

VERIFY:
- python3 tests/glm_wave2/ghidra_function_jsonl_test.py -v
  -> Ran 12 tests in ~3.0s — OK (authored-fixture tier always runs:
     depth 0/1/-1, xref callers/callees with call sites, zero-op gap,
     flat-module bytes, error paths incl. census-export rejection,
     determinism; frozen-export tier: row-for-row cross-validation vs an
     independent recomputation + census "insns" column + determinism)
- Row-for-row equality vs manual grepping (independent scan, different
  algorithm; instruction count + callee set + caller map + per-pc ops):
    d2win d2u1_pcode.json (JSON)     FUN_6f9119c0  371 insns  16 callees  census 371 OK
    d2cmp d2m1_pcode.json (JSON)     FUN_6fe1c370  348 insns  14 callees  census 348 OK
    d2cmp d2cmp_pcode.jsonl (JSONL)  0x6fe1c370    348 insns  14 callees  census 348 OK
    storm stormw1_pcode.json (JSON)  FUN_6ffd3a50  400 insns  17 callees  census 400 OK
  NOP-gap honesty cases (Ghidra census counts un-lifted NOPs; the tool
  reports them as zero_op_gaps instead of silently undercounting):
    d2win FUN_6f916d60  34 insn + 1-byte gap = census 35; module bytes at
                        0x6f916d84 = 83c9ff (or ecx,0xff), gap byte 90
    d2cmp FUN_6fe289a0  34 insn + 1-byte gap = census 35; same shape
- Deterministic x2: rerun byte-identical AND name vs 0x-hex vs decimal
  reference byte-identical —
    2b07f5625587368e8371ac4f6997020f84d92681aa2382ccc998113d0d0ed36d  (x4)
- make poc test runtime -> exit 0
- python3 tools/repo_guard.py tree -> clean (0 violations; test outputs go
  to per-run temp dirs, nothing game-derived tracked)

STATUS: done. Full brief delivered: --input/--function/--out CLI (+ --depth,
--module/--module-base), JSON + streamed JSONL input shapes, function bodies
as one insn line per pc-grouped p-code instruction with callees-with-bodies
(depth 1 default, 0/-1) and both-direction xrefs with call sites,
stdlib-only, deterministic (sorted keys, canonical entry order, no
timestamps). 6 cross-validated functions across 3 lanes (bar was >=2).

PROPOSALS:
1. difftest-lane successors (no edit rights held): none needed for this
   tool, but the frozen exports themselves carry no x86 mnemonics — the
   insn lines carry p-code op mnemonics + varnodes. If mnemonic/operand-
   text lines are ever wanted, the cheapest source is a small export_pcode
   addition (instr.getMnemonicString() per instruction), NOT a capstone
   dependency; happy to spec it when a lane needs it.
2. bench-style follow-on: a `--list` mode (name/entry/size/insn_count/
   census-insns table for the whole export) would make the census-vs-pcode
   gap census instantly visible per module; ~20 lines on top of this tool.
3. (carried) priv/manifest.json Game.exe stale sha256 — still open.

NEXT: fold the tool into the difftest lanes' playbooks — DIFFTEST_SCALE.md /
PIPELINE.md could reference it wherever they say "grep the whole export for
the function entry"; the storm/d2win/d2cmp/doc examples in
GHIDRA_FUNCTION_JSONL.md are copy-paste ready.
