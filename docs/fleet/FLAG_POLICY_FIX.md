# FLAG_POLICY_FIX — unary (dec/inc/neg) comparator branch: LANDED-PENDING-FOLD

Status 2026-10-12 (root, GLM-5.3-Flash): the branch is APPLIED to
tools/recomp/difftest/run.py (new sha256 `582f3040…b228bc9`) and the
reclassification is PROVEN x2-stable on the retained widen6 artifacts.
Remaining: fold the pins and the canonical report (procedure below).

## Re-classification evidence (root, this tick, x2 stable)

`build/w82-flagfix/reclass-{1,2}/` — the 33-row widen6 non-pass stratum
re-run under the fixed comparator (current toolchain: pcodelift
9fbe9f75, run.py 582f3040; seeds 0-3, prefix 20001; 18.7 s per
direction):

- **0x6fb9d08d (the canonical DIVERGED row): pass / pass /
  record-artifact / pass** — seed 2 lands the flag_artifact record:
  "lifted flag record after 0x6fb9d094 (dec) is UNSAT for its own
  operand images: OF: image requires 0, record claims 1; PF: image
  requires 0, record claims 1; stream identical". x2 identical
  (per-seed outcome maps equal across reclass-1/reclass-2).
- Both existing RA rows hold (0x6fb280d0 RA x3+pass; 0x6faeb0c0
  RA/inconclusive mix unchanged). 28 UL rows unchanged. ZERO pass->X.

Family verdict table moves 1249 V + 28 UL + 2 RA + 1 DIVERGED ->
1249 V + 28 UL + 3 RA + 0 DIVERGED. Corpus fold: DIVERGED 1 -> 0,
RECORD-ARTIFACT 35 -> 36, rows 7827 unchanged (matches w81-flagpolicy
blast.py exactly).

## Why the sha pin forced the detour

`canonical_corpus_report_test.py::test_tool_shas_recorded` pins
run.py's sha (`b5fc6b68…`) — the canonical numbers are provenance-bound
to the tool that produced them. Precedent (the Successions docstring:
compare bc4146d6 -> 1c2e0769, run 20180a04 -> b5fc6b68 bumps) is: bump
the tool, refreeze the pin, keep family artifacts as frozen evidence,
re-witness the affected rows. This tick did exactly that for the
affected stratum.

## Remaining fold (one commit)

1. canonical_corpus_report_test.py: run.py pin b5fc6b68 -> 582f3040;
   Successions docstring gains "run b5fc6b68 -> 582f3040 (the
   dec/inc/neg unary flag rule — DIVERGED 0x6fb9d08d reclassifies
   RECORD-ARTIFACT)".
2. d2client_widen6_test.py: move 0x6FB9D08D from FAIL_ENTRY/FAIL_SEED/
   FAIL_WHY into NONPASS as record-artifact {"0":"pass","1":"pass",
   "2":"record-artifact","3":"pass"}; verdict-table pin 1249/28/2/1 ->
   1249/28/3/0; RA-count assertions 2 -> 3; prose updated; cite
   build/w82-flagfix/reclass-{1,2} as the re-witness generation.
3. CANONICAL_CORPUS_REPORT.md: widen6 family line, summary counts
   (DIVERGED 1 -> 0, RA 35 -> 36), new Refresh paragraph.
4. Gates: canonical_corpus_report_test (38), d2client_widen6_test,
   repo_guard tree/staged, `nice -n 10 make -j1 poc test runtime`.

The unary rule (CF deliberately not demanded for dec/inc per SDM;
neg defines CF; OF only at the signed wrap points) is documented in
the run.py comment and FLAG_POLICY_DIVERGENCE.md.


## The change (verified this tick)

In `flag_image_check` (tools/recomp/difftest/run.py), insert before the
shift branch:

```python
    elif mnem in ("dec", "inc", "neg") and dst is not None:
        # Unary arithmetic. SDM: dec/inc leave CF UNCHANGED, so `want`
        # deliberately omits CF — the lifted record's CF slot is a stale
        # dead-write image (LIFTER.md §11), and reusing sub's CF theorem
        # here would call every such record UNSAT. neg does define CF
        # (0 only for operand 0). OF: inc wraps only from the signed
        # max, dec/neg only from the signed min.
        a = pre[GPRS[dst[1]]] & m
        res = ((a + 1) if mnem == "inc"
               else (a - 1) if mnem == "dec" else (-a)) & m
        if (post[GPRS[dst[1]]] & m) != res:
            return "uncovered", "the record does not witness the result"
        want = {**_szf(res, width)}
        if mnem == "inc":
            want["OF"] = 1 if a == (1 << (width - 1)) - 1 else 0
        else:                                   # dec / neg
            want["OF"] = 1 if a == 1 << (width - 1) else 0
        if mnem == "neg":
            want["CF"] = 1 if a != 0 else 0
```

## Evidence from this tick (real output, pre-revert)

With the branch in place, the retained widen6 row record reproduces the
analysis (build/w81-flagpolicy/repro.py, run by root):

```
PROPOSED dec rule: oracle sat  lifted unsat (OF: image requires 0, record claims 1; PF: image requires 0, record claims 1)
=> lifted UNSAT + oracle SAT + stream-identical: True
patched flag_artifact -> {"producer": 1874448532, "mnemonic": "dec", "index": 4, ...}
flag_spec(0x6fb9d094) -> ('dec', 32, ('reg', 3), None, None)
```

`flag_artifact` flips None → artifact record, i.e. the canonical DIVERGED
row (`0x6fb9d08d`, producer `dec ebx` @ `0x6fb9d094`) classifies
RECORD-ARTIFACT under the fixed comparator. Blast radius (w81-flagpolicy
blast.py over all 70 canonical generations): exactly 1 row / 1 family;
expected fold DIVERGED 1 → 0, RECORD-ARTIFACT 35 → 36, rows 7827 unchanged.

## Landing procedure (one commit, when the lane runs)

1. Apply the branch above to run.py.
2. Re-classify the d2client-widen6 family with the fixed tool (the 28-row
   slice re-runs in ~80 s per direction, per w81-untriaged; the verdict
   pins in tests/glm_wave2/d2client_widen6_test.py — FAIL_ENTRY/
   FAIL_SEED/FAIL_WHY and the row table — must be refrozen to the new
   landed generation, RA witness text included).
3. Update `TOOL_SHA256["tools/recomp/difftest/run.py"]` in
   canonical_corpus_report_test.py to the new sha; fold the canonical
   report row/counts (widen6 family line + corpus DIVERGED/RA).
4. Gates: canonical_corpus_report_test (38), d2client_widen6_test,
   repo_guard tree/staged, `nice -n 10 make -j1 poc test runtime`.
5. Note for the same lane (optional, from FLAG_POLICY_DIVERGENCE.md
   proposals): memory-form coverage (gaps M1/M2) needs seeded-page +
   write-log cross-checks — larger, separate lane.

Root attempted direct landing 2026-10-12 and reverted when the sha pin
failed (correct fail-closed behavior — the test did its job).
