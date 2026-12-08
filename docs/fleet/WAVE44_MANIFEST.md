# Wave 44 closeout manifest

Consolidated wave-44 record (owner `glm2-ship-manifest`, 2026-10-08,
snapshot at git `dc22319`). Inputs: `docs/fleet/FLEET_WAVE44.md` roster,
git `f114305..dc22319` (41 commits; base `f114305` itself lands
glm2-apple-shell), the 48 `docs/fleet/status/glm2-*.md` reports, and the
working tree; only the three glm2-ship-manifest files were written.
Lane-count cross-check: **56 distinct lanes = 47 landed with reports +
4 rostered-not-started with Owned lines (rsrc-localalloc, real-tier2,
gameexe-widen2, dcc-remainder) + 3 named bench/tranche not started
(authenticode-stubs, revert-lst-probing, dt1-pixel-tier) + 1 blocked
(cine-staging) + this lane**; 37 of the 41 commits land lane content
(4 are roster/bookkeeping-only), and multi-lane checkpoints (`3038741`,
`5d1d6cd`, `29a3880`, `641e003`, `ce9e39f`, `b5a93d9`, `71d96b4`) account
for lanes > commits. Boot/gameplay stayed with `w43-xp66-reload`; no
wave-44 lane booted the game.

## Per-lane record (owner prefix `glm2-`; evidence = status/outbox report)

