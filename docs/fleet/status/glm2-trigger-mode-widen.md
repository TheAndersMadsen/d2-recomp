# glm2-trigger-mode-widen — lane status (wave 44)

Status: DONE 2026-10-08 (bench #27, owed launch; deps landed:
trigger-corpus-sweep harness pattern, animdata.c/cof.c parsers with the
validity-tag fix).

Deliverable: the S1–S4 slice of the monster AnimData trigger corpus —
every d2data.mpq monster COF named token(2)+mode(S1|S2|S3|S4)+wclass(3)
swept through the SHIPPED parsers (embedded C harness, gcc AND clang)
with an independent Python reader cross-check; A3–A5 proven absent. The
monster A/S trigger map is now COMPLETE at 226 unique files / 211
(token,mode) pairs / 120 tokens (A1/A2 132/123/90 from the sweep lane +
this lane's 94/88/70; zero name overlap).

- Suite: tests/glm_wave2/trigger_mode_widen_test.py (11 stdlib
  unittests; truth tier never skips; real tier SKIPs cleanly when the
  archive is absent). Standalone lane-test convention — not under
  make test/runtime.
- Corpus: 95 archive entries -> 94 unique files (S1 67 / S2 16 / S3 8 /
  S4 3), 88 (token,mode) pairs, 70 tokens, HTH-dominant; AnimData.d2
  sha256 61aa9cd0... (cof-anim pin, 2,563 records); sweep-lane staging
  reflinked as second provenance, byte-identical. Monster A3/A4/A5/SQ
  COFs: zero exist (documented negative over all 911 monster COF
  entries).
- C-vs-Python agreement: 94/94 files + the nested copy, 18,946 fields,
  0 mismatches; trigger table built from BOTH sides, JSON-identical
  (sha 27e5b789...).
- Conventions: events[144] beyond frames_per_dir zero (94/94); COF
  keyframes == events (94/94, record-independent); COF frames ==
  AnimData frames (94/94); bucket == name hash over ALL 2,563 records
  on both sides; all record/header pad u16s zero.
- Violations: exactly ONE classified — VMS1HTH rate_ne_speed_nth0 —
  the S1 mirror of the sweep lane's VMA1HTH: two COF copies (standard
  rate 160 1cbbb57d... / nested vm\cof\vm\ rate 200 9c2778e2..., the
  nested one with garbage unknown1/box) pairing with the two AnimData
  records (speeds 200/160, frames 17==17, events identical); trigger
  row frame 10 -> 0x02 record- and copy-independent.
- Trigger distribution: 0x01 x3, 0x02 x14, 0x03 x1 trigger frames;
  76/94 rows triggerless; <=1 trigger frame per row (A1/A2 allowed 2);
  single 0x03 row = TES1HTH {3:3}; per-mode S1 {1:2, 2:10, 3:1} /
  S2 {1:1, 2:3} / S3 {2:1} / S4 none; all 18 triggered rows pinned
  exact; ranges speed 40-256, frames 1-130.
- Rerun stable x2 + compilers: facts sha256 9e429398... identical
  across gcc-run1 / clang-run1 / gcc-run2 (fresh extraction each run).

Gates: suite PASS (11/11); `make poc test runtime` exit 0; repo_guard
clean. Docs: docs/fleet/TRIGGER_MODE_WIDEN.md (facts + reproduce, 70
lines). Evidence: build/glm2-trigger-mode-widen/run-*/ (c_facts,
agreement, trigger_table, summary JSONs + extract logs; gitignored).
