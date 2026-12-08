# status — glm2-compare-fixes (wave 44)

Lane: land the two comparator fixes proposed by glm2-gameexe-corpus
(outbox PROPOSALS 1+2) and re-run the gameexe corpus. Both landed; both
target rows flipped to VERIFIED-IDENTICAL on the first rerun.

## What changed (compare.py only — no lifter, no runtime, no scale.py)

1. **#DE pairing (`compare._div_zero`)** — `classify()` and
   `prefix_check()` grepped the literal `"by zero"` to recognise the
   integer-division trap, but the lifter's div/idiv guard emits
   `divide-by-zero` (hyphenated; `pcodelift.emit_integer_guard`) while the
   runtime helpers emit `INT_DIV/REM/SDIV/SREM by zero`
   (`runtime/src/cpu.c`). The new `_div_zero()` normalises `[-_]+` to
   spaces (case-insensitive), so both spellings — and `divide_by_zero` —
   reach the `exc:0` <-> trap-same-pc pairing; `divide-quotient-overflow`
   deliberately does NOT match and stays a loud lift-trap.
2. **Completed-seed walk-past (`first_divergence`)** — on completed seeds
   (both sides ok, or both noreturn at the same pc) the lockstep walk now
   continues past flag-image-ONLY differences (same next pc, identical
   register pre-states): the identical pc/register/write/call stream is
   the witness that the lifted TU's elided dead flag writes (LIFTER.md
   §11, HL-003/w13) were never consumed. Everything else still breaks the
   walk exactly as before (control/register divergences keep their full
   detail, flags included). The final state stays strictly compared:
   `undef_only` still requires every still-differing final flag to be
   architecturally undefined for the producing instruction (imul
   SF/ZF/PF, ...), memory writes and stub calls still gate it, and
   budget-cut prefixes are NOT walked past — `dead_flag_prefix` remains
   the witnessed policy there (difftest_recover_test still pins it).
   Reporting: new `tri["elided"]` (flags excused by the walk) and a
   fallback that still names the first elided-image divergence when the
   final state is NOT excused (pre-fix reporting quality for genuine
   flag bugs).

No new verdict was needed: the existing `undef_only` -> pass flip in
run.py's triage ("only architecturally undefined results differ: ...")
carries 0x61bee0, and the #DE pairing carries 0x6c8da0. run.py and
scale.py are untouched (no PROPOSALS for either).

## Result — gameexe114d rerun (seeds 0–3, jobs 3, leaf:all, wall 3.8 s)

- `0x006c8da0` FUN_006c8da0: lift-trap/UNSUPPORTED-OPS -> **pass**
  (seed 2: oracle `exc:0` @ `0x006c8df3` pairs with the lifted
  `divide-by-zero` trap at the same pc; 4/4 pass).
- `0x0061bee0` FUN_0061bee0: flags/DIVERGED-FLAGS -> **pass** (seed 2:
  "only architecturally undefined results differ: flag SF: expected 1
  got 0"; 4/4 pass).
- gameexe114d: 21 pass / 3 untriaged-liveness (`__chkstk` family:
  `0x0042d700`, `0x00607060`, `0x006ab0f7` — untouched, counted
  separately) / 0 in every failure column.
- 4-module roll-up: **102 fns / 98 verified-identical / 4
  untriaged-liveness / 0 diverged-flags / 0 unsupported-ops / 0
  DIVERGED**; op-type coverage 100% x 4 modules (gameexe 35/35 distinct
  ops across the 21 passing fns, 18,497 ops exported); mean pass
  coverage gameexe 48.5%. Tables:
  `build/glm2-compare-fixes/corpus_tables.md`.

The other three modules' report.json inputs were reused read-only from
`build/glm2-difftest-recover/` (no re-run needed; comparator inputs are
the frozen gameexe114d jsonl/meta/PE from the corpus lane — no Ghidra,
no export, priv/ read-only, no boot).

## Gates (all green)

- tools/recomp/difftest/test_difftest.py — Ran 23 tests, OK
- tests/glm_wave2/difftest_scale_test.py — Ran 6 tests, OK
- tests/glm_wave2/difftest_recover_test.py — Ran 12 tests, OK
- tests/glm_wave2/gameexe_corpus_test.py — Ran 12 tests, OK
- tests/glm_wave2/compare_fixes_test.py (new) — Ran 18 tests, OK
- python3 tools/repo_guard.py tree — clean (0 violations)
- make poc test runtime — rc=0 (log:
  build/glm2-compare-fixes/make_poc_test_runtime.log)

Scratch/outputs live under build/glm2-compare-fixes/ only. No git
writes, Python stdlib only.