| Lane | Deliverable → acceptance headline | Evidence (docs/fleet/) | Commit |
|---|---|---|---|
| difftest-scale | corpus prep + verdict aggregation in scale.py → 58/60 verified, 2 real modules | status/glm2-difftest-scale.md | f25a230 |
| difftest-recover | lift-trap recovery + SStr ordinals + liveness rule → 78 fns/3 modules: 77 VERIFIED + 1 untriaged-liveness | status/glm2-difftest-recover.md | 55a8c2f |
| gameexe-corpus | 4th differential module = 1.14d Game.exe → 102 fns / 96 verified | status/glm2-gameexe-corpus.md | ce9e39f |
| gameexe-float-corpus | fp80-standalone float stratum → 5-section roll-up 128 fns / 118 verified | status/glm2-gameexe-float-corpus.md | 06211f5 |
| gameexe-widen | 24→96 stratified leaves incl. non-leaf (7/8) → widen roll-up 120 fns / 105 verified | status/glm2-gameexe-widen.md | 5d1d6cd |
| compare-fixes | comparator fixes (#DE pairing, FIST shape) → target rows flipped VERIFIED; rerun 98/102 | status/glm2-compare-fixes.md | 641e003 |
| fist-recognizer | fp80 FIST ROUND→shuffle→TRUNC + integer-indefinite rule → corpus 119/128 verified | status/glm2-fist-recognizer.md | dc22319 |
| float-lift | UINT2FLOAT fp80 inline + self-contained fp80 link mode; recorded gap refuted by probes | status/glm2-float-lift.md | 057320b |
| asset-census | shipped decoders vs real patch payload → 951/971 decode; 20 failures = repack damage | status/glm2-asset-census.md | 392417b |
| asset-sweep-full | big-MPQ sweep → 25,999 files, 25,847 OK (99.89%), 0 timeouts, failures classified | status/glm2-asset-sweep-full.md | b5a93d9 |
| boot-mining | 107 frozen boot reports / 34 waves → prioritized ADAPTER_DEBT list | status/glm2-boot-mining.md | ac0500a |
| celview-spotcheck | DC6 pixel tier → 14 real assets / 300 frames PASS, golden byte-exact | status/glm2-celview-spotcheck.md | b4d4965 |
| dcc-pixel-tier | DCC C-vs-Python oracle → 16 files / 398 frames byte-identical | status/glm2-dcc-pixel-tier.md | 56689fa |
| dcc-full-sweep | exhaustive DCC pixel sweep → 679/679 files, 6,456 frames, 100.000%; tracked suite | status/glm2-dcc-full-sweep.md | 71d96b4 |
| dcc-dirs16 | dirs=16 stratified tier (pop. 14,405) → 18 files, 0 disagreements, 0 sha drift | status/glm2-dcc-dirs16.md | 5d1d6cd |
| dt1-v41 | classic v4.1 DT1 decoder → 301/301 unique DT1s OK (was 295/301); d2data rerun 7,912 OK / 0 FAIL | status/glm2-dt1-v41.md | 53f5b64 |
| pl2-ds1-variants | classic PL2 + DS1 v12/v18 → engine-tolerant, PL2 17/17, DS1 2353/2353 | status/glm2-pl2-ds1-variants.md | 06b44d1 |
| import-census | 1.14d import census → 263/371 bound (70.9%), 46 stub, 62 missing; ordinal-import bug class | status/glm2-import-census.md | 5310916 |
| census-registrar | registrar-aware discovery → 314/371 bound (84.6%) | status/glm2-census-registrar.md | 12bf8d5 |
| adapter-w-twins | 25 W/file-mapping stdcall bodies → 21/21 lane names BOUND, 8,911 checks | status/glm2-adapter-w-twins.md | ce9e39f |
| process-family-min | honest KERNEL32 process family, new module → census is acceptance | status/glm2-process-family-min.md | 3038741 |
| advapi-registry | 16 missing ADVAPI32 rows as tier-2 real bodies → census acceptance | status/glm2-advapi-registry.md | 3038741 |
| ordinal-bindings | ordinal-keyed bindings → 29 thunks (WS2_32 24, DSOUND #1/#2, ijl11 #2/#3/#5), census-exact | status/glm2-ordinal-bindings.md | 3038741 |
| ijl11-abi | 3 imported ijl11 ordinals ABI-verified from the sidecar (__stdcall, 4/4/8) | docs/fleet/IJL11_ABI.md | c5aff88 |
| ijl11-register | honest-body ijl11 registrar + dispatcher parity | status/glm2-ijl11-register.md | 451f81a |
| contracts-graduate | ijl11 3 rows unverified→verified → catalogue 334: 319 verified / 15 partial / 0 unverified | status/glm2-contracts-graduate.md | 29a3880 |
| sidecar-abi | full export tables → 135 exports mapped, Game.exe imports 18, must-implement 18 | docs/fleet/SIDECAR_ABI.md | fc6c714 |
| sidecar-load | sidecar binding design → bind-don't-load verdict + G1-G6 characterization gate | docs/fleet/SIDECAR_LOADING.md | a40ac40 |
| bink-smack-register | 15 name-keyed binkw32/smackw32 imports → opt-in registrar, parity vs SIDECAR_ABI | docs/fleet/BINK_SMACK_REGISTER.md | 29a3880 |
| fls-family | Fls* surface → conclusive negative (zero imports); cookie 0xfff008e0 decoded | docs/fleet/FLS_FAMILY.md | 71d96b4 |
| tls-fidelity | TlsGetValue last-error discriminator fix (stall root cause), 17-row harness | status/glm2-tls-fidelity.md | 7524ef4 |
| getprocaddress-fidelity | GetModuleHandleA/GetProcAddress ring → 8/8 rows; stall suspects refuted | status/glm2-getprocaddress-fidelity.md | 641e003 |
| audio-evidence | production-path render evidence → 124-check deterministic pipeline | status/glm2-audio-evidence.md | 686fd3b |
| audio-sdl-bridge | real SDL3 dummy-driver callbacks drive the verified render path | status/glm2-audio-sdl-bridge.md | f6744ad |
| audio-session-compose | guest COM buffer drained by SDL callback → 157 checks | status/glm2-audio-session-compose.md | e74fbc5 |
| mixer-perf-bench | first tracked perf baselines → pinned 4-grid for mixer/wavfile hot paths | status/glm2-mixer-perf-bench.md | 84acfc4 |
| dispatch-budget | dispatch-counter budget view → 19.81 ns/dispatch median; seq_cst +0.99 ns | docs/fleet/DISPATCH_BUDGET.md | b5a93d9 |
| text-stack | string-TBL minimal reader → 612 checks | status/glm2-text-stack.md | 51b7296 |
| tbl-real-verify | tbl.c vs 29 real MPQ tables → structure faithful; recorded name-hash REFUTED | status/glm2-tbl-real-verify.md | 489124f |
| font-tbl | font-TBL ("Woo!\x01") decoder per formats.md §6 | status/glm2-font-tbl.md | 29a3880 (docs fabdb69) |
| font-raster | string→glyph→DC6 frame→surface blitting → 1305 checks, both compilers | status/glm2-font-raster.md | 926d16f |
| touch-cursor | pure C11 touch→cursor mapping module (superseded the never-launched apple-ios-input bench item) | status/glm2-touch-cursor.md | 55a8c2f |
| save-variant-matrix | d2s variant matrix → 38 authored cases / 113 checks, exhaustive truncation fuzz | status/glm2-save-variant-matrix.md | 6d3ff0d |
| d2s-real-verify | shipped parser vs real wave-41 sealed saves → all 4 checksums validate | status/glm2-d2s-real-verify.md | c0174b8 |
| apple-shell | plists/CMake/shader-stage/compile checks + CI wiring (supersedes terminal w28-identity-repair, Apple lane) | status/glm2-apple-shell.md | f114305 (base) |
| apple-phase2 | real-header phase 2 → 22 compile jobs green; sdl_shell member bug fixed | status/glm2-apple-phase2.md | e73f3fc |
| gallery-expansion | wave-44 gallery check → honest no-stage negative; 'record stage' kind proposed | status/glm2-gallery-expansion.md | 5d8c4fb |

## Verification-track roll-ups

- **Difftest (static-recomp, no boot):** monolith roll-up **128 fns / 118
  verified** across 5 sections (`docs/reversing/GAMEEXE_FLOAT_CORPUS.md`),
  then **119/128** after the FIST recognizer landed (`dc22319`); widen cut
  120 fns / 105 verified incl. first non-leaf evidence (7/8); 3-module
  predecessor 77/78 with the UNTRIAGED-LIVENESS rule landed.
- **Asset tiers:** DC6 pixel (celview 14 assets/300 frames) + DCC pixel
  (398 frames) + DCC exhaustive (679/679, 6,456 frames, 100.000%) + dirs16
  stratified (18 files over 14,405); DT1 v4.1 resolved 301/301, classic PL2
  17/17, DS1 v12/v18 engine-tolerant 2353/2353 — all sweep failure classes
  closed; 25,999-file sweep at 99.89% with 0 timeouts.
- **Adapter coverage:** import census 263/371 bound (70.9%) → 314/371
  (**84.6%**) via the census-registrar model, then the ordinal (29 thunks),
  ijl11 (3 verified rows registered), process-family and W-twins/process/
  advapi conversions pushed bound names further; contract catalogue 334
  rows at 319 verified / 15 partial / 0 unverified. TLS/Fls/GetProcAddress
  conversions: TlsGetValue fix landed, Fls conclusive negative,
  probe-ring 8/8 characterized.

## Integrity events (resolved)

- **Game.exe manifest sha256** was a bookkeeping error; forensic
  re-extraction proved on-disk == authoritative patch payload minus BNUpdate
  prefix, byte-exact; manifest corrected (commit `ce9e39f` message).
- **dt1 transient mid-state:** v4.1 decoder work entered the tree as a
  checkpoint mid-state (`5d1d6cd`) with in-flight d2pal/ds1 WIP explicitly
  excluded from failure claims (`29a3880`); resolved by the dt1-v41 report
  (301/301) and committed at `53f5b64` with zero v7.6 regressions.

## Carry-forward (next wave starts here)

- **In flight:** `glm2-rsrc-localalloc` (.rsrc walker +
  LocalAlloc/LocalFree; rostered Owned line, no files yet).
- **Rostered, not started:** `glm2-real-tier2` (COF/ANIMDATA/WAV),
  `glm2-gameexe-widen2` (+96 leaves; same-lane succession to terminal
  glm2-gameexe-widen), `glm2-dcc-remainder` (dirs≠1 remainder sweep),
  plus bench bullets `glm2-authenticode-stubs`, `glm2-revert-lst-probing`,
  `glm2-dt1-pixel-tier` (dt1-v41 NEXT).
- **Blocked:** `glm2-cine-staging` — needs the gallery owner to adopt the
  proposed read-only 'record stage' kind (see 5d8c4fb refusal + proposal).
- **Wiring proposals pending at owning lanes:** ordinal-bindings init
  (boot owner); ijl11-register / bink-smack-register call sites
  (winshim/dispatch owners); winshim aliases for the rsrc family;
  tbl-real-verify's refuted-hash follow-ups to text-stack.
- **Terminal at close (successors in the OWNER_INDEX proposal):**
  difftest-scale, gameexe-float-corpus, gameexe-widen, celview-spotcheck,
  apple-shell, and this lane (`glm2-ship-manifest`).

## OWNER_INDEX refresh — proposal skeleton (full fenced JSON: outbox/glm2-ship-manifest.md)

For `w35-owner-refresh`'s successor; honesty contract applies unchanged.
Wave-44 entries use `wave: 44`, `source: docs/FLEET_WAVE44.md`, and — the
roster carrying no delegated-task ids (native subagents) —
`task: "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)"`.
Contested edit-rights paths are assigned to one owner to avoid
`duplicate_path` (DIFFTEST_SCALE.md → difftest-recover; scale.py →
difftest-recover; compare.py → compare-fixes; pcodelift.py →
fist-recognizer), with shared edit rights noted per entry. The proposal
validates: `python3 tools/fleet_owner_index.py --manifest <block>` → exit 0.

Successions to record (successor → terminal predecessor, roster sentence):

| Successor | Superseded (terminal) | Roster sentence source |
|---|---|---|
| glm2-apple-phase2 | glm2-apple-shell | FLEET_WAVE44: "succession to terminal glm2-apple-shell" |
| glm2-apple-shell | w28-identity-repair | FLEET_WAVE44: "supersedes terminal w28-identity-repair" (Apple-CMake lane only) |
| glm2-difftest-recover | glm2-difftest-scale | FLEET_WAVE44: "same-lane successor to glm2-difftest-scale (terminal)" |
| glm2-fist-recognizer | glm2-gameexe-float-corpus | FLEET_WAVE44: "float-corpus lane terminal, this is its successor" |
| glm2-gameexe-widen2 | glm2-gameexe-widen | FLEET_WAVE44: "same-lane succession to terminal glm2-gameexe-widen" |
| glm2-dcc-pixel-tier | glm2-celview-spotcheck | status/glm2-dcc-pixel-tier.md: "succeeds glm2-celview-spotcheck" |

`w28-identity-repair`'s verbatim task id must be pulled from the wave-28
 records by the adopter; this manifest does not supply it or establish current task liveness.
