# glm2-trigger-corpus-sweep — lane status (wave 44)

Status: DONE 2026-10-08 (deps landed: attack-mode-triggers harness
pattern, cof-anim-timeline corpus invariants, animdata.c/cof.c parsers
with the cof.c validity-tag fix).

Deliverable: the monster A1/A2 AnimData trigger corpus — every d2data.mpq
monster COF named token(2)+mode(A1|A2)+wclass(3) swept through the
SHIPPED parsers (embedded C harness, gcc AND clang) with an independent
Python reader cross-check, extending the attack lane's MPA1HTH/MPA2HTH
single-token proof to corpus scale.

- Suite: tests/glm_wave2/trigger_corpus_sweep_test.py (11 stdlib
  unittests; truth tier never skips; real tier SKIPs cleanly when the
  archive is absent). Standalone lane-test convention — not under
  make test/runtime.
- Corpus: 133 archive entries -> 132 unique files (98 A1 + 34 A2),
  123 distinct (token,mode) pairs, 90 tokens, 8 weapon classes;
  AnimData.d2 sha256 61aa9cd0... (cof-anim pin, 2,563 records);
  reflinked attack-lane staging asserted byte-identical as second
  provenance. SQ monster COFs: zero exist (documented negative).
- C-vs-Python agreement: 132/132 files, 25,510 fields, 0 mismatches;
  trigger table built from BOTH sides, JSON-identical (sha c590e96f...).
- Conventions: events[144] beyond frames_per_dir zero (132/132); COF
  keyframes == events (132/132, record-independent); COF frames ==
  AnimData frames (132/132); bucket == name hash over ALL 2,563
  records on both sides; all record/header pad u16s zero.
- Violations: exactly ONE classified corpus-wide — VMA1HTH
  rate_ne_speed_nth0 — root-caused to archive + AnimData duplicates
  (two COF copies 3b18948b/1f6e1164 pairing with nth1/nth0 speeds
  232/256; events identical; trigger row frame 8 -> 0x01 unaffected).
- Trigger distribution: 0x01 x89, 0x02 x29, 0x03 x3; 14/132 rows with
  no trigger; 0x03 rows = 10A1HTH/10A2HTH/13A1HTH (3 precedes 1).
- Cross-lane pins re-asserted: MPA1HTH f179e1cc... 18f@192 {6:0x01};
  MPA2HTH cca7ee97... 17f@184 {7:0x02}.
- Rerun stable x2 + compilers: facts sha256 7e347c78... identical
  across gcc-run1 / clang-run1 / gcc-run2 (fresh extraction each run).

Gates: suite PASS (11/11); `make poc test runtime` exit 0; repo_guard
clean. Docs: docs/fleet/TRIGGER_CORPUS_SWEEP.md (facts + reproduce).
Evidence: build/glm2-trigger-corpus-sweep/run-*/ (c_facts, agreement,
trigger_table, summary JSONs + extract logs; gitignored).
