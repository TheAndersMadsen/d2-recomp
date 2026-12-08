# REPOINT_114D_PLAN — re-pointing boot evidence at the 1.14d candidate

Status: **PLAN — preparation only; no boot evidence is flipped by this document.**
Written 2026-10-15 by the re-point preparation lane. RECOMP_STATE.md milestone 2:
boot evidence currently executes lifted **1.14b** `Game.exe` code against the 1.14b
image `priv/game/1.14b/PC/Game.exe` (`0680e266…`); the product target is the 1.14d
candidate `priv/game/1.14d/Game.exe` (`631066c1…`). This plan inventories every
1.14b pin, records which 1.14d derivations already exist, and lays out the ordered
re-point with its risks and verification sequence.

Companion docs: `PROVENANCE_114D{,_G1,_G2}.md` (the proven patch layer — all
1,232 patch.lst targets proven), `GAME_CONTROL_API.md` (the 1.14b address
table), `docs/reversing/GAMEEXE_CORPUS.md` + `ANIMDATA_CONSUMER_DIFFTEST.md`
(existing 1.14d address derivations), `SIDECAR_ABI.md` (sidecar DLLs),
`BOOT_INVENTORY_RESUME.md` (the 1.14b boot tree).

## 0. Ground rules (inherited, binding)

- `build/impl-walkfix/run1/` is FROZEN — it is `run3.py`'s baseline (the
  `inputs/image/Game.exe` template, the `sandbox/entry/` tree, and the frozen
  `report.json` argv). Every 1.14d artifact is a COPY under
  `build/scratch-114d/`; the template is never mutated and never booted from.
- `build/w82-run3/` belongs to the lane worker (runs are owned there).
  `RUN3_SESSION.md` and `tools/fleet/wp_coldplains.py` are read-only for this
  effort — wp_coldplains is inventoried as a *consumer* to re-point at flip time.
- `tools/fleet/lane_run.sh` (canonical, tracked) is hardwired
  `LANE=build/w82-run3`; it stays untouched. The scratch lane gets a derived
  copy with the lane directory overridden, keeping the same four-step protocol
  (flock single-writer → boot → concurrent gamectl attach → postmortem →
  archive) — §4.
- Blizzard bytes never enter git (`tools/repo_guard.py staged` clean;
  `priv/`, `reference/`, `build/` are gitignored).
- Build hygiene (AGENTS.md): one round dir `build/scratch-114d/`, reflink
  copies, deleted when the round closes; `df -h /srv/dev/.t3` stays < 80%.

## 1. Inventory — every 1.14b pin, classified

### 1.0 Facts measured this session (PE headers, read-only)

| fact | 1.14b `0680e266…` | 1.14d `631066c1…` |
|---|---|---|
| size | 3,590,120 B | 3,618,792 B |
| PE base | 0x400000 | 0x400000 |
| entry RVA → VA | 0x2854f2 → **0x6854f2** | 0x282985 → **0x682985** |
| image size | 0x5a6000 | 0x5ba000 (+0x14000) |
| .text | RVA 0x1000 vsz 0x2cb8f1 | RVA 0x1000 vsz 0x2ca5a1 |
| .rdata | RVA 0x2cd000 | RVA 0x2cc000 |
| .data | RVA 0x306000 vsz 0x27d440 | RVA 0x305000 vsz 0x28fca4 |
| .rsrc / .reloc | 0x584000 / 0x586000 | 0x595000 / 0x597000 |

Consequence: the documented uniform `.data` shift 1.14d = 1.14b **+0x7f78**
(GAME_CONTROL_API.md, five correspondences, anchored on the blocked-flag pair
0x7a5264 ↔ 0x79d2ec) is an *intra-section arrangement* delta, not the section
base move (the .data RVA moves only −0x1000). Both facts are true; the +0x7f78
rule is the working hypothesis for `.data` globals and must be re-verified per
row (§3 step 4). Code addresses shift NON-uniformly (see §2.1).

### 1.1 Binary identity (hash-coupled)

