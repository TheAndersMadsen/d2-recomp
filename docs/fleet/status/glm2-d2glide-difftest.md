# status — glm2-d2glide-difftest (wave 44, bench)

Lane: point the module-agnostic difftest harness at D2Glide.dll (the 3dfx
Glide passthrough renderer — texture/vertex/grDraw* helpers) — the roster's
FOURTEENTH module family, the corpus's 12th distinct PE. LANDED.

1. **Corpus `d2glide-w1`: 41 new rows** on the real D2Glide.dll 1.14b
   PC-100x (sandbox reflink, sha256 `042d82ff…` == priv, 94,264 B) —
   module facts: image base 0x6f870000, ordinal base 10000, **exactly ONE
   export slot** (ord 10000 → `0x6f871000`, a 2-insn census leaf), zero
   named exports, zero aliases, zero census-missing ordinals — the
   smallest ordinal surface in the corpus (D2Gdi had 4). Behind the shell
   the DLL statically links the 3dfx Glide 3.x runtime: Ghidra FunctionID
   names 36 gr*/gu* census bodies. Census 276 functions / 59 thunks / 53
   non-thunk leaves (Ghidra persistent project `d2glide114b-b44`); 27
   float-hinted bodies kept OUT of every stratum (no-float w1 rule); zero
   computed jumps; 3 bodies over 400 insns. Five strata, frozen pre-run,
   no priors (the d2gdi-w1 exhaustive-ordinal recipe + the sizing note
   pushed further): ord_leaf 1 (exhaustive), ord_call 0 (empty pool),
   small 12 / medium 12, nonleaf 16 (raised 8 → 16 so a 1-ordinal module
   clears the ≥40-row bar: 1+0+12+12+16). Prepared 41 bodies / 17,272 ops
   / 37 distinct ops; 0 BRANCHIND; 143 imports validated.
2. **Verdicts: 38 VERIFIED-IDENTICAL (92.7%) / 3 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT / 0 DIVERGED / 0 UNSUPPORTED-OPS.** Per
   stratum: ord_leaf 1/1, small 11/12, medium 11/12, nonleaf 15/16.
   Op-type coverage 100% (37/37 distinct ops in VERIFIED rows); mean pass
   coverage 65.5% (10 rows at 100%); 31/41 run a seed to function end.
   Static-CRT verified: `_strlen`, `_strchr` (the banded picks also took
   `_memset`/`_strncpy`, the same CRT pair D2Win and Fog saw budget-edge —
   third module wide).
3. **The 3 non-pass rows, all named budget-edge dead-flag rows
   (LIFTER.md §11; pc/register/write/call streams identical).**
   `_strncpy 0x6f87d2a0` (medium): seeds 1/2, OF/PF/SF/ZF then +CF
   prefixes; seeds 0/3 pass. `_memset 0x6f87c810` (small): seed 0 a
   37-insn window, seed 3 a 24-insn window (CF/PF/SF/ZF); seeds 1/2 pass.
   `0x6f8771d0` (nonleaf): seed 0, CF/SF/ZF; seeds 1/2/3 pass.
4. **Doubled-budget probe (24 seed pairs, 8 seeds × prefix 40001), with
   one honest finding:** zero flags/lift-trap seeds anywhere, and the
   probe is deterministic ×2 — but `_strncpy` seed 1 EXITS its class: a
   PF-image divergence right after `0x6f87d2c6` (insn 15 of the body, the
   POPCOUNT parity op) that the pinned-20001 comparator classifies as
   elided-dead. Streams identical up to that point; the classified
   budget-edge boundary moved with the prefix, not with the seed.
   `_memset` gains 2 more UL seeds (4/5, 24-insn windows); `0x6f8771d0`
   stays exactly 1 UL seed. Named as a comparator-boundary specimen for
   the FLAG_POLICY/DEADFLAG owners — no comparator edit made or proposed
   beyond the note.
5. **1.14d provenance (pre-run, pinned):** no D2Glide.dll MANIFEST row;
   both 1.14d patch installers carry zero D2Glide patch.lst targets
   (intake.py scan: 1153 + 215 lines, 0 bad) — a 1.14d install runs the
   base-install 1.14b PC-100x bytes verified here (the carryover finding,
   now ten modules wide: storm, d2game, d2common, d2win, d2client, d2cmp,
   d2net, d2gdi, fog, d2glide).
6. **Delta vs the canonical combined corpus:** canonical 2678 (25-family
   refresh-2) + landed d2client-widen2 64 + landed fog-w1 96 = 2838
   combined before; +41 → **2879 combined after** (2745 V / 47 VD / 55
   UNTRI / 28 RA / 2 D classified / 2 INC / 0 UNSUP). D2Glide module
   corpus 0 → 41; module graph 12 PEs. canonical-refresh-3 was in flight
   at lane time and is NOT folded.
7. **Gates:** suite 18/18 OK; harness regression 23/23 OK (no shared tool
   touched); `make poc test runtime` exit 0; `python3 tools/repo_guard.py
   tree` clean (sandbox bytes gitignored).

NEXT: a `d2glide-widen2` if the family continues: the 27 float-hinted
bodies are the natural explicit fp80 float stratum (glide vertex/texture
math — the d2common-widen2 recipe), plus the ≥200-insn tail (3 bodies over
400 insns) and the 176-row non-leaf census pool beyond the 16 banded picks.
