# status — glm2-d2glide-widen2 (wave 44, bench)

Lane: extend the D2Glide difftest family into its remaining census — the
float-hinted stratum as an explicit fp80 layer, the 3 over-400 bodies, and
the whole non-leaf/leaf pool behind w1's banded picks. LANDED.

1. **Corpus `d2glide-w2`: 176 new rows** (bar was ≥48) — the four strata
   TILE w1's remainder exactly, so with w1 the module's non-thunk census
   (217 bodies) is fully difftested: float 27 (ALL hinted bodies, 5 leaf +
   22 non-leaf, incl. the 2 over-400 float bodies `0x6f871b20`/`0x6f877f80`),
   over400 1 (`0x6f87d8d7`), nonleaf 125, leaf 23. Zero computed jumps
   remain module-wide. Sandbox reflink sha256 `042d82ff…` == priv; frozen
   Ghidra project `d2glide114b-b44` reused (6 s filtered export: 176
   bodies / 56,854 ops / 51 distinct ops); tool state identical to w1's.
2. **Verdicts: 169 VERIFIED-IDENTICAL (96.0%) / 7 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT rows / 0 DIVERGED / 0 UNSUPPORTED-OPS.**
   Per stratum: float 25/27, over400 1/1, nonleaf 122/125, leaf 21/23;
   mean pass coverage 66.4% (59 rows at 100%); 144/176 run a seed to an
   end; op coverage 51/51 in VERIFIED rows.
3. **The float stratum verified under exact software fp80** (fp80 wrapper
   lifter — `fp80-standalone` exactly where p-code has float ops): 18/27
   hinted bodies carry real float p-code; ALL 11 float op kinds exercised
   (FLOAT_ADD/SUB/MULT/DIV/EQUAL/LESS/NAN, INT2FLOAT, FLOAT2FLOAT, ROUND,
   TRUNC); **17/18 real-float rows pass**, including both over-400 float
   bodies (526/542 insns — grDrawVertexArray-class glide math). The other
   9 hinted bodies are FLD/FSTP-only movement, lifted binary64 like w1.
4. **The 7 non-pass rows, all budget-edge dead-flag (streams identical):**
   `0x6f87ae98` s1 (20,001-insn prefix), `0x6f877700` s0 (real-float row),
   `0x6f87b980` s0/s3 (16-table switch twin), `0x6f87c1e6` s0/s1,
   `0x6f87c23c` s0, `0x6f87d1e0` s0/s1/s3 (+ seed 2 RECORD-ARTIFACT: cmp
   `0x6f87d1e1` record UNSAT for its own operand images — FLAG_POLICY
   class), `0x6f87d810` s1/s3. Rerun stable ×2 (verdicts AND per-seed).
5. **Doubled-budget probe** (7 rows × 8 seeds × prefix 40001, 56 pairs):
   zero fail/flags/lift-trap anywhere; deterministic ×2; the only class
   movement is `0x6f87d810` seeds 1/3 UL → record-artifact (sub
   `0x6f87d813` UNSAT) — a second stale-record site named for the
   FLAG_POLICY/DEADFLAG owners. No comparator edit made.
6. **Delta:** the canonical refresh is concurrent to this lane — at lane
   time it measured 38 families / 3610 rows (folding d2glide-w1), by
   landing 40 families / 3760 rows; d2glide-w2 is folded by neither.
   Lane delta +176 = +169 VI / +7 UL / 0 else → 3786 (lane-time
   denominator) / 3936 (landing-time denominator). D2Glide module corpus
   41 → 217 = 100% of the non-thunk census.
7. **Gates:** lane suite 14/14 OK; harness regression 23/23 OK (no shared
   tool touched); `make poc test runtime` exit 0; `python3
   tools/repo_guard.py tree` clean.

NEXT: the D2Glide census is closed — no in-module remainder beyond the 59
thunks (excluded by family recipe). Family value now shifts to (a) the
canonical refresh folding d2glide-w2 (data-only), (b) the un-probed
PC-100x stragglers (D2Launch/D2MCPClient/D2Multi landed this wave per
roster — the module graph is near-complete), (c) the two named stale-flag
record sites (`cmp 0x6f87d1e1`, `sub 0x6f87d813`) as DEADFLAG_COMPARATOR
judge-widening specimens.