| pin | where | 1.14b value | re-point action |
|---|---|---|---|
| the loaded image | `run3.py` reflinks `build/impl-walkfix/run1/inputs/image/Game.exe` into each run dir | 0680e266 (= priv 1.14b) | scratch runner copies `build/scratch-114d/Game.exe` (631066c1) instead |
| sandbox Game.exe copy | `build/impl-walkfix/run1/sandbox/entry/Diablo II/Game.exe` | 0680e266 (data-file layout only) | scratch sandbox carries the 1.14d file |
| frozen argv `--entry` | `build/impl-walkfix/run1/report.json` `runs[0].cmd` | 0x6854f2 | 1.14d argv: 0x682985 (PE-header FACT) |
| CRT cookie entry | `run_boot.py` `PLANS["cookie"]` | 0x68E662 | **to derive** against the 1.14d program |
| CRT match gate | `tools/recomp/crt_match.py` `--image` default; `test_crt_match.py` `IMAGE_SHA256` | 1.14b hash | a 1.14d twin (crt_match_114d) keeps both suites green — two-lane rule, §5 |
| identity manifests | `tools/check_apple_game_identity.py` recorded manifests | 1.14b | new 1.14d manifest; the validator already treats a 1.14d image vs a 1.14b manifest as exit-3 mismatch (proven, `outbox/w23-apple-identity.md`) |
| bookkeeping hashes | RECOMP_STATE.md; `priv/manifest.json` | 1.14b rows; stale `f860b412…` row vs on-disk 631066c1 (G7) | flip-time doc update; G7 manifest regeneration stays a separate named task |
| boot_probe binary | `build/live-input-resume/boot_probe` (e287a865/6d2acbc5 vintages) | version-neutral code, 1.14b-biased constants (§1.4b) | rebuild unchanged from `platform/host/boot_probe.c` once CTL_* gains a 1.14d table |

### 1.2 DLL modules — LOW RISK, no re-point needed

- Sidecars `binkw32.dll` / `SmackW32.dll` / `ijl11.dll`: SIDECAR_ABI.md proves
  ordinal→name maps EXACT across 1.14d ↔ 1.14b (68/61/6 exports; RVAs differ,
  never bound). Binding is by name/ordinal; the 18-export must-implement
  subset is already the 1.14d IAT. The probe stubs them; nothing to flip.
- The monolith: BOTH Game.exe versions fold Storm/Fog/D2* — there are no
  per-module DLL pins in the boot path. The DLL-era tree
  `priv/game/1.14b/PC-100x/` is reference corpus only, and all 20 module PEs
  are verified 1.14b bytes == unpatched 1.14d carryovers
  (PROVENANCE_114D.md V4). D2Multi has zero 1.14d patch.lst targets.
- `D2.LNG`: `443b06d9…` IDENTICAL in both trees — no-op.

### 1.3 Data MPQs — mostly already 1.14d

