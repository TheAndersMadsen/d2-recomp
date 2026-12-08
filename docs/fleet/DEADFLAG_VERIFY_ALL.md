# DEADFLAG_VERIFY_ALL — every known budget-edge row under the verified policy

Lane glm2-deadflag-verify-all (wave-44 bench #36): the deadflag-comparator
lever (docs/fleet/DEADFLAG_COMPARATOR.md) applied to EVERY known budget-edge
row across all modules — the opt-in `verified` DEADFLAG policy via the
documented comparator argument (`compare.prefix_check(..., deadflag=
"verified")`; run.py/compare.py/scale.py untouched). 18 runs: six corpora x
{default control, verified, verified rerun} + the storm-widen2 8-seed probe
under verified. Sandbox reflinks under `build/glm2-deadflag-verify-all/`
(Storm.dll `602dcd19…`==priv, D2Game.dll `a9f8f9c0…`==priv, 1.14d Game.exe
`631066c1…`==priv, fp80 wrapper `3006113ef6…`); lifter `fc227259df26…` ==
every frozen storm/d2game round. Round recipes byte-for-byte (seeds 0-3,
jobs 3, cache off, `--prefix 20001`; probe `--seeds 8`).

## Per-row result (module, row, default → verified per-seed, witnesses, upgraded)

| module | row | default per-seed | verified per-seed | wit | VERIFIED-DEADFLAG |
|---|---|---|---|---|---|
| storm-widen1 | `0x6ffb1330` | seed0 UL | seed0 PD | 1 | **yes** |
| storm-widen1 | `0x6ffb82c0` | seed1 UL | seed1 PD | 1 | **yes** |
| storm-widen1 | `0x6ffbccb0` | seed0 UL | seed0 PD | 1 | **yes** |
| storm-widen1 | `0x6ffdfbc0` | seeds 0/1/3 UL | all three PD | 3 | **yes** |
| storm-widen1 | `0x6ffcbe20` | seed0 RA, seed2 UL | seed0 RA, seed2 PD | 1 | no — RECORD-ARTIFACT (proven UNSAT seed; see fold note) |
| storm-widen2 | ord 537 `0x6ffd7810` | seed1 UL | seed1 PD | 1 | **yes** |
| storm-widen2 | ord 540 `0x6ffd8680` | seeds 1/2/3 UL | all three PD | 3 | **yes** |
| storm-widen2 | ord 529 `0x6ffd8400` | seeds 1/3 UL | both PD | 2 | **yes** |
| storm-widen2 | ord 643 `0x6ffb4cf0` | seeds 2/3 UL | both PD | 2 | **yes** |
| d2game-w1 | `0x6fce5940` | seed2 UL | seed2 PD | 1 | **yes** |
| d2game-w1 | `0x6fcbaaa0` | seed1 RA, seed3 UL | seed1 RA, seed3 PD | 1 | no — RECORD-ARTIFACT (proven UNSAT seed) |
| d2game-widen2 | `0x6fc69ef0` | seeds 1/3 UL | both PD | 2 | **yes** |
| d2game-widen2 | `0x6fd252f0` | seed3 UL | seed3 PD | 1 | **yes** |
| widen5 (r5, re-assert) | 7 rows `0x00410c40`…`0x006b1e30` | 7×UL | 7×PD | 9 | **yes** (re-asserted) |
| widen6 (r6, re-assert) | 4 rows `0x0042b660`…`0x006b1dc0` | 4×UL | 4×PD | 6 | **yes** (re-asserted) |

PD = pass-deadflag (witnessed: first_index > 0, identical pc/GPR/write/call
stream, constant images). 35 witness records frozen per verified run
(`witness_data.jsonl`); **13 new conversions + 11 re-asserted = 22
VERIFIED-DEADFLAG rows**; 2 rows honestly NOT converted. Fold note: rows
holding a FLAG_POLICY-proven UNSAT record seed fold by max-RANK
(record-artifact 2.5 > pass-deadflag 2.25) to RECORD-ARTIFACT under the
verified policy — nothing was forced; their budget-edge seeds verified with
witnesses, their record seeds stay unverified.

## Regression + delta

- Default controls reproduce the frozen round reports per-seed on ALL 435
  rows (62+67+57+57+96+96); storm ord-492 DIVERGED and every
  record-artifact/inconclusive row untouched under BOTH policies; reruns
  stable x2 (verdicts, per-seed, canonical witness sets); fresh r5/r6
  witness records byte-equal the comparator lane's frozen 15.
- Probe (storm-widen2 non-pass rows, 8 seeds, verified): 13 witnessed PD
  seeds; ords 537/540/529 row-level PD; ord 643 + ord 640 honestly
  RECORD-ARTIFACT (UNSAT seeds at the doubled window).

| scope | rows | before V/UL/RA/INC/D/UO | after V/VD/UL/RA/INC/D/UO |
|---|---|---|---|
| 784-row combined corpus | 784 | 718/47/4/–/10/4 | 718/**14**/31/6/1/10/4 |
| storm-widen2+3 (Storm-module accounting) | 79 | 74/4/1/–/–/– | 74/**4**/0/1/–/– |
| widen6 (round-6 corpus, outside the 784 roll-up) | 96 | 92/4/–/–/–/– | 92/**4**/0/–/–/– |
| full landed universe | **959** | 884/55/5/1/10/4 | 884/**22**/31/7/1/10/4 |

Remaining budget-edge rows (NOT in this sweep's target list, untouched):
31 untriaged rows in the gameexe corpora (dsetup `__chkstk`, gameexe114d,
widen1–4, float) — same one-command recipe applies (NEXT).

Verify: `python3 tests/glm_wave2/deadflag_verify_all_test.py` (11 tests,
SKIP-not-fail when build/ pruned); rerun recipe in the lane outbox.
`make poc test runtime`, `repo_guard.py tree` — green at lane close.
