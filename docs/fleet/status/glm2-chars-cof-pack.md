# status — glm2-chars-cof-pack

- Lane: characterize `data\global\chars_cof.d2` (d2exp.mpq, 1,278,822 B)
  and complete the 1.14d animation-metadata map.
- State: DONE 2026-10-08.
- Suite: `tests/glm_wave2/chars_cof_pack_test.py` — 13 tests, OK
  (6.3 s), SKIP-safe when the 1.14d MPQs are absent; truth tier never
  skips (authored fixtures, gcc+clang).
- Verdict: the pack is a custom non-MPQ container of 754 complete COF
  images (record magic ffffffff / zero / size / 7-char name / body
  magic ffffffff / COF), walking exactly to EOF. All 524 d2char.mpq
  class COFs are byte-identical inside it; the 230 extras are ai/dz
  rigs with no AnimData support. C-vs-Python (shipped cof.c vs
  independent reader) agree on every field of all 754 records.
- Evidence: build/glm2-chars-cof-pack/run-*/ (manifest + summary +
  facts; facts sha256 ec75700f…196f identical across gcc/clang/fresh
  rerun). Doc: docs/fleet/CHARS_COF_PACK.md.
- Gates: `make poc test runtime` exit 0; `tools/repo_guard.py tree`
  clean; no git writes; no game bytes in tracked files.
