# D2LANG_MODULE_DIFFTEST — D2Lang.dll as the difftest corpus's sixteenth module

Lane glm2-d2lang-difftest (wave-44 bench, r3 after two rate-limit deaths): the
module-agnostic differential harness pointed at D2Lang.dll (the language/localization
module: string tables, font indexes, case-mapping) beyond the corpus's fifteen other PEs:
**79 new rows** (`d2lang-w1`), a first D2Lang stratum; real PE reflinked under
`build/glm2-d2lang-difftest/sandbox/` (sha256 `d4fd2f9625bbaf74…` == priv == prepared copy).
**1.14d provenance:** no `priv/game/1.14d/` MANIFEST row and zero D2Lang patch.lst targets
in both 1.14d installers (intake.py live rescan: 1153 + 215 lines, 0 bad; DLL targets only
SmackW32/binkw32/ijl11) — a 1.14d install runs the base-install 1.14b PC-100x bytes verified
here (carryover finding, now twelve DLLs wide).

**The named export surface is the game's Unicode class.** 61 slots (ordinal base 10000,
image base 0x6fc40000), ALL code-bearing, 61 unique VAs (zero aliases); the 47 named exports
are mangled `Unicode`-class symbols — constructors, toLower/toUpper + case tables, the
str(n)cat/cmp/coll/cpy/icmp/ len/chr family, width metrics, loadSysMap — the text stack's
wide-string layer. (r2 scratch provenance.json misparsed the names as "49009".."50491";
corrected via direct export-directory walk — selection used only entry/insn/leaf facts.)
Ords 10019/10020 are census-missing DATA exports (.rdata — the storm ord-561 class,
census-backed filter), as are 2 over-400-insn ordinals. Census 237 functions / 14 thunks /
64 leaves; zero computed jumps; 3 float-hinted (excluded).

**Selection (frozen pre-run; the d2win-w1 recipe, no priors).** 79 unique bodies: ord_leaf =
ALL 32 census-leaf ordinals; ord_call = 15 banded non-leaf ordinals; small/medium/nonleaf =
12+12 leaves ≤48/≤200 + 8 non-leaves ≤200. Prepared: 79 / 25,594 ops / 38 distinct ops; 2
BRANCHIND resolved; persistent Ghidra project `d2lang114b-b62`.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **76 (96.2%)** |
| UNTRIAGED-LIVENESS (named) | 1 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 1 |
| DIVERGED — budget-edge placement artifact (named, witnessed) | 1 |
| unexplained DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf **32/32**, ord_call **15/15**, nonleaf **8/8**, small 11/12, medium
10/12; mean pass coverage 67.9% (24 rows at 100%), op coverage 38/38 distinct ops in
VERIFIED rows, 64/79 run a seed to function end. Reruns run2/run3 == run1 and ver2 == ver1
(79 verdicts AND per-seed outcomes); the r3 finalize gate re-ran fresh (run4/run5 +
ver3/ver4) — identical again: x2 both policies.

**The three non-pass rows.** `_strncpy 0x6fc44d40` (medium): seed 3 fails on a PF image born
at the 20001-insn boundary (after `inc` `0x6fc44d69`); at the doubled window (`--seeds 8
--prefix 40001`) the same seed witnesses **pass-deadflag** — probe: zero fail seeds under
BOTH policies; its seed 2 carries a proven-UNSAT `shr` record @ `0x6fc44d5d` (placement
artifact, named). `FUN_6fc49cf0`: seed 3 carries a lifted `cmp` record after `0x6fc49cf1`
UNSAT for its own operand images (PF/SF) — the FLAG_POLICY.md class. Its seeds 0-2 and
`_memset 0x6fc47ee0` seed 1 (24-insn prefix) are the budget-edge dead-flag class, upgrading
witnessed to pass-deadflag under the opt-in verified DEADFLAG policy (8 witness records per
verified probe). `_strncpy` + `_memset` are again the static-CRT body class D2Win named.

## Delta vs the canonical combined corpus

2838 (canonical 27-family table: 2707 V / 47 VD / 52 UL / 28 RA / 2 D / 2 INC) + 401
(post-canonical landed families: d2gfx 71, d2glide 41, d2sound 86, d2direct3d 41, fog-w2 54,
bnclient 54, d2ddraw 54) = 3239 combined before → **3318 after** (+79: 76 V / 1 UL / 1 RA /
1 D-named) = 3152 V / 47 VD / 78 UL / 35 RA / 4 D (all named/classified: storm ord-492,
d2common ord-10621, fog-w2, this `_strncpy` artifact) / 2 INC / 0 UO — **35 families / 18
PEs**. d2launch-w1 (41 rows) NOT folded — lane partial at write time.

Reproduce: `build/glm2-d2lang-difftest/` — census (project `d2lang114b-b62`),
`select_d2lang.py`, `scale.py prepare --name d2lang`, `run.py --funcs all --seeds 4 --jobs 3
--cache-dir "" --prefix 20001` (runs 1-5; verified wrapper `verify_deadflag.py` under
`build/venv/bin/python` — the patch dies in the system-python re-exec), probes
`d2l1-probe-all8{,-ver}`, `scale.py report`. Limitations: isolated bodies, harness stub
policy, first stratum of a 237-function module. Gates: `make poc test runtime`; `python3
tools/ repo_guard.py tree` green.
