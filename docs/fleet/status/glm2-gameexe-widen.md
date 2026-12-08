# status — glm2-gameexe-widen (wave 44)

Mission: widen the gameexe114d differential selection from 24 to 96
stratified leaves and verify.

- Selection: 4 deterministic `scale.py select` strata against the frozen
  corpus census — float 12 (`--float-count 12`), small 24 (`--max-insns
  48`), medium 52 (`--max-insns 200`), non-leaf 8 (NEW `--nonleaf 8`) —
  all disjoint from the prior 24 (96 unique; 120 with the corpus).
- New machinery: `scale.py select --nonleaf N` (selection widening only;
  non-leaf bodies verify because the harness stubs every call identically
  on both sides). Float stratum lifted via the sanctioned private-lifter
  path: `--lifter` variant = pcodelift.py with the FuncLifter x87 default
  flipped to fp80-standalone (+ `--runtime-extra runtime/src/fp80.c`).
- Verify: 84/96 VERIFIED-IDENTICAL, 6 UNTRIAGED-LIVENESS (4 complete
  all-pass on extended seeds 4–7), 2 DIVERGED, 4 UNSUPPORTED-OPS.
  Gameexe roll-up: 120 fns / 105 verified (87.5%) / 9 / 2 / 4.
- Non-leaf stratum: 7/8 pass — first non-leaf evidence on the monolith.
- Float finding: fp80-standalone is more faithful but narrower — 4
  exact-mode FIST guards trap (3 of them pass in binary64), DT-010
  (fnstsw TOP/C1 bits) surfaces at 0x604fe0 where binary64 masked it.
  Headline uses the pre-registered fp80 policy; binary64 documented as
  control.
- Both DIVERGED rows classified with minimal reductions, no lifter-emit
  defect implicated: 0x604fe0 = reference-vs-fp80 model gap (DT-010);
  0x4b7180 = comparator-suspect prefix-window record (the recorded
  PF/SF/OF triple is unsatisfiable for any `sub esp,8` — proposal for
  difftest-recover; no compare.py change made).
- One Ghidra project (/tmp/opencode/ghidra-proj/widen) paid the ~103 s
  analysis once; 4 filtered export batches reused it; removed at close.
- No boot, no git writes, priv/ read-only, Python stdlib only, unique
  dirs under build/glm2-gameexe-widen/.