| pin | template value | 1.14d value | action |
|---|---|---|---|
| 9 base MPQs (`d2char/d2data/d2exp/d2music/d2sfx/d2speech/d2video/d2xmusic/d2xtalk/d2xvideo`) | sandbox template `entry/Diablo II/*.mpq` are ALREADY the 1.14d vintages (spot-check `d2data` 99e53768 == priv/game/1.14d) | same | no-op (1.14b ships no MPQs — `status/asset-finisher.md`) |
| `patch_d2.mpq` | 81470b76 = the **1.14b installer patch layer** (provenance_114d.py's baseline archive) | the ASSEMBLED PROVEN layer `55174040…` (reextract base + the 4 G2-healed delta-terminal members, 1,191 members) — **NOT** `918ab736` (`priv/game/1.14d/patch_d2.mpq`): that candidate still carries STALE bytes for all 4 healed members (measured 2026-10-15 vs `delta-2026-10-15/decoded/`: invscl.DC6 even a different length, 1,992 vs 2,004; the other 3 wrong bytes at the right length). Both layers are locally built — G3 (independent retail verification) stays open for the whole 1.14d data layer | **THE data swap** in the scratch sandbox |
| saves | seed11 + `build/impl-actexit/seed11-nowp/` | d2s v96 is version-stable; rot-sum checksum version-independent | reuse unchanged |

### 1.4 Address tables — THE BIG ONE (above all other re-derivations)

**(a) `docs/fleet/GAME_CONTROL_API.md`** — the programmatic game-control
table, every row pinned 2026-10-14 against 1.14b. Full row census (1.14b pin →
1.14d status):

Code (function) rows:

| 1.14b | symbol | 1.14d | derivation status |
|---|---|---|---|
| 0x45e4a0 | D2CLIENT_ClickMap dispatcher | 0x462d00 | KNOWN (d2bs 1.14d; shape-checked in both builds) |
| 0x456730 | ClickMap coordinate adjuster | — | TO DERIVE (decompiled-body identity) |
| 0x6446c0 | D2COMMON_MapToAbsScreen | 0x643260 | KNOWN (d2bs; body verified both builds) |
| 0x644960 | D2COMMON_AbsScreenToMap | — | TO DERIVE (referenced by the adjuster) |
| 0x456700 / 0x4566f0 | viewport getters (mouse offset X/Y) | 0x45afc0 / 0x45afb0 | KNOWN (d2bs) |
| 0x45f5f0 / 0x45f5e0 | GetPlayerUnit pair | — | TO DERIVE (`return DAT_0079eaf8` shape) |
| 0x456530 / 0x456560 | GetUnitX / GetUnitY | — | TO DERIVE (+0x38/+0x3C accessor shape) |
| 0x45f190 | GetUnitByTypeAndId | — | TO DERIVE (hash-walk body) |
| 0x45bf40 | deferred-interact queue ARMER | — | TO DERIVE (fastcall RET 0x8 shape) |
| 0x47d470 | queue DRAINER | — | TO DERIVE |
| 0x45eb90 | unit mode ticker | — | TO DERIVE |
| 0x44a6d0 | frame loop (drain call site) | — | TO DERIVE |
| 0x44eef0 | click-mode table reader | — | TO DERIVE |
| 0x45e0c0 | blocked-flag per-frame clearer | — | TO DERIVE |
| 0x462620 / 0x462960 | hover writers | — | TO DERIVE |
| 0x45d520 / 0x45d4c0 | far-interact click paths | — | TO DERIVE |
| 0x47d410 / 0x47d110 | interact executors | — | TO DERIVE |
| 0x642220 | object-class descriptor getter | — | TO DERIVE |
| 0x6251d0 / 0x6256e0 | statlist getters (wp_coldplains recipe) | — | TO DERIVE |
| 0x6854f2 | process entry | 0x682985 | KNOWN (PE header, §1.0) |
| 0x68E662 | CRT cookie entry | — | TO DERIVE |

Data (global) rows — hypothesis 1.14d = 1.14b +0x7f78:

| 1.14b | symbol | 1.14d candidate | derivation status |
|---|---|---|---|
| 0x79d290 / 0x79d294 | ViewportY / ViewportX | 0x7a5208 / 0x7a520c | KNOWN (d2bs) — rule reproduces both |
| 0x79d29c | camera Z | 0x7a5214 | rule-only → verify via 0x456730-analog body |
| 0x79eb38 / 0x79eb34 | MouseX / MouseY | 0x7a6ab0 / 0x7a6aac | KNOWN (mir-verified) — rule reproduces both |
| 0x7986e8 | AlwaysRun | 0x7a0660 | KNOWN (d2bs) — rule reproduces |
| 0x79d2ec | ClickMap blocked-flag | 0x7a5264 | KNOWN (the anchor itself) |
| 0x79eaf8 | pPlayerUnit | 0x7a6a70 | KNOWN (d2bs) — rule reproduces |
| 0x79a848 | click-mode table | 0x7a27c0 | rule-only → verify (run31-style live read) |
| 0x79def8 | client unit hash base | 0x7a6e70 | rule-only → verify (live hash walk) |
| 0x79eb00 | hover identity block | 0x7a6a78 | rule-only → verify (hover triple) |
| 0x9654b0 | object class descriptor array | 0x96d428 | rule-only → verify (573-token scan) |

Rule audit: the +0x7f78 hypothesis reproduces **7 of 7** externally-anchored
data rows; the 4 rule-only rows need live or decompiled confirmation before
any driver trusts them.

**(b) `platform/host/boot_probe.c`** — `CTL_*` defines (ClickMap, viewport
pair, mouse pair, AlwaysRun) hardcode the 1.14b values for the `walkto`
math; the doc-comment block carries the pin table. Flip: add a 1.14d table
(selected at build or run time) — the 1.14b constants stay for the 1.14b lane.

**(c) Fleet drivers** — `tools/fleet/gamectl.py` (11 literals), `wp_claim.py`
(9), `wp_probe53.py` (2), `wp_coldplains.py` (9, READ-ONLY). Flip design
decision (§3 step 4): move the table into one versioned JSON/py module both
the probe build and the drivers consume, instead of editing literals per file.

**(d) Boot plan** — `metadata/boot/boot_path.toml` (38 stage lines, every VA
1.14b; `entry = 0x6854f2`), `metadata/boot/required_imports.txt`, and the
derived `build/boot/index.json` (a gitignored build artifact — currently
absent from this worktree, regenerated by `tools/recomp/boot_trace.py` from
the Ghidra export). A 1.14d boot path (stages + import slice) is a FULL
re-derivation, not a patch.

**(e) Runner/lift pipeline defaults** — `tools/recomp/run_boot.py`
(entry/cookie plans), `build_game.py` (DEF_IMAGE 1.14b → `libgame114b.a` +
`targets.o`, the 13,702-target dispatch table), `recover_boot_targets.py`,
`boot_trace.py`, `indirect_targets.py`, `menu_path.py`, `port_names.py`,
`mac_twin.py`, `run_storm.py`, `rea.py`, `shim_coverage.py`,
`crt_match.py`, `tools/recomp/difftest/{run,index,boot,show}.py` (`--pe`
1.14b). These are parameterized CLIs — the flip adds 1.14d invocations;
defaults stay 1.14b until the flip commit.

**(f) Analysis-side tools already 1.14d-aware** — `tools/net/verify_image.py
--compare-114d`; the gameexe114d corpus lanes (§2); SIDECAR_ABI (1.14d
manifests); `check_apple_game_identity.py` (1.14d exit codes).

**(g) Docs carrying 1.14b pins** (annotate at flip time, never rewrite):
GAME_CONTROL_API.md, COLDPLAINS_CELL.md, WAYPOINT_RESUME.md,
TCPIP_SESSION.md, BOOT_INVENTORY_RESUME.md, W47_TBL_HASH.md,
W76_EXCEL_IMAGE_BINDING.md, FLS_FAMILY.md, RECOVERY_MANIFEST.md,
PROTOCOL_FIXTURE_MANIFEST.md, INTEGRATION_QUEUE.md, DOC_LINKS_W26.md.

## 2. Existing 1.14d address derivations (the corpus check)

The 1.14d lift-quality floor already exists — every entry below is derived
against `priv/game/1.14d/Game.exe` (631066c1):

- **Ghidra program**: the corpus lanes built one for the 1.14d PE
  (GAME_CONTROL_API.md: "1.14d Game114d.exe is in the same Ghidra project";
  GAMEEXE_CORPUS.md's `-k gameexe114d-g44` headless runs). Census: **13,048
  recovered functions** (86 thunks), `gameexe_census.json` 7f42b4c2….
- **GAMEEXE_CORPUS.md** (`gameexe114d`): 24 functions / 96 seeds —
  19 VERIFIED-IDENTICAL (0x413f30 … 0x6735f0), 3 untriaged-liveness, 1
  diverged-flags (imul SF), 1 lift-trap (#DE pairing). Plus widen2/widen4
  folds (RECOMP_STATE refresh-66/70: e.g. 0x512930 RECORD-ARTIFACT).
- **ANIMDATA_CONSUMER_DIFFTEST.md** (22/22 VERIFIED-IDENTICAL, x3 reruns) —
  ten pinned 1.14d consumer-chain addresses: lookup 0x66a8f0, duration gate
  0x62a710, compose wrapper 0x66a9b0, query 0x66aa80, speed writer 0x66aa20,
  table getter 0x611d20, loader 0x66a770, unit record cache 0x620f00,
  monstats precompute 0x650f00, Units.cpp apply 0x623f50.
- **ANIMDATA_LOADER_DATADRIVEN.md** — more 1.14d internals: alloc helper
  0x40b430, CRT memset 0x681ef0, GS tail 0x681a48, import sentinel 0x517079.
- **GAME_CONTROL_API.md d2bs/mir cross-refs** — the KNOWN rows of §1.4
  (ClickMap, MapToAbsScreen, viewport getters, viewport globals, mouse pair,
  AlwaysRun, pPlayerUnit, blocked-flag) plus the +0x7f78 .data rule.

Honest limit: these are ISOLATED-BODY verdicts (the harness stub policy) —
they de-risk lift quality and give verified body-identity anchors for the
address hunt, but they are NOT boot evidence and cover none of the boot path
stages. The 1.14d address rows marked TO DERIVE in §1.4 have no existing
derivation; the corpus program + census is where the hunt starts.

## 3. Ordered steps (execution order; each step commits its own evidence)

1. **Scratch sandbox build — mechanically safe, no boot** (§4). Nothing
   version-coupled executes; the frozen template is only read. Delivered by
   this preparation round (`tools/fleet/scratch_114d.py` +
   `build/scratch-114d/`).
2. **1.14d boot-plan re-derivation.** Rebuild the Ghidra program for the
   1.14d PE if the corpus project is gone (headless import ~80 s,
   GAMEEXE_CORPUS.md recipe); `boot_trace.py` index build against 631066c1;
   derive the cookie entry (the 0x68E662-analog) and every stage VA; emit
   `build/boot-114d/index.json` + `metadata/boot/boot_path_114d.toml` +
   `required_imports_114d.txt`; machine-check (`boot_trace.py check`).
   > **stage-3 progress (2026-10-16):** the persistent Ghidra MCP project
   > still holds the analyzed 1.14d program — `/Game114d.exe-af0ea9`
   > (Executable SHA256 `631066c1…`, MD5 `2b3600c1…`, 13,418 functions,
   > analysis + code/strings indexes complete; its recorded Executable
   > Location `build/glm2-excel-cubemain/Game114d.exe` is deleted on disk —
   > the project copy is what's live). The headless unseeded exports
   > (meta + whole-binary P-code JSONL for 1.14d via
   > `-k game114d-exp`, and the matching-methodology 1.14b unseeded pair
   > via `-k game114b-exp`) were rebuilt into `build/boot-114d/` for
   > `boot_trace.py` indexing and the `version_match.py` re-run
   > (VERSION_MAP.md inputs, deleted with `build/ghidra/`, re-derived).
   > CRT boot-path pairs decompile-verified LIVE in both indexed programs
   > — entry 0x6854f2→0x682985 (PE header), cookie
   > 0x68E662→**0x68c8a5** (`___security_init_cookie`, symbol-confirmed
   > in both; independently derived by ENCODEPOINTER_FLS_DESIGN.md),
   > `__tmainCRTStartup` 0x685312→0x6827a5, `__cinit` 0x684c97→**0x681c95**
   > with the static-init tables **0x6cd680→0x6cc724** (7) and
   > **0x6cd574→0x6cc614** (66) — bodies are "Single Match" identical
   > VS2005 `__cinit` in both programs.
3. **The 1.14d lift.** `build_game.py` against the 1.14d image + the 114d
   plan → `libgame114d.a` + `targets-114d.o`. Import preflight must reach
   N/N (the 1.14b baseline is 334/334; the 1.14d set is DIFFERENT — the 1.14d
   Game.exe IAT binds binkw32/smackw32 by name and ijl11 by ordinal,
   SIDECAR_ABI.md).
4. **The address table (above all other re-derivations).** For every §1.4
   row: start from the +0x7f78 `.data` hypothesis and the KNOWN code rows;
   derive each TO DERIVE row by decompiled-body identity against the 1.14b
   bodies (same program, both builds) plus the corpus anchors; then
   LIVE-verify the 4 rule-only rows and the interact chain in the sandbox
   (§6 V6). Deliverable: ONE versioned table module consumed by
   `boot_probe.c` CTL_* (build-time select) and the fleet drivers
   (runtime select) — no per-file literal edits. `wp_coldplains.py` is
   re-pointed by its owner lane (read-only here).
5. **Scratch-lane boot** (§4 runner): menu head first (the proven
   input-run56 prefix), then the gamectl audit; gate = menu frames +
   WORLD-READY + accessors sane.
6. **Corpus smoke subset.** Re-run a filtered slice of gameexe114d + the
   animdata-w1 chain against the scratch image copy; verdicts must reproduce
   VERIFIED-IDENTICAL (the frozen reports are the oracle). Proves the
   scratch image + toolchain agree with the frozen 1.14d derivations.
7. **Flip commit** — only after 5+6: RECOMP_STATE milestone-2 language, the
   GAME_CONTROL_API 1.14d table section, the §1.4g doc annotations. The
   1.14b lane stays intact (two-lane rule, R4).

## 4. The scratch sandbox (step 1's mechanics; no boot in this round)

**Status: BUILT AND ADOPTED (2026-10-15).** The phase-0 worker (cancelled
mid-round by a credential flap) had already assembled the tree at
`build/scratch-114d/` with a BETTER patch layer than this plan first
assumed (the §1.3 correction). This lane adopted it instead of rebuilding:
`tools/fleet/scratch_114d.py` verified all 17 files, proved the sandbox is
byte-faithful to the frozen template except exactly the two swaps, pinned
the identities, and wrote `MANIFEST.json` + `MANIFEST.sha256`
(`sha256sum -c` clean) alongside the worker's kept-verbatim
`BUILD_MANIFEST.json`. The phase-0 build record and builder are committed
companions: `REPOINT_114D_SANDBOX.md` + `tools/fleet/scratch_114d_sandbox.py`
(the builder); `scratch_114d.py` is the adopt/verify gate on top.

- Root `build/scratch-114d/` — this round's single round dir, reflink-only
  copies (`cp --reflink=always`, the run3.py pattern).
- `sandbox/` = reflink of the frozen template
  `build/impl-walkfix/run1/sandbox/entry/` with TWO version-bound swaps:
  `Diablo II/Game.exe` → `priv/game/1.14d/Game.exe` (631066c1, the 1.14d
  install layout) and `Diablo II/patch_d2.mpq` → the assembled proven layer
  `55174040…` (§1.3). The 9 base MPQs and D2.LNG are already 1.14d-correct
  — carried byte-identically (file-by-file proof in MANIFEST.json).
- `Game.exe` at the round root = the image the runner will load (631066c1).
- `patch_d2_114d_proven.mpq` at the round root = the assembled layer
  itself (kept with the tree; see the rebuild caveat below).
- Seeds are NOT baked in: the scratch runner copies seed11 / seed11-nowp
  per run (the run3.py pattern).
- Rebuild caveat: `--force` rebuilds are deliberately unsupported — the
  assembled proven layer is itself a build artifact (writer `tools/mpq`
  `build_mpq`, recipe in `BUILD_MANIFEST.json`); a from-scratch rebuild
  must re-derive it via the G2 heal + assemble, never fall back to the
  stale-4 `918ab736` candidate.

The scratch lane runner (step 5): a derived copy of the lane_run.sh
protocol — flock single-writer → boot → concurrent gamectl attach →
postmortem → archive — with `LANE=build/scratch-114d/lane` and a run114d.py
that is run3.py with three substitutions (probe from the live build recipe,
image from `build/scratch-114d/Game.exe`, baseline argv re-derived for
`--entry 0x682985`). The canonical `tools/fleet/lane_run.sh` and
`build/w82-run3/` stay untouched.

#### The prepared stage-3 boot invocation (NOT executed in this round)

Prepared 2026-10-15 by the stage-2 lane; the derived runner
(`build/scratch-114d/lane/lane_run114d.sh` + `run114d.py`) is step-5
work and does not exist yet. The lines below are the invocation step 5
executes, in order, per-lane flock (does not cover w82-run3 — CPU
contention with live lane runs is scheduled by hand, `nice -n 10`):

```sh
# leg 1 — menu head (the proven input-run56 prefix), boot only:
nice -n 10 build/scratch-114d/lane/lane_run114d.sh run114d-menu \
    build/w82-run3/input-run56.txt --no-gamectl
#   gate (V5): the IMAGE line prints base=400000 entry=682985;
#   menu frames present; no LNG/contract failures.

# leg 2 — the game-control audit; ONLY after step 4's versioned 1.14d
# table module exists (GAME_CONTROL_API_114D.md §4: rows upgraded to
# KNOWN / LIVE-VERIFIED / BODY-VERIFIED — RULE-CANDIDATE rows never drive):
nice -n 10 build/scratch-114d/lane/lane_run114d.sh run114d-audit \
    build/w82-run3/input-run56.txt -- --demo --no-tail
#   gate (V6): GetPlayerUnit/GetUnitX/GetUnitY sane at spawn
#   (5473,4708); the 4 rule-only rows live-verified (unit-hash walk,
#   hover triple, click-mode table read, 573-token descriptor census).
```

The gamectl arguments shown are the existing `gamectl.py` interface
(`--demo` read/write/call demo, `--no-tail`); step 4's runtime table
select determines which addresses the audit actually touches. The
postmortem tail (V7) and the corpus smoke subset (V8, step 6) follow
per plan.

## 5. Risks

- **R1 — the lift is the schedule.** A 1.14d boot executes LIFTED 1.14d
  code; `libgame114b.a` is VA-coupled to 1.14b and cannot run against a
  1.14d image (the `.data` layout differs). The corpus verdicts (§2)
  de-risk lift quality, not boot breadth — the 1.14b boot path was a whole
  campaign. Steps 2/4 artifacts are valuable before step 3 completes.
- **R2 — the +0x7f78 rule is 7/7 on anchored rows but 4 rows are
  rule-only.** A wrong global is silent wrong behavior (the run12
  stamp-frame class). Live verification (V6) is a gate, not optional.
- **R3 — code deltas are non-uniform** (+0x4860…+0x48c0 in the 0x45xxxx
  band; −0x1460 at 0x644xxx): NO bulk rebase of code addresses; every code
  row is derived individually.
- **R4 — the identity flap.** Everything hashing 0680e266 flips to 631066c1
  at flip time; suites asserting the 1.14b identity (`test_crt_match.py`,
  apple identity, `canonical_corpus_report_test.py`) must stay green on the
  1.14b lane while 1.14d artifacts land. Two-lane discipline: no in-place
  default flips until step 6 passes.
- **R5 — lane contention.** The scratch lane's flock does not cover w82-run3
  (per-lane lockfiles); CPU contention with live lane runs is scheduled by
  hand (the lane worker owns runs there); `nice -n 10` per house style.
- **R6 — storage.** The sandbox is ~2.2 GiB logical (MPQs; reflinks keep the
  physical cost near zero); the round dir is deleted at round close
  (AGENTS.md). The shared volume was 47% at plan time; the ROOT volume was
  at 100% and had to be unblocked by clearing `~/go/pkg/mod` (571 M,
  re-downloadable) — root should size that volume (flagged).
- **R7 — saves.** d2s v96 is version-stable, but a 1.14d guest may write
  different unwritten-field values; the postmortem-vs-seed verdicts remain
  the instrument and no NEW witness semantics are assumed.
- **R8 — doc drift.** GAME_CONTROL_API's older X-first viewport note vs the
  corrected Y-first READ order (run40 frame class): the 1.14d table section
  must carry the read-order lesson verbatim.

## 6. Verification sequence (cheap → expensive; each gate blocks the next)

- **V1 PE facts** — rehash `priv/game/1.14d/Game.exe` == 631066c1…; header
  read reproduces §1.0 (entry 0x682985, image 0x5ba000).
- **V2 scratch manifest** — builder asserts the frozen template untouched;
  every file hash recorded; `repo_guard.py staged` clean.
- **V3 boot-plan machine checks** — `boot_trace.py check` on the 114d
  index/toml pair; `required_imports_114d.txt` complete incl. the 18 sidecar
  exports.
- **V4 lift preflight** — import slice N/N; corpus smoke subset (step 6)
  x1 seed BEFORE any boot.
- **V5 sandbox boot** — menu head; the IMAGE line prints `base=400000
  entry=682985`; menu frames present; no LNG/contract failures.
- **V6 game-control audit** — gamectl attach with the 1.14d table:
  GetPlayerUnit/GetUnitX/GetUnitY sane at spawn (the Rogue Encampment spawn
  (5473,4708) is data-driven — expect the same cell); the 4 rule-only rows
  live-verified (unit-hash walk, hover triple, click-mode table read,
  the 573-token descriptor census).
- **V7 postmortem** — clean rc + save present on a save-and-exit tail.
- **V8 corpus smoke** — verdicts match the frozen reports
  (VERIFIED-IDENTICAL, x1 rerun).

## 7. Definition of done

- V1–V8 green; run records under `build/scratch-114d/` (the tree is
  deletable afterwards per build hygiene — the evidence is the committed
  records + docs, not the sandbox).
- The 1.14d address table committed as docs + the versioned module, every
  row status KNOWN / LIVE-VERIFIED, none rule-only.
- RECOMP_STATE milestone-2 language flipped only after V5–V8.
- The 1.14b lane untouched: `build/impl-walkfix/run1/` byte-identical,
  `build/w82-run3/` untouched, `RUN3_SESSION.md` and
  `tools/fleet/wp_coldplains.py` untouched.
