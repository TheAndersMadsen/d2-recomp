# status — glm2-gameexe-verified-sweep (wave-44 bench #56)

Lane: sweep the 31 canonical gameexe-side budget-edge rows (dsetup
`__chkstk`, gameexe114d corpus 3, float 3, widen1–4 27 report-level)
under the opt-in `verified` DEADFLAG policy; canonical succession edit
for the gameexe family rows.

STATE: **LANDED** (2026-10-09).

- 25 unique rows converted to VERIFIED-DEADFLAG on 56 witness records
  (28 report-level — widen1 re-proves the 3 float-owned overlap rows);
  6 rows honestly refold to RECORD-ARTIFACT (proven-UNSAT record seed,
  max-RANK 2.5 > 2.25, budget-edge seeds witnessed); default controls
  reproduce the frozen canonical reports per-seed on all 474 rows;
  verified reruns stable ×2; no Blizzard bytes in git; no git writes.
- Canonical succession edit landed: CANONICAL_TOTALS VD 22 → 47,
  UL 51 → 20, RA 16 → 22 (rows 2349 unchanged); 7 gameexe FAMILIES
  entries repointed to this sweep's verified reports; canonical suite
  20/20 OK, this lane's suite 12/12 OK.

Evidence: docs/fleet/GAMEEXE_VERIFIED_SWEEP.md (≤70 lines, per-row
table); scratch + witness jsonl under build/glm2-gameexe-verified-sweep/
(gitignored; hashes in the doc are the provenance).
