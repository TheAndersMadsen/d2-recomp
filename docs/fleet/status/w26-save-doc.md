# w26-save-doc

STATUS: done — docs/reversing/D2S.md updated; links and symbols verified.
Doc-only task; no runtime, test, build or registration changes.

## What changed (docs/reversing/D2S.md only)

1. "335-byte initial-save format remains unsupported" is now qualified as
   **full-parser** scope: below 765 bytes `d2r_d2s_parse`/`d2r_d2s_parse_ex`/
   `d2r_d2s_verify` return `D2R_D2S_ERR_ARG` (runtime/src/d2s.c), so no full
   save or reload of such files is claimed. `D2R_D2S_HEADER_SIZE` 765 minimum
   unchanged.
2. Linked the completed w24 inspector: `d2r_d2s_initial_inspect`
   (runtime/src/d2s_initial.c,
   [D2S_INITIAL.md](../../reversing/D2S_INITIAL.md)) with its
   envelope scope and length states (`D2R_D2S_INITIAL_INCOMPLETE` at exactly
   335, `D2R_D2S_INITIAL_BODY_UNCHECKED` at 765+ with body unchecked), and
   stated explicitly that successful inspection is envelope/header evidence
   only — never full-save acceptance or reloadability (per
   runtime/include/d2r/d2s_initial.h "NEVER full-save acceptance" and the w24
   765-byte-fixture-passes-inspect / fails-strict-parse evidence).
3. Failure contracts stated per the actual public APIs: the inspector
   allocates nothing and zeroes `out` on error (d2s_initial.h); a failed full
   parse leaves `*doc` freeable with `d2r_d2s_free()` and possibly partially
   populated — gate on the return code and always free (d2s.h "On failure
   *doc is always left freeable"; w25 SAVE_BOUNDARY_RESULTS.md "freeable,
   potentially partially populated document", 1643 retained partial failures
   cleaned per lane).
4. API-guarantees bullet sharpened with the same partial-allocation caveat,
   linking [SAVE_BOUNDARY_RESULTS.md](../SAVE_BOUNDARY_RESULTS.md).

All inherited updates preserved: Wave20 policy paragraph, 113-check note,
199 save-check counts (4 mentions), itemdb 119/139 counts, frozen/historical
reproduction commands, digest-mode note and out-of-scope limits unchanged.

## VERIFY (executed 2026-10-07, log: build/w26-save-doc/verify-vzd3nq/verify.log)

```text
link targets from docs/reversing/D2S.md:
OK   ../fleet/SAVE_BOUNDARY_RESULTS.md
OK   D2S_INITIAL.md
symbols cited exist in source:
D2R_D2S_HEADER_SIZE, D2R_D2S_ERR_ARG, d2r_d2s_free, d2r_d2s_parse_ex
  -> runtime/include/d2r/d2s.h + runtime/src/d2s.c
d2r_d2s_initial_inspect, D2R_D2S_INITIAL_INCOMPLETE,
D2R_D2S_INITIAL_BODY_UNCHECKED
  -> runtime/include/d2r/d2s_initial.h + runtime/src/d2s_initial.c
     + tests/astra_wave24/d2s_initial_test.c
test count "199" preserved at 4 locations in docs/reversing/D2S.md
```

Sources read: docs/FLEET.md, docs/fleet/README.md, FLEET_WAVE24/25/26,
docs/fleet/status/w25-save-boundaries.md, docs/fleet/SAVE_BOUNDARY_RESULTS.md,
docs/reversing/D2S_INITIAL.md, runtime/include/d2r/d2s.h,
runtime/include/d2r/d2s_initial.h, runtime/src/d2s.c (verify/parse guards),
tests/astra_wave24/d2s_initial_test.c, w24-initial-save status/outbox.
No AGENTS.md found.

READY TO COMMIT (exact paths):
- docs/reversing/D2S.md
- docs/fleet/status/w26-save-doc.md
- docs/fleet/outbox/w26-save-doc.md

Orchestrator verify: open docs/reversing/D2S.md, check the two edits
(API-guarantees bullet; Verification paragraph) and that both markdown links
resolve (`test -f docs/reversing/D2S_INITIAL.md docs/fleet/SAVE_BOUNDARY_RESULTS.md`).
No code to rebuild; `make poc test runtime` ownership unaffected.

Limits: documentation corrections only. No runtime/test changes, no new
checks, no aggregate or canonical build, no real-save claim, no git writes.
docs/reversing/D2S.md is untracked inherited work (`??` in git status);
edits were additive to that on-disk state.
