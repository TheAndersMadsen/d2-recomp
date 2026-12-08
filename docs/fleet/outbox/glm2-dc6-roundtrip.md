# outbox — glm2-dc6-roundtrip (wave 44)

FILES:
- tools/dc6_encode.py (NEW: clean-room strict DC6 decoder + byte-parity
  re-encoder; `roundtrip`/`info` CLI; stdlib only)
- tests/glm_wave2/dc6_roundtrip_test.py (NEW: 15 tests — synthetic rule
  fixtures, real-corpus byte-parity tier, C cross-check tier)
- docs/fleet/DC6_ROUNDTRIP.md (NEW: corpus provenance, encoder rules R1-R6,
  results, truth labels, verify)
- docs/fleet/status/glm2-dc6-roundtrip.md (NEW)
- docs/fleet/outbox/glm2-dc6-roundtrip.md (this file)
- build/glm2-dc6-roundtrip/ (UNTRACKED: sandbox corpus extracted from
  priv/game/1.14d MPQs — 684 real DC6s, 6.9 MB, READ-ONLY; per-run JSONL
  reports + crosscheck binaries under run-*/)

VERIFY:
- python3 tests/glm_wave2/dc6_roundtrip_test.py
  -> Ran 15 tests ... OK
  -> dc6 roundtrip corpus: files=684 exact=679 (99.269%) decode_rejected=5
     byte_diff=0 decoded_exact_pct=100.000
  -> dc6 C cross-check: 80 files x 2 compiler(s) ['/usr/bin/cc', 'clang']
- python3 tools/dc6_encode.py roundtrip --tree \
    build/glm2-dc6-roundtrip/sandbox
  -> --- files=684 exact=679 decode_rejected=5 byte_diff=0 exact_pct=99.269
- make poc test runtime -> rc=0 (0 FAIL lines)
- python3 tools/repo_guard.py tree -> clean (0 violations)
- determinism: corpus verdicts identical across 3 reruns

STATUS: done.
- Mission bars: ≥60 real DC6s (684 across 12+ UI/sprite classes, 3
  archives); ≥95% byte-exact (99.269% corpus-wide, 100.000% of
  strictly-decodable files); every non-exact file classified with a named
  root cause (single class: patch-era overhanging-transparency encoder —
  0x2C transparent runs past declared width; one file's final scanline EOL
  lives in the 3-byte frame tail beyond `length`).
- Honesty: byte-truth for the 679 EXACT verdicts; pixel-truth = Python
  decode FNV-equal to runtime dc6.c (cc+clang) on the 80-file sample;
  Flipped=1 encoding is fixture-verified only (corpus is 100% Flipped=0);
  duplicate/shared frame pointers fixture-verified only (corpus has none);
  no palette/RGB render claims.

PROPOSALS (files I do not own):
- runtime/include/d2r/dc6.h: consider a one-line comment noting that stock
  1.14d patch-era FrontEnd UI files exist which strict decoders must reject
  (5 seen in patch_d2: 3WideButtonBlank/CurRealm/EditTextBoxWide/GWListBox/
  NarrowButtonBlank02 — overhanging-transparency class, docs/fleet/
  DC6_ROUNDTRIP.md); no code change implied — d2r_dc6_parse/decode_frame
  behavior is exactly right as-is.
- docs/research/formats.md §1: "Encoding: 1 or 2" — every one of the 684
  corpus files carries encoding=0; and the "3-byte terminator" can contain
  live RLE (final scanline EOL) in patch-era files. Worth a one-line
  correction each; happy to draft the wording for the owner.

NEXT:
- Widen the corpus toward Flipped=1 / shared-pointer strata (upgrade the
  two fixture-only rules to corpus-truth), then feed dc6_encode.py as the
  independent oracle into a DC6 writer path (e.g. a future font/atlas
  repack lane) — the encoder is already proven byte-exact on stock files.
