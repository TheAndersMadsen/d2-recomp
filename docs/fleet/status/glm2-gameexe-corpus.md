# status — glm2-gameexe-corpus (wave 44)

Lane: extend the differential corpus to its 4th module — the actual
recomp target, the 1.14d Game.exe monolith (see
[GAMEEXE_CORPUS.md](../../reversing/GAMEEXE_CORPUS.md)).

## State: DONE

- 24 leaf functions selected from a 13,048-function census (census mode
  in `tools/ghidra/export_pcode.py`, banding selection in
  `tools/recomp/difftest/scale.py select`), exported filtered in 3
  batches (no whole-binary dump), prepared (24/24 p-code leaves), and
  verified with the unmodified harness (seeds 0–3, jobs 3).
- Verdicts: 19 VERIFIED-IDENTICAL, 3 UNTRIAGED-LIVENESS (`__chkstk`
  dead-flag family), 1 UNSUPPORTED-OPS (#DE pairing string gap in
  compare.py — proposal), 1 DIVERGED-FLAGS (imul-undefined SF masked
  behind a benign elision — proposal). 0 DIVERGED.
- 4-module roll-up: **102 functions / 96 verified / 4 untriaged-liveness
  / 1 diverged-flags / 1 unsupported-ops; op coverage 100% x 4 modules**.
- New fast machinery tests: tests/glm_wave2/gameexe_corpus_test.py
  (selection reduction, batched-export merge, 4-module report roll-up;
  synthetic fixtures only — the corpus run is opt-in).
- Ghidra throwaway project `/tmp/opencode/ghidra-keep/gameexe114d-g44`
  cleaned up at lane close; all Blizzard-derived artifacts under
  gitignored `build/glm2-gameexe-corpus/`.

## Integrity note (for the manifest owner)

`priv/manifest.json` says `game/1.14d/Game.exe` is sha256
`f860b412…` at 3,618,792 B; the on-disk file hashes `631066c1…` at the
same size and agrees with `priv/game/1.14d/MANIFEST.txt`. The corpus
used the on-disk bytes (recorded in prepare.json/report.json). Reconcile
the top-level manifest entry.
