# glm2-animdata-consumer-difftest — final report (wave 44, bench #37)

## FILES

- tests/glm_wave2/animdata_consumer_difftest_test.py (NEW; 23 stdlib
  unittests in three tiers: selection recipe + formula/rule/builder
  mirrors + doc pins never skip; lane-artifact and data-driven tiers
  SKIP-not-fail when build/glm2-animdata-consumer-difftest/ is absent;
  real tier links runtime/src/animdata.c READ-ONLY under gcc AND clang
  -std=c11 -O2 -Wall -Wextra -Werror). `--emit-fixtures <dir>` is the
  single implementation that regenerates the data-driven cases; the
  artifacts tier re-emits and compares bytes (drift guard). Standalone
  lane-test convention, not under make test/runtime.
- docs/fleet/ANIMDATA_CONSUMER_DIFFTEST.md (NEW; exactly 70 lines;
  every pinned chain address appears exactly once — enforced by test).
- docs/fleet/status/glm2-animdata-consumer-difftest.md (NEW).
- docs/fleet/outbox/glm2-animdata-consumer-difftest.md (this file).
- build/glm2-animdata-consumer-difftest/ (gitignored): sandbox Game.exe
  reflink (sha256 631066c1649c… verified == priv), frozen selection.json
  + animdata_pinned/adjacent/all_entries.txt, filtered Ghidra export
  (22 fns / 4,966 ops / 37 distinct ops, 2 BRANCHIND resolved; throwaway
  project gameexe114d-b37), prepared inputs (IAT cross-checked vs the
  frozen gameexe meta: 368/371 labels agree, 3 known IJL11 label diffs,
  VAs agree), corpus runs ad-run1/2/3, datadriven/ fixtures
  (table_image.bin + 5 case files + manifest.json), dd-* runs + reruns,
  ad_tables.md, gate logs. No shared/runtime/Makefile files touched; no
  git writes; priv/ read-only.

## VERIFY

    $ python3 tests/glm_wave2/animdata_consumer_difftest_test.py
    Ran 23 tests in 2.7s   OK
    (SelectionRecipe 3, SemanticsMirrors 5, DocPins 1, LaneArtifacts 6,
     DataDrivenArtifacts 5, RealTier 2, + 1 — all green; zero skips with
     the lane build tree and staged AnimData.d2 present)

    $ make poc test runtime ; echo exit=$?     # exit=0 (102 PASS lines)
    $ python3 tools/repo_guard.py tree         # clean (0 violations)

    Corpus: build/glm2-animdata-consumer-difftest/ad-run{1,2,3}/report.json
      22/22 pass, seeds 4, --prefix 20001, cache off; ad-run2/-run3
      reproduce run1 exactly (verdicts AND per-seed outcomes).
    Data-driven: dd-{66a8f0,66aa80-hit,66aa80-miss,62a710,66a9b0-miss}
      (+ -rerun each): every seed passes, reruns identical.

## STATUS

done — bench #37 delivered on both axes:

1. **Corpus rows (22, denominator stated).** The pinned consumer chain,
   all 10 functions the census supports — lookup 0x66a8f0, duration gate
   0x62a710, wrapper 0x66a9b0, query 0x66aa80, speed writer 0x66aa20,
   getter 0x611d20, loader 0x66a770, unit cache 0x620f00, monstats
   precompute 0x650f00, Units.cpp apply 0x623f50 — plus the 12 smallest
   census-qualifying neighbors of the three chain windows (frozen
   recipe: non-thunk, no computed jump, <= 400 insns, no float hint).
   Disjoint from all 604 landed Game.exe corpus entries. **22/22
   VERIFIED-IDENTICAL** (mean oracle coverage 74.0%, 8 fns at 100%, 16
   with a seed reaching the function end; op coverage 37/37). Zero
   DIVERGED — the default flag policy closed everything; no witness
   upgrades were needed. Combined corpus: 784 -> **806** (Game.exe
   module portion 530 -> 552). Denominator honesty: 22 of 13,048 census
   functions — a pinned-chain lane, not a module claim.

2. **Data-driven tier (the mission's special sauce).** The harness's
   `--cases` mem overlays + `--stub` pins put a REAL AnimData table
   image — loader-shaped per NTH_SEMANTICS_RE.md (header page + default
   record at +0x404, 256 bucket pointers, the real 160-byte records
   verbatim; 2,563 records from data\global\AnimData.d2, sha-pinned) —
   into lazily mapped pages, getter stub pinned to the table VA, the
   in-body strlen stub pinned to 8 (passing both AnimTbls.cpp 217/218
   fatal gates). Five focused runs, 18 seed runs per round, each rerun
   identically: dd-66a8f0 walks real buckets for 4 authored names
   (VMA1HTH duplicate -> FIRST record gi 2347 speed 256; unique hit
   L1OPHTH; lowercase uppercased in place — a real memory-delta
   discrimination; miss -> NULL; 146 strlen hits = real bucket-walk
   iterations); dd-66aa80-hit/-miss read real frames/speed/trigger bytes
   at a pinned record VA vs the 0x800/0x100 defaults; dd-62a710 pins the
   45-on-miss return + the type assert; dd-66a9b0-miss pins the
   default-record fallback (100% body coverage). Builder-vs-shipped-
   parser agreement (record identity, first-match picks, trigger scan)
   is proven over the real file by the C harness (gcc AND clang) and the
   independent Python reader.

Honest limitations: isolated bodies under the harness stub policy — the
wrapper and query see the lookup only as a pinned stub; the gate's
division tail is control-flow-dead in isolation (its frames local is
body-zeroed and a stub can never write it), so the formula is pinned at
the mirrors + NTH_SEMANTICS_RE level, not executed (consistent with the
run: the pinned stat getters 0x625500/0x625480 record 0 calls). A
null-unit gate case would spin forever under the stub policy (the
stubbed fatal helper returns; documented in the test) — replaced by a
terminating second case; one earlier dd-62a710 attempt classified
untriaged-liveness on exactly that budget cut and was redesigned before
landing. Not boot/gameplay evidence; no boot was run.

## PROPOSALS

1. docs/fleet/FLEET_WAVE44.md bench roster: mark #37 landed with the
   numbers above (22 rows / 806 combined; data-driven tier proven).
2. tools/recomp/difftest/run.py owner (no edit made): consider recording
   `cases` sha256 in report meta input_sha256 — it currently only feeds
   the cache static_key, so reports cannot self-describe which case
   fixture they ran (my manifest pins it lane-side instead).
3. runtime/src/animdata.c owner (documentation only): the landed
   d2r_animdata_find nth parameter remains parser-API surface; the game
   (now difftest-verified bodies included) consumes first-match only —
   NTH_SEMANTICS_RE.md PROPOSAL 2 stands.
4. Corpus lanes: the 0x66aa20 speed writer, 0x66a770 loader and
   0x623f50 apply bodies verified here are natural anchors for a future
   unit-cache/apply chain run with callee-contract modeling.

## NEXT

Natural follow-ons: (a) widen the data-driven tier to the loader
0x66a770 (build the table THROUGH the real loader by pinning its
allocator stubs) — the one chain function whose real input transform is
still only mirrored; (b) the COF keyframe/trigger firing path RE
(NTH_SEMANTICS_RE NEXT), now with all consumer-side bodies
difftest-verified; (c) bench-style widening of the 66a/62a neighborhoods
beyond the 22-row frozen selection (34 qualifying neighbors remain).
