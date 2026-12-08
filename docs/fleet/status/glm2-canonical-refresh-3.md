# status — glm2-canonical-refresh-3 (wave 44, native) — r2

Lane: data-only canonical refresh — same-lane r2 (the first instance
landed the 27-family refresh: fog-w1 + d2client-widen2, 2838 rows;
this instance folds everything landed since). Succession to
glm2-canonical-refresh-2 (terminal; itself succession to
glm2-canonical-refresh → glm2-canonical-corpus-report). Folds the
ELEVEN families landed since that refresh into the canonical table —
the eight from the beat's first wave (d2sound-w1 86 / d2gfx-w1 71 /
d2glide-w1 41 / d2ddraw-w1 54 / d2direct3d-w1 41 / bnclient-w1 54 /
fog-widen2 54 / d2sound-widen2 172) plus THREE whose status docs
materialized mid-beat and meet the same landed-doc + stable-runs bar
(d2lang-w1 79 / d2mcpclient-w1 79 / d2launch-w1 41). Verified
already-current from the refresh-3 fold (their frozen reports are the
cited FAMILIES rows; evidence-checked, nothing to re-fold): d2net-w1,
d2cmp-w1, d2gdi-w1, d2client-w1, fog-w1, d2client-widen2, animdata-w1,
and the gameexe-verified-sweep / deadflag-verify-all shifts.
Deliberately NOT folded (raw runs only, no landed docs):
d2common-w3 (`d2w3-run1`), d2cmp-widen2 (`d2m2-run1` only), d2multi
(runs 1-3 but no doc), d2gdi-widen2 (no build output at all).
scale.py invoked read-only (tool sha256s byte-unchanged across every
run, pinned by `test_tool_shas_recorded`); no shared file touched.
LANDED.

1. **Canonical denominator: 2838 → 3610 unique rows over 27 → 38
   families / 11 → 20 PEs** = 3418 VERIFIED-IDENTICAL + 48
   VERIFIED-DEADFLAG + 90 UNTRIAGED-LIVENESS + 37 RECORD-ARTIFACT +
   11 classified DIVERGED + 2 INCONCLUSIVE + 4 UNSUPPORTED-OPS.
   Table: `docs/fleet/CANONICAL_CORPUS_REPORT.md`. The +772 = 86 + 71
   + 41 + 54 + 41 + 54 + 54 + 172 + 79 + 79 + 41 (each family's
   newest rerun; every cited generation verified verdict-identical to
   its siblings FIRST-HAND — d2lang across runs 1-5 AND ver1-4,
   d2launch across run1-3 AND run4-r2, d2mcpclient across runs 1-3).
   Nine new PEs: D2sound, D2gfx, D2Glide, D2DDraw, D2Direct3D,
   Bnclient, D2Lang, D2MCPClient, D2Launch — the carryover finding
   (1.14d ships the 1.14b bytes unpatched) is now twenty DLLs wide.
2. **Reconciliation green (the predecessor's guard kept)**: family
   rows sum == 3610 == the deduped (module, entry) union; landed
   reports sum to 3650 with exactly THREE overlap groups (widen1∩float
   22, storm∩stormcrypto 1, d2win-w1∩widen2 17 — unchanged by this
   fold). All ELEVEN new families are suite-asserted ZERO-overlap:
   nine by PE disjointness (different DLLs; also disjoint among
   themselves), fog-widen2 and d2sound-widen2 same-PE as their w1 but
   disjoint by their frozen w1-exclusions (per-row checks: none of
   fog-widen2's 54 or d2sound-widen2's 172 entries appears in its w1
   corpus).
3. **Family-delta cross-check reconciled, not double-counted**: the
   new lanes' own published deltas each cite a same-day snapshot of
   the denominator (sibling lanes were in flight at each landing) —
   d2sound-w1 2838→2924, d2gfx 2838→2909, d2glide 2838→2879, bnclient
   2838→2892, d2ddraw 2774→2828 (base predates d2client-widen2's 64),
   d2direct3d 3144→3185 and fog-widen2 3144→3198 (shared base
   3144 = 2838+306, each predating the other), d2sound-widen2
   3239→3411, d2lang 3239→3318, d2mcpclient 3239→3318 (naming the
   disjoint union 3569 = 3239+79+79+172), d2launch 2879→2920 (base
   adds d2glide only). All subsume into 3610 with no double counting
   (permanent suite test `test_refresh4_family_delta_proposals`);
   the older refresh-era chains (2215/1308/1302, 2416/2479/2506,
   2521/2617/2573/2637) stay pinned and superseded.
4. **Verdict shape moves (all named-classified in family docs; suite
   pins each family's exact fail-entry set)**: DIVERGED 3 → 11 —
   d2lang `0x6fc44d40` and d2launch `0x6fa858d0` (both the astra
   20,000/20,001 budget-edge placement class: seed image born AT or
   opening exactly AT the prefix cut; witnessed UNTRIAGED/pass-deadflag
   at 20002/40001) and SIX d2mcpclient rows (one class,
   EMU-REP-FLAG-LEAK: the harness's Unicorn oracle leaks a CF/AF-
   clearing write across `rep movsb` while the SDM-faithful lifted TU
   keeps the cmp's CF=1 — oracle defect, zero lifted-semantics
   divergence) join fog-widen2's `0x6ff66330`. VERIFIED-DEADFLAG
   47 → 48 (d2lang's verified generation witnesses `_memset
   0x6fc47ee0`). UNSUPPORTED stays 4 (d2sound-widen2's fp80
   transcendental gap; nothing new). UNTRIAGED 52 → 90; RECORD-ARTIFACT
   28 → 37.
5. **Two same-beat doc-vs-report drifts pinned honestly (roster-62
   class)**: d2lang's prose counts 1 UL + 1 RA at the default run —
   the default reports carry 2 UL / 0 RA; the cited VERIFIED
   generation (ver4) carries 0 UL / 1 RA + 1 VD and matches the doc's
   own verdict table, so the canonical cites ver4. d2launch's delta
   table splits its 41 rows "+36 V / +5 UL / 0 D" while its own §2
   and report.json say 36 V / 4 UL / 1 classified FAIL — the
   canonical carries the report.
6. **Gates:** suite 23/23 OK (stdlib-only, deterministic,
   SKIP-not-fail); rerun byte-identical x2 (sha256 of all three
   artifacts equal across two invocations: canonical_table.md
   `e415cf54…`, canonical_report.json `24a92a9b…`,
   scale_report_all_families.md `66bf2291…`);
   `make poc test runtime` exit 0; `python3 tools/repo_guard.py tree`
   clean (no Blizzard bytes anywhere — this lane copies nothing from
   priv/game; the only build/ writes are the three regenerated
   artifacts). Shared tools byte-unchanged (run `20180a04…`, compare
   `bc4146d6…`, scale `3096995e…`, pcodelift `fc227259…`).

NEXT: the next refresh instance folds whatever lands after this beat
— d2cmp-widen2, d2multi, d2gdi-widen2 and d2common-w3 are the known
raw-only stragglers (d2common-w3's fail rows must resolve or classify
before its fold); a comparator/lifter succession that downgrades the
EMU-REP-FLAG-LEAK and placement-artifact rows (9 of the 11 DIVERGED)
is the highest-value corpus-quality move — DEADFLAG_VERIFY_ALL's
witness machinery is the proven template.
