# RESEARCH: ThePhrozenKeep/D2MOO — 1.14d coverage and reuse audit (2026-10-13)

Audited against the verified corpus (RECOMP_STATE.md: 7,827 classified rows, 70
families; 21 PEs per the report's reconciliation block, 22 counting the
D2VidTst PE added by `d2vidtst-w1`). Research only: no corpus or code changes.

## Cite this snapshot

- Repo: https://github.com/ThePhrozenKeep/D2MOO ("Diablo II Method and Ordinal
  Overhaul"), created 2020-12-25, still active (pushed 2026-10-13).
- Commit audited: **`0c0bbd1e6bef9181a3da1c046523af622a925416`** (master HEAD,
  2026-10-13, merge of PR #240; tree `771ad899`). Shallow clone kept at
  `/tmp/opencode/d2moo` (ephemeral — the facts below were extracted from it).
- Their own version statement (README "Versions"): **"The project is currently
  based on the 1.10f version of the game."** CMake confirms: cache var
  `D2MOO_ORDINALS_VERSION "1.10f"`, all `definitions/*.1.10f.def` ordinal
  tables, patch dirs `D2.Detours.patches/1.10f/` and `1.14d/`.
- Branches: master (protected), testing, Profiling. No per-version branches.

## 1. What D2MOO covers for 1.14d specifically

### 1.1 The baseline is 1.10f, not 1.14d — with a thin, real 1.14d layer

D2MOO's reconstruction targets and ordinals are 1.10f. Everything below is the
COMPLETE set of 1.14d-specific knowledge in the audited commit:

1. **A 1.14d patch directory with exactly one module**: `D2.Detours.patches/
   1.14d/` contains only `D2Debugger.patch.cpp/.rc` — their in-repo ImGui
   debugger (source/D2Debugger, 7,348 lines), not game reconstruction. It hooks
   ONE 1.14d Game.exe function: `0x52D870 - 0x400000` (RVA) =
   `GAME_UpdateProgress_WithDebugger` (function replace with original kept).
2. **Monolith awareness**: `D2CommonDefinitions/include/D2BuildInformation.h`
   defines `D2_IS_MONOLITHIC TRUE` with the comment "Everything is linked
   statically since 1.14a"; root CMakeLists disables shared-lib builds when
   `D2MOO_ORDINALS_VERSION >= 1.14` — the framework anticipates a 1.14 mode
   that has no data yet.
3. **94 per-function `//1.14d: 0xVA` annotations** (93 unique Game.exe VAs):
   58 in source/D2Game, 35 in source/D2Common, 1 in source/D2Hell. These are
   monolith addresses (D2Game-area ≈ 0x4E2000–0x5FD000, D2Common-area ≈
   0x623000–0x746000). Many also carry the 1.10f `D2Game.0x6FCxxxxx`/
   `D2Common.0x6FDxxxxx` origin, so they double as a 1.10f→1.14d name/anchor
   map for ~90 named functions (AI incl. AiBaal ubers, MONSTER spawn/region/
   mode, QUESTS A1Q4 cow line, SKILLS sorc/monst/item, UNIT dmg, EVENTS,
   CLIENTS; D2Common DRLG maze/outdoors/room-tile, Path, Collision, Skills,
   ItemMods, Units, HoradricCube).
4. **45 source files carry `1.13c` annotations**, a few with full per-version
   tables `1.10 / 1.13c / 1.14c` (e.g. D2Lang `D2StrTable.cpp`:
   `STRTABLE_GetLanguage` = `D2Lang.0x6FC13DF0` @1.10 / `0x6FC09290` @1.13c /
   `Game.0x00522610` @1.14c). Note **1.14c ≠ 1.14d**: treat those VAs as
   hypotheses to re-derive on 1.14d per SCHEDULER_PROMPT §1.
5. **No 1.14d ordinal tables, no 1.14d import/export maps, no 1.14d struct
   size asserts** (their `statictests/*_staticchecks.cpp` pin sizes per
   1.10f/1.13c, e.g. `sizeof(D2ClientStrc) == 0x510` @1.10f / `0x518` @1.13c).

### 1.2 What D2MOO reconstructs (module inventory, audited commit)

Source modules with actual reconstruction, by size (lines in .cpp/.h):

| D2MOO module | files | lines | substance |
|---|---|---|---|
| D2Game | 216 | 157,423 | largest tree: AI (incl. AiBaal uber quests), MONSTER spawn/region/mode, QUESTS per act, SKILLS, UNIT, PLAYER, EVENTS, CLIENTS, GAME — all anchored at 1.10f |
| D2Common | 155 | 94,377 | DRLG, Path, Collision, Items/Mods, Monsters, Skills, Units, DataTbls; the only drop-in-capable replacement DLL (1.10f) per README |
| D2Win | 41 | 14,188 | UI layer |
| D2Debugger | 8 | 7,348 | their own tool (not game code) |
| D2CommonDefinitions | 10 | 3,461 | shared types/structs |
| D2Gfx | 15 | 3,066 | graphics plumbing |
| D2Lang | 13 | 2,546 | string table + Unicode |
| Fog | 28 | 1,836 | Calc (the .txt formula VM), Mem, String, QServer, Excel, BitManip |
| D2Net | 8 | 1,724 | packet layer |
| Game | 3 | 958 | their own launcher main (D2.ini), NOT a Game.exe reconstruction |
| Storm | 4 | 1,203 | headers + `Storm.1.10f.def`; `Storm.cpp` has stubs only |
| D2Hell | 8 | 717 | archive/CRC helpers (auxiliary module, not a retail DLL) |
| D2CMP | 39 | 457 | tile/collision subsystem fragments only |
| D2Sound | 3 | 56 | empty shell |
| D2MCPClient | 3 | 32 | empty shell |

1.10f ordinal inventories maintained as `.def` files (exports counted from the
audited commit): D2Common 1,173 · Fog 266 · Storm 363 · D2Win 210 · D2Gfx 84 ·
D2Game 61 · D2Net 42 · D2CMP 26 · D2Sound 12 · D2Lang 9 · D2MCPClient 3
(+ a `D2CMP.1.07.debug.def`).

Implementation status in their patch tables (1.10f; action counts from
`D2.Detours.patches/1.10f/*.patch.cpp`):

- **D2Common.patch.cpp**: 441 `FunctionReplaceOriginalByPatch` (their
  implementation replaces the original — implemented ordinals), 713
  `FunctionReplacePatchByOriginal` (original kept — NOT implemented), 170
  Ignore, 7 pointer patches → **≈441 of ~1,324 function ordinals (~33%)**
  implemented; README: this is the only drop-in DLL and "not guaranteed to be
  bugfree".
- **Fog.patch.cpp**: 12 implemented, 258 original kept, 3 Ignore.
- **D2Game.patch.cpp**: 60 entries, ALL original kept — the 157k-line D2Game
  source is a reading reference, not a working replacement.

### 1.3 First-hand verification against OUR binaries (Ghidra, this audit)

Six D2MOO 1.14d annotations decompiled in our `priv/game/1.14d` Game.exe
(project `/Game114d.exe-af0ea9`): **6/6 land on real functions matching the
claimed semantics**:

| D2MOO annotation | D2MOO claim | observed in our 1.14d Game.exe |
|---|---|---|
| 0x56D130 | `D2GAME_CreatePortalObject_6FD13DF0` | 9-arg fastcall matching their signature exactly; writes `*ppSourceUnit = 0` first; gates object ids 0x27/0x85–0x88 against level 0x3c |
| 0x52D870 | `GAME_UpdateProgress` (their 1.14d debugger hook) | game-loop tick; asserts `.\GAME\Game.cpp`; calls 0x5414D0 (itself D2MOO-annotated, Event.cpp) |
| 0x530930 | Game.cpp fn (1.11 ord #10024 line) | two `.\GAME\Game.cpp` assert strings, game-struct critical section |
| 0x5E0070 | QuestsFX (A1Q4 cow line) | checks three monster flags then writes magic `0x20326d63` ("cm2 ") — the cow-portal quest marker |
| 0x673B30 | `DRLGMAZE_GenerateLevel` (1.10: `D2Common.0x6FD794A0`) | maze-generator dispatch switch with DRLG error path |
| 0x649970 | `D2Common_10142` (ord #10334, Path) | unit path/collision body, 0x40000 collision-flag branch |

This is a hypothesis-verification sample, not adoption: D2MOO's annotations
are usable as NAMING/ANCHOR evidence for 1.14d only where we re-verify against
our bytes, exactly per SCHEDULER_PROMPT §2.

## 2. Mapping: our corpus families vs D2MOO modules

Our families (names per `tests/glm_wave2/canonical_corpus_report_test.py
FAMILIES`, 70 total) grouped by PE; D2MOO status from §1.2.

| Our PE (families) | D2MOO module | D2MOO gives | We give that D2MOO lacks |
|---|---|---|---|
| Game.exe 1.14d (`gameexe114d`, `gameexe114dfloat`, `-widen1..6`, `gameexe-gated`, `animdata-w1`) | none (their `source/Game` is a launcher, not Game.exe) | 93 annotated 1.14d VAs naming ~90 monolith functions (2 overlap our rows, below) | 1,834 unique 1.14d addresses behaviorally verified (difftest oracle-vs-lifted), incl. the 102-body gated computed_jump sweep — evidence class D2MOO has none of |
| D2Game 1.14b (`d2game-w1`, `-widen2/3/4`, `d2game-gated`) | D2Game (157k lines, 1.10f) | named subsystem structure; 58 × 1.14d annotations | verified isolated bodies at 1.14b VAs; ordinal frontier CLOSED 49/49; 16-body float census |
| D2Common 1.14b (`d2common-w1/w2`) | D2Common (94k lines; only drop-in DLL, 1.10f, ~33% ordinals) | the only real **implementation** bank relevant to us: named, structured bodies + 1,173-ordinal inventory + 35 × 1.14d anchors | 1,257 verified rows (census-backed export ordinals ≤400 insns, every row x2) |
| D2Client 1.14b (`d2client-w1..widen6`, `d2client-gated`) | **ABSENT** — no D2Client anywhere in the repo | nothing | 1,859/1,971 = 94.3% of the module verified (7 families, 1,714 rows incl. all six gated bodies); D2MOO's own README admits focus never reached it |
| Storm 1.14b (`storm`, `stormcrypto`, `storm-w1/2/3`, `storm-gated`) | Storm (headers + 363-export def; stub bodies) | export name list | 148 verified rows incl. crypto ordinals 501–518 and the 3 computed_jump gated bodies |
| Fog 1.14b (`fog-w1`, `fog-widen2`, `fog-w3`) | Fog (1.8k lines: Calc VM, Mem, String; 266-export def; 12/258 patch actions) | the D2Calc expression-VM implementation (DATATBLS_IntStack*, AST walker) — a subsystem we have NOT reconstructed; multi-version anchors | 259 verified rows (206/211 code ordinal VAs) |
| D2Win 1.14b (`d2win-w1/widen2`) | D2Win (14k lines; 210-export def) | named UI-layer reference | 227 verified rows |
| D2Gfx 1.14b (`d2gfx-w1/widen2/w3`, `d2gfx-gated`) | D2Gfx (3k lines; 84-export def) | partial reference | 277 verified rows incl. 13 gated bodies |
| D2CMP 1.14b (`d2cmp-w1/widen2`, `d2cmp-gated`) | D2CMP (457 lines — fragments; 26-export def) | near-nothing | 414 verified rows + 4 gated bodies; D2CMP census closed |
| D2Lang 1.14b (`d2lang-w1`, `d2lang-widen1`) | D2Lang (2.5k lines; 9-export def; 1.13c/1.14c tables) | Unicode/string-table reference | 219 verified rows (61/61 code-bearing export slots) |
| D2Net 1.14b (`d2net-w1/widen2`) | D2Net (1.7k lines; 42-export def) | packet-layer reference | 136 verified rows (entire eligible export surface) |
| D2sound 1.14b (`d2sound-w1/widen2`) | D2Sound (56 lines — shell) | 12-export def only | 258 verified rows, census CLOSED 252/252 |
| D2MCPClient 1.14b (`d2mcpclient-w1/w2`, `d2mcpclient-iat`) | D2MCPClient (32 lines — shell) | 3-export def only | 162/162 census CLOSED and verified (incl. the IAT tail-jump probe) |
| D2Gdi (`d2gdi-w1/widen2`), D2Glide (`d2glide-w1/widen2`), D2DDraw (`d2ddraw-w1/widen2`), D2Direct3D (`d2direct3d-w1/widen2`), Bnclient (`bnclient-w1/widen2`), D2Launch (`d2launch-w1/widen1/widen2`, `d2launch-cj`), D2Multi (`d2multi-w1`), DSETUP (`dsetup`), D2VidTst (`d2vidtst-w1/widen2`, `d2vidtst-gated`) | **all ABSENT** from D2MOO | nothing | 1,377 verified rows across these 9 PEs — every one of these modules is verifiable evidence D2MOO simply does not have |

### 2.1 Concrete overlap: D2MOO names where we verify

Of D2MOO's 93 unique 1.14d VAs, exactly **2 intersect our 1,834 gameexe
corpus addresses** — both VERIFIED in our corpus, both unnamed by us until now:

- **0x5A78A0** = D2MOO `MONSTERMODE_GetCallbackTableRecord` — our
  gameexe114d leaf row VERIFIED-IDENTICAL (273 B, 85 insns, 4/4 seeds emu ok /
  lifted ok; frozen in `glm2-gameexe-verified-sweep` float/widen1 reports).
- **0x5E5050** = D2MOO `sub_6FCE4610` (AiThink) — our widen3 row VERIFIED pass
  (531 B, 198 insns, nonleaf, memtrap-returning on all 4 seeds).

This is the reuse pattern in miniature: their name/semantics + our behavioral
verdict for the same 1.14d address. 91 of their 93 annotations point at
functions our census holds but has not yet selected into a corpus row — a
ready-made, pre-named shortlist for future gameexe114d widens.

### 2.2 Where each side is strong

- D2MOO gives: names, struct definitions, subsystem decomposition, the D2Calc
  VM, ordinal inventories (1.10f), and the only community 1.14d address
  annotations that exist in source form.
- Our corpus gives: the only 1.14d/1.14b differential verification track
  (7,827 rows, ZERO DIVERGED), 9 PEs D2MOO lacks entirely, census-closure
  methodology, and gated-body/computed-jump evidence D2MOO's detour approach
  never needed.

## 3. Licensing notes

- **LICENSE file: MIT** — "Copyright (c) 2020-2025 The Phrozen Keep
  community". Permits use/copy/modify/sublicense/sell; requires that the
  copyright notice and license text accompany substantial copies. GitHub API
  license detection: MIT (spdx `MIT`).
- **README "Legal" tension**: "The source code in this repository is intended
  for non-commercial use only. However it uses a permissive license (MIT)…".
  The non-commercial sentence is stated intent, not an enforceable MIT term
  (MIT has no such restriction). Our project is non-commercial research, so
  the tension is moot for us, but record it: if we ever redistribute D2MOO
  derived code, ship MIT attribution; do not claim their blessing for
  commercial use.
- **Provenance caveat (the important one)**: D2MOO is a community
  decompilation of Blizzard's copyrighted game. Their written C++ is MIT, but
  wholesale translation of it is derivative work in the same sense our lifted
  code is; our corpus discipline (verify against OUR retail bytes) is also the
  right provenance firewall. **Factual RE data — addresses, ordinals, export
  names, struct sizes — is not copyrightable expression and is the safest
  thing to take.** Function bodies should be treated as references to
  re-derive and verify, not paste.
- Submodules: `D2.Detours` (Lectem) is **MIT** (checked via GitHub API);
  doctest/imgui are MIT-family (not individually audited here); `squall`
  not audited. Irrelevant unless we import their tooling — see §4.

## 4. Recommendation

**ADOPT (as reference data, each item verified against our binaries before
relied upon):**

1. **The 94-function 1.14d annotation table** — extract to a tracked table
   (file, function, 1.10f origin, 1.14d VA) as naming/anchor hypotheses for
   gameexe114d lanes; 6/6 spot-check passed (§1.3). The 91 non-overlapping
   annotated VAs are a pre-named candidate pool for future Game.exe corpus
   widens. Cite D2MOO `0c0bbd1e`.
2. **Their 1.10f→1.13c→1.14c multi-version anchors** (45 files) as a
   version-drift teaching set — but 1.14c VAs are hypotheses only; 1.14c ≠
   1.14d.
3. **Struct layout asserts** (statictests) as cross-check hypotheses when we
   lay out 1.14d structures — sizes must be re-derived on our binaries (they
   pin 1.10f/1.13c values).
4. **The D2Calc VM (Fog/Calc.cpp)** as the reference when the excel/table
   formula dependency becomes a replacement target (the animdata adapter
   already crossed that threshold once). Re-implement + verify; do not paste.

**VERIFY (scheduled, bounded):** when the 1.14d monolith lane starts, diff the
2 corpus-overlap functions (0x5A78A0, 0x5E5050) plus the §1.3 sample against
our lifted p-code, then extend to their D2Common implementation bank only for
ordinals we can map to 1.14b/1.14d exports (1.10f ordinals are NOT our
ordinals).

**DO NOT adopt:** their D2.Detours patching framework (Windows x86 detours —
orthogonal to ADR-001 static recompilation); their C++ module skeleton
(language/architecture mismatch: we target portable C11); 1.10f-addressed
function bodies verbatim (wrong patch baseline, unverified behavior);
`source/Game` (their launcher).

**CONTRIBUTE upstream (optional, root/user decision):** our factual 1.14d data
— the 1,834-address Game.exe census, verified function verdicts, carryover
findings (14 DLLs byte-identical between 1.14b and 1.14d) — is exactly what
their anticipated `D2MOO_ORDINALS_VERSION ≥ 1.14` static-lib mode lacks.
Contributing data (not our lifted code) under their MIT would repay their 94
annotations and make the 1.10f→1.14d map community property. Their issue #20
is the stated roadmap-feedback channel.

**Track incompleteness (per SCHEDULER_PROMPT §2):** D2MOO is 1.10f-baseline;
only D2Common works as a replacement DLL (~33% of ordinals, "not bugfree" per
their FAQ); D2Game's patch table defers to the original everywhere; 9 corpus
PEs (D2Client, D2Gdi, D2Glide, D2DDraw, D2Direct3D, Bnclient, D2Launch,
D2Multi, D2VidTst + DSETUP) are entirely absent; they run NO behavioral
comparison against retail binaries (their tests are compile-time struct-size
asserts). Their existence does not establish that their behavior matches the
selected game build — our corpus remains the only verification instrument in
scope.

## Method note

Audited from a fresh shallow clone (`git clone --depth 1`, HEAD verified =
`0c0bbd1e`); counts above extracted mechanically (def/export greps,
PatchAction histograms, annotation pairing script output saved at
`/tmp/opencode/d2moo_114d_annotations.tsv`) and spot-checked by hand.
Ghidra verifications used the project's existing `/Game114d.exe-af0ea9`
program; no binaries were modified, no functions renamed, nothing saved.
