# D2COMMON_W3 — current-lifter re-generation of the d2common-w2 corpus

Lane glm2-d2common-w3 (wave-44 bench). NOT a widening: all **977 rows**
of [D2COMMON_WIDEN2.md](D2COMMON_WIDEN2.md) (`d2common-w2`) re-run on
the LIVE lifter generation — `tools/recomp/pcodelift.py` sha256
`7d15b2ff9b3da…` (the SHR/SHL-repair lineage, post 086f5d1e/7610c85f)
reached through the predecessor's **unchanged** fp80 wrapper
(`pcodelift_fp80.py`, sha `3006113e…` byte-identical, frozen in both run
snapshots; it resolves the live lifter via sys.path). Same inputs,
read-only: `d2common-w2_pcode.jsonl` (`970016d0…`), `d2common-w2_meta.json`
(`252eeae…`), D2Common.dll reflinked into this lane's sandbox (sha
`646f0dc4…` == priv == predecessor; never moved). Chained `--exclude`
correctly absent — same family, same rows. Product = the **verdict
delta** vs the citation `d2w2-run3`.

## Result (seeds 0–3, `--prefix 20001`, ×2)

**964 V / 11 UL / 2 RA / 0 DIVERGED — IDENTICAL bucket-for-bucket to
d2w2-run3, with ZERO verdict moves across all 977 rows.** Exactly ONE
per-seed movement corpus-wide, named + classified:
`0x6fdd4940` seed 2: record-artifact (`SF: image requires 0, record
claims 1` on the `shr` record @`0x6fdd497e`) → **pass-prefix** — the
SHR-record-repair generation's intended effect (result-based SF on shr);
the row verdict stays RECORD-ARTIFACT: seeds 1,3 still fire RA on
`CF: image requires 1, record claims 0` (CF of `shr` is shift-out
based, not the result-based flag the repair reconstructs). x2: run1 vs
run2 **zero verdict AND zero per-seed moves** (fresh workdirs, same
snapshot). Wall 42 s / 41 s; snapshot lifter hash `af1cd1bf1699`
(predecessor: `f2afd8c9eddf`).

## Focus rows (the 13 non-pass rows of d2w2-run3)

- **11 UNTRIAGED-LIVENESS** (§11 dead-flag elision, budget-edge): all
  per-seed identical across generations at 20001 — `0x6fdb1520`(s013)
  `0x6fdb8100`(s23) `0x6fd9f5c0`(s0) `0x6fdb8cf0`(s1) `0x6fdca7a0`(s3)
  `0x6fd64240`(s2) `0x6fdc7f70`(s3) `0x6fddd2bc`(s0) `0x6fdafc50`(s2)
  `0x6fd9d7c0`(s123) `0x6fdca990`(s3).
- **2 RECORD-ARTIFACT** (FLAG_POLICY stale-record class): `0x6fdd4940`
  (`shr`@`0x6fdd497e`, now seeds 1,3 — was 1–3) and `0x6fd9d8a0`
  (`xor`@`0x6fd9d8af`, seed 1, fully identical).

**60001 probe of the 11 UL rows on the current lifter**
(`--only-failed --verdicts untriaged-liveness --prefix 60001`, wall
10 s): the **RA-4 reclassify to record-artifact on the SAME single
seeds/sites** root's `ra4-currentlifter` probe found — `0x6fdb8cf0` s1
(`sub`@`0x6fdb8cf4`), `0x6fdca7a0` s3 (`xor`@`0x6fdca7ca`),
`0x6fdc7f70` s3 (`and`@`0x6fdc7f9f`), `0x6fdafc50` s2
(`xor`@`0x6fdafc87`); `0x6fd9d7c0` moves seeds 1,2 to RA (`sub` at its
own entry) with seed 3 staying UL (row verdict unchanged); the other 6
are prefix-stable. **Per-seed identical to the OLD-lifter 60001 harvest
`d2w2-run4-succ` on all 11 rows** — the UL→RA reclassification map is
lifter-generation-invariant; zero seeds reach any semantic-divergence
class. Confirms [BRANCHIND_CLOSURE.md](BRANCHIND_CLOSURE.md) §"UL
re-witness harvest": RA witnesses dead-flag elision through
record-formula inconsistency (identical stream ⇒ stale dead-write
image, architecturally sound); at 20001 the RA-4 sit at §11 UL, RA
fires only at 60001.

## Reproduce

`build/glm2-d2common-w3/` — `provenance.json` (hash pins + exact
command), `delta.py` (row/seed differ), `d2w3-run{1,2}/`, `d2w3-ul60001/`,
logs, `sandbox/D2Common.dll` (reflink). Command: `run.py --funcs all
--seeds 4 --jobs 3 --cache-dir "" --prefix 20001 --pcode
<pred>/d2common-w2_pcode.jsonl --meta <pred>/d2common-w2_meta.json --pe
sandbox/D2Common.dll --workdir d2w3-run1 --lifter pcodelift_fp80.py`.
Suite: `python3 tests/glm_wave2/d2common_w3_test.py` (22 tests: 4
synthetic delta-machinery + 18 real-artifact pins, SKIP-not-fail when
build/ is pruned). Canonical denominator unchanged: no rows added —
5923/64/22 stands; d2common stays 1257 rows over 2 strata.
