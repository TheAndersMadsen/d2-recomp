# status — glm2-d2common-w3 (wave 44, bench)

Lane: the FULL current-lifter re-generation of the d2common-w2 corpus
(977 rows) — a re-verification generation, not a widening. Product =
the verdict delta vs the predecessor citation `d2w2-run3`. LANDED.

1. **Re-generation executed exactly as briefed.** All 977 rows re-run
   on the LIVE lifter generation (`tools/recomp/pcodelift.py` sha256
   `7d15b2ff9b3da…`, the SHR/SHL-repair lineage) via the predecessor's
   byte-identical fp80 wrapper (`3006113e…`, frozen in both run
   snapshots). Same inputs read-only (pcode `970016d0…`, meta
   `252eeae…`), D2Common.dll reflinked into this lane's sandbox (sha
   `646f0dc4…` == priv == predecessor, never moved). Seeds 0–3, base 0,
   `--prefix 20001`, jobs 3, `--cache-dir ""`. No chained `--exclude`
   (same family, same rows). Wall 42 s + 41 s.
2. **Delta: ZERO verdict moves across all 977 rows** — bucket table
   identical to d2w2-run3: **964 V / 11 UL / 2 RA / 0 DIVERGED**. The
   single per-seed movement corpus-wide is named + classified:
   `0x6fdd4940` seed 2 RA (SF-record UNSAT on the `shr`
   @`0x6fdd497e`) → pass-prefix — the SHR-record-repair generation's
   intended effect; the row verdict stays RA (seeds 1,3 fire on CF,
   which the result-based repair does not reconstruct). No red flags,
   nothing folded.
3. **x2 stable**: d2w3-run2 == d2w3-run1 on all 977 verdicts AND all
   per-seed outcomes (fresh workdir, same snapshot).
4. **Focus rows verified**: the 11 UL + 2 RA rows of d2w2-run3 are
   per-seed identical at 20001 (except the one named movement). The
   60001 probe (`--only-failed --verdicts untriaged-liveness`) on the
   current lifter: RA-4 reclassify to RA on the same single seeds/sites
   root's `ra4-currentlifter` found; `0x6fd9d7c0` partial (2 seeds RA,
   row stays UL); 6 prefix-stable; per-seed identical to the old-lifter
   harvest `d2w2-run4-succ` — the reclassification map is
   generation-invariant. Zero seeds reach any semantic-divergence
   class. Confirms BRANCHIND_CLOSURE.md's RA characterization.

Canonical denominator unchanged (no rows added): 5923/64/22 stands;
d2common family stays 1257 rows over 2 strata. Suite:
`python3 tests/glm_wave2/d2common_w3_test.py` (22 tests, SKIP-not-fail
when build/ is pruned). Gates: `make poc test runtime` exit 0;
`python3 tools/repo_guard.py tree` clean. No git writes, no boot,
shared tools read-only all lane.
