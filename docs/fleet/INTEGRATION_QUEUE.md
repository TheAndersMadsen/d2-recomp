# Integration queue — wave 15 refresh

> **SUPERSEDED (2026-10-10):** the live integration state is
> **docs/fleet/INTEGRATION_STATE.md** (v1.1+): world entry reached
> (Rogue Camp in-world, FleetHero.d2s created), the D2.LNG blocker
> closed (datafile loading + kernel32_rsrc lane), preflight 329/334
> with the last 5 ordinals queued via the contract re-seal. The
> wave-15 roster below is historical record.

Generated 2026-10-07 ~19:20 CEST by **w15-queue** (glm-5.3-flash). Base HEAD is
still `80c922e` (wave-10 fleet docs); **nothing is committed** — every package
below remains untracked or modified vs HEAD. This refresh replaces stale owner
pointers with the wave-15 roster, lists only quiescent commit candidates, and
records exact dependency closures and unfinished source changes. The entire
wave-12 refresh (699 lines, including the verbatim wave-11 triage appendix) is
preserved byte-for-byte in the section-7 appendix; where it conflicts with this
refresh, **this refresh wins**. I ran **no builds, no tests and no git writes**;
my only measurements are SHA-256 byte comparisons of live files against the
terminal manifests referenced below.

Verdict vocabulary (reports / root reruns / commits are distinct):

- **OWNER-REPORT** — result quoted from an owner's terminal status/outbox with
  named logs/snapshots. Not executed by me.
- **ROOT-RERUN** — root independently executed it (recorded in the wave-11
  root follow-up: 34 naming tests, 1,829-entry provenance validator, seven
  lifter regressions per compiler, probe-3 frame + input-log inspection).
- **CORROBORATED** — a second party reproduced it (steward final wave-11
  snapshot `20261007T164205Z-k6dmm5mg` 23/23, or smoke-verifier).
- **SUPERSEDED** — an earlier verdict no longer applies.
- **COMMITTED** — nothing carries this status yet; root has accepted nothing.
- **MY MEASUREMENT** — I hashed the live file today and compared it to a
  manifest; this proves byte-quiescence, never correctness or acceptance.

## 1. Owner-pointer replacements (stale → wave 15)

Per `docs/FLEET_WAVE15.md` (supersedes terminal predecessors only) plus the
still-active list. The historic sections below keep their old pointers.

| Stale pointer in P1–P13 / §5 | Current owner (wave 15) |
|---|---|
| boot-lead, w12-boot (boot lane) | **w15-world** — also `runtime/src/misc_adapters.c`(+header), `runtime/src/pe_image.c`, `runtime/include/d2r/pe_image.h` + their tests. **Sole actual boot / canonical `build/game`.** |
| net-winsock, w13-network (failed capacity, no report) | **w15-network** — Wave11 net-winsock paths + `docs/fleet/NET_PROTOCOL_ACCEPTANCE.md` |
| w12-adapters (winshim/kernel32 adapters) | **none in wave 15** — terminal packages stand; w15-network/w15-memory adopt its APIs |
| w12-session, w12-apple, w13-app-session | **w15-app-audio** — `platform/apple/**` (excl. licenses) + `docs/platform/apple.md`; `platform/host/game_session.*` now unowned (§6.2) |
| w12-drlg, w13-drlg | **w15-map-trace** — drlg harness paths only (not dt1/ds1) |
| w12-fp80, x87 | **w13-fp80-lifter still active** (retains pcodelift/cpu.h/x87 tests); fp80 bridge package terminal, no wave-15 owner |
| w12-difftest, w13-difftest | **w13-difftest still active** (terminal handoff posted; no successor) |
| w12-saves | **w15-save-db** — new standalone `d2s_itemdb` module; **no d2s/core edits** |
| storm-harness orphan | **w15-storm** |
| indirect-targets orphan | **w15-indirect** (terminal DONE, §3.A16) |
| mapview / gfx-harness orphan | **w15-mapview** |
| build-steward, w12-build-evidence | **w15-build** — Makefile, host.mk, `.github/**`, check_all.sh, BUILD.md, FLEET_STATUS.md |
| w12-protocol-tests | **w15-protocol-fixtures** — `tests/net/**` + PROTOCOL_FIXTURE_MANIFEST.md; acceptance doc moved to w15-network |
| w12-licenses | **w15-license-check** — THIRD_PARTY.md + `tools/check_third_party.py`(+test) |
| w12-xcheck, w13-xcheck | **w15-xcheck-sample** — bounded real-corpus run + `docs/fleet/XCHECK_BOUNDED_REAL.md` only; `tools/xcheck/**`, `tests/xcheck/**` unowned in w15 |
| w12-names-check, w12-cine | **still active, retain ownership** (w12-cine has posted no status) |
| integration-queue, w12-queue | **w15-queue** (this file) |

Still unowned in wave 15: `docs/reversing/BOOT_FORECAST.md` +
`metadata/boot_forecast/`, `tools/perf/` + PERF.md, `docs/research/SCOUT.md` +
`metadata/prior-art/scout.toml`, `tools/net/**` + `metadata/net/**` after the
P2 commit, `platform/host/game_session.*`, and all terminal packages' future
edits listed above. `d2r_mem_can_access` is **resolved** (§3.A1).

## 2. Current milestone — initial save created; D2.LNG blocks world entry

- **Confirmed milestone boundary moved from "captured hero-class selection"
  to "initial character-save creation"**: w12-boot selected Barbarian, entered
  name `FleetHero`, clicked OK and measured the 335-byte version-96 initial
  save (declared length 335, class 4, level 1, status 0x21, checksum 0xe952c478
  on run 1, stored==recomputed). Three frozen runs under `build/w12-boot/`
  (29/29 class-form steps, rc=4 watchdog by design; 34/39 create-world steps,
  guest-exit rc=0 at the LNG failure); `verify_evidence.py` PASS on all three
  incl. save header/checksum and published-source==candidate checks.
  **OWNER-REPORT** with reproducible frozen evidence — root has not rerun it.
- **World entry is BLOCKED at the LNG datafile loader**:
  `LoadLibraryExA("D2.LNG", NULL, 2)` → handle 0, LastError 126 (file exists in
  sandbox), game shows "Unable to start LNG manager." then `ExitProcess(0)`.
  Static path: caller `0x44c940` → load site `0x44c9c0` → error branch
  `0x44c9cb`. `misc_adapters.c` resolves registered modules only — no
  datafile/resource mapping. **Blocking: yes** for first world entry; owner is
  w15-world (real LoadLibraryExA datafile/resource loading; no success stub,
  no bypass, no JIT/emulator).
- Still true: no character-load/reload, gameplay, multiplayer, Apple-device or
  determinism claim has execution evidence anywhere in the fleet.

## 3. Quiescent commit candidates (root stages/commits; order = dependencies)

Every "verified" below means **my byte measurement today** (live file ==
owner's final recorded manifest entry) unless another class is given. File
lists are the owners' READY lists; re-check `git status` per file at staging —
the tree held 201 changed/untracked paths at ~19:08 CEST and is still moving.

### Batch A — independent packages

- **A1 w15-memory predicate** (3 files): `runtime/src/address_space.c`,
  `runtime/include/d2r/address_space.h`,
  `tests/astra_wave15/memory_access_test.c`. OWNER-REPORT (GCC+Clang
  C11/O1/Werror, ASan/UBSan, 214 nontrapping queries; frozen drift zero) +
  **verified**: live == published SHAs `dd646859…`, `48aebf39…`, `96334dda…`.
  Additive `d2r_mem_can_access`; existing API unchanged.
  **Closes** the wave-11/12 open decision "assign an address_space
  writable-predicate owner". Consumers adopt later — not a blocker for this
  commit. Land before A17 (seh dependency) and before any winsock/adoption
  rerun.
- **A2 naming + names-check** (12 files): the wave-11 P1 package (10 files) —
  34 tests + provenance validator **ROOT-RERUN** (passed), 6/6 sampled files
  byte-match the steward final snapshot (**verified**) — plus w12-names-check
  `tools/recomp/test_port_names.py` (42 tests OK, fresh-copy 31+11 skips) and
  `docs/reversing/MAC_TWIN.md` OWNER-REPORT.
  **Closes** the "track naming's validator" decision.
- **A3 net-protocol** (8 files): wave-11 P2 verbatim; `make test-net` 32 OK
  **CORROBORATED**; verify_image hashes reproduce **CORROBORATED**.
  `tests/net/test_dissect.py`/`make_synthetic.py` untouched since (not in any
  later drift list); w15-protocol-fixtures is adding *new* files under
  `tests/net/` (§4) — stage P2's two files as-is, new files come later.
- **A4 xcheck package** (11 files): w13-xcheck terminal (unsupported exit-4
  classification, 15 tests both compilers, CLI demo exit 1 on
  unsupported-only). OWNER-REPORT + **verified** 7/7 owned files byte-match
  `build/w13-xcheck/logs/input-hashes.txt`. Supersedes wave-12 P3's file list.
  w15-xcheck-sample's bounded run writes only its own doc/build dir.
- **A5 portability** (9 files): w12-portability terminal refresh (12 tests OK;
  86 commands / 0 failed). OWNER-REPORT. No wave-15 owner; supersedes wave-12
  P4's file list (which remains accurate for the freestanding headers only via
  its own list — stage w12-portability's READY list instead).
- **A6 fp80 bridge + fp80-lifter emitter (land together, bridge first)**:
  w12-fp80 6-file package (`fp80.h`, `fp80.c`, `tests/astra_wave12/fp80_test.c`,
  FP80.md + status/outbox; 288+511 checks, sticky mutant rejected,
  **OWNER-REPORT**) and w13-fp80-lifter 7-file package (`pcodelift.py`,
  `test_x87_regressions.py`, **new** `test_pcodelift_fp80.py`, `cpu.h`,
  LIFTER.md + status/outbox; opt-in `--x87 fp80`, default binary64 untouched,
  419/419 + 62/62 after the run02 re-audit, negative mutants rejected,
  **OWNER-REPORT**). **Verified**: live `pcodelift.py`==`878a050a…`,
  `cpu.h`==`87f24396…`, `test_x87_regressions.py`==`5176b519…` = run01/run02
  `final-hashes.json` tested==live; the fp80.c/.h bytes it tested (822ec292… /
  3a400dcd…) are the live w12-fp80 package bytes. **Supersedes** wave-12 P5
  (pcodelift `a89260a9…` is now historic). Keep default binary64 until
  executed-path evidence; integration proposal (x87="fp80" wiring, code_reader,
  fp80.c link) is the owner's NEXT to root.
- **A7 CRT package** (11 files): w12-crt terminal (99,122 lifted comparisons,
  34 proposed overrides, overrides remain `enabled=true` proposal only).
  OWNER-REPORT. Integration (dispatch plumbing) explicitly unresolved — commit
  does not claim it.
- **A8 saves package** (6 files incl. inherited untracked `d2s.c`/`d2s.h`):
  w12-saves terminal (113 checks, mutation tests, round-trip smoke).
  OWNER-REPORT. w15-save-db builds a separate itemdb module — no conflict.
- **A9 audio cluster (land together)**: w12-mixer package (MIXER.md +
  `sdl_audio.h` comment fix + 7 inherited untracked: mixer.c with the F2
  zero-init fix, mixer_test.c, wavfile.{c,h}, wavfile_test.c, sdl_audio.c;
  7295/59 checks, 8/8 audio lanes, D2R_SOUND_CLI leak-checked) **and** w12-audio
  package (7 files: dsound_adapters.{c,h}, audio_adapter_test.c, audio_run.py,
  AUDIO.md, AUDIO_STUBS.md; 13039/13012 checks + WAV proof). OWNER-REPORTs +
  **verified** live dsound/audio files == the final published-run
  `inputs.json` of w12-audio. **Supersedes** wave-12 P9+P10 (same bytes,
  repackaged + the DirectSound lifecycle hooks). In-boot dispatch/sound-on
  evidence remains open (w15-app-audio / w15-world).
- **A10 UI/session cluster**: wave-11 win-ui P11 package (7 files; backend
  struct grew — consumers recompile, positional initializers need trailing
  NULL) + w12-session package (game_session.{c,h,test}.c, host_video.h,
  HOST.md; frame/presentation/join PASS, ASan/UBSan) + w13-gfx package
  (d2gfx_driver.{c,test}.c, d2gfx_driver.h, GFX_HARNESS.md; 365/365 + negative
  control, h<=0 contract closes the session zero-handle observation). All
  **verified** byte-match their published manifests. w12-session's recorded
  "launch gate" handoffs carry over to w15-app-audio/w15-world.
- **A11 apple cluster**: apple-shell wave-11 38-file base package + w12-apple
  delta (apple_user32_input.{c,h}, checks/user32_controls_test.c,
  CMakeLists.txt, app_main.c, apple.md) + w13-app-session delta
  (apple_session.{c,h}, checks/session_test.c, CMakeLists.txt, app_main.c,
  apple.md). OWNER-REPORTs (GCC 13/13 + Clang 13/13 ctest, ASan/UBSan session
  check, validate.py 53 CMake paths). **Verified**: all six w13-app-session
  published files byte-match. Commit order inside the cluster: base, then
  w12-apple, then w13-app-session (later files win on CMakeLists/app_main/
  apple.md). Launch gate stays closed pending boot-owned runtime lifecycle.
  Future edits: w15-app-audio.
- **A12 SEH package** (6 files): w13-seh terminal (dispatch helper, resume
  contract, 4 lanes + 2 mutants). OWNER-REPORT + **verified** live
  seh.{h,c,test}.c == run snapshot hashes. **Depends on A1** (frozen against
  address_space.c e3408c2c…; A1 is additive and keeps those symbols — root
  still reruns the owner's two commands after staging both).
- **A13 adapter/socket cluster (strict order)**: P6 fixtures (2 files) →
  adapters package = wave-11 P7 9-file list with the w12-adapters reservation
  bytes: `winshim.c`==`5f2c6dff…`, `winshim_test.c`==`464afaad…`
  (**verified** vs `reservation-ugnhot_f/frozen-sha256.json`; 5 positive lanes
  + designed negative exit 1, fault injection 22, ASan leak checks;
  OWNER-REPORT), `winshim.h` live `a1a75b0f…` = the owner's own final
  comment-only addition documented in its `drift.json` (the frozen-manifest
  value `0d298b17…` predates publication). Do **not** stage the wave-11
  `749aff37…` winshim bytes — **superseded**. → then net-winsock package minus
  its test file: `winsock_adapters.{c,h}`, `winsock_inventory.py`,
  `winsock_verify.py`, SOCKETS.md, WINSOCK.md all **verified** byte-stable
  (`winsock_adapters.c`==`2f6809bd…`); wave-11 four-configuration matrix
  3/3×4 OWNER-REPORT. **`tests/astra_wave10/winsock_test.c` is IN FLIGHT**
  (w15-network appended a fresh-arena restart regression; live `fe577a63…` vs
  the wave-11 final `1c190b2d…`) — see §6.1 before staging it.
- **A14 boot package** (8 files): w12-boot terminal — `boot_probe.c`,
  `run_boot.py`, `boot_runner_test.py` **verified** byte-identical to the
  tested candidate; `metadata/boot/single-player-create.txt` published script
  (no recorded hash; verify_evidence.py PASSed "published script matches
  executed input" — OWNER-REPORT); BOOT_RUNNER.md, BOOT_PROGRESS.md + own
  status/outbox. Milestone/LNG facts in §2. Depends on A9–A13 landing first;
  any further boot is **w15-world's alone** on a fresh freeze.
- **A15 drlg reader package** (3 files + status/outbox): w13-drlg terminal
  (9 tests, DT1 audit 8/8 records, 25-cell residual isolated to collision
  record 3). OWNER-REPORT + **verified** run_drlg.py / drlg_harness_test.py ==
  frozen verified copies. `platform/host/drlg_harness.c` remains absent — the
  25-cell cause hunt is w15-map-trace's live lane.
- **A16 indirect package** (8 files + 2 inherited: reviewed.toml,
  targets.toml, `complete=false` preserved): w15-indirect terminal (32 tests,
  canonical dispatch 0/46 + archive 0/46 recorded honestly; private 46/46 is
  historical). OWNER-REPORT, terminal, stopped. Supplement promotion stays a
  w15-world decision (none justified by the LNG blocker).
- **A17 map/unit asset packages**: w13-map-assets (9 files; dt1/ds1 suites +
  shared-rule PASS, real-data smokes) and w13-unit-assets (11 files; cof/
  animdata/unitcomp PASS, ASan/UBSan, real-data smoke). OWNER-REPORTs, all
  runtime files currently untracked — stage whole. No wave-15 owners.
- **A18 difftest package** (4 files + status/outbox): w13-difftest bounded
  handoff (23-method harness both compilers, prefix N+1 pre-state fix with
  before/after regression, interior-state oracle, honest fail=2 pass=1 limits
  reports). OWNER-REPORT + **verified** compare.py/test_difftest.py == frozen
  tested copies. Depends on pcodelift: its evidence froze the pre-fp80-lifter
  `a89260a9…`; the emitter change claims default-lane equivalence (default
  PASS both compilers in run01) — root reruns the owner's two harness commands
  after A6+A18 are staged, or stages A18 before A6. Not yet run: difftest
  limits vs the new emitter.
- **A19 fleet evidence docs**: `docs/fleet/BUILD_EVIDENCE_W12.md`
  (w12-build-evidence terminal collection — historical, bit-exact for the
  frozen 23/23 snapshot only) and `docs/THIRD_PARTY.md` (w12-licenses
  terminal; SoftFloat/SDL/Abyss entries). OWNER-REPORTs. Future edits:
  BUILD evidence → w15-build; THIRD_PARTY.md → w15-license-check.
- **A20 NET_PROTOCOL_ACCEPTANCE.md**: w12-protocol-tests terminal draft.
  OWNER-REPORT (fixture gate + 5 acceptance checks; **no game Host/Join
  executed**). w15-network now owns it and must correct the unsupported
  directional/opcode assumptions from local primary evidence before any
  acceptance run — commit the draft as the recorded baseline, corrections
  follow as the owner's delta.

### Gate G (after the batches root accepts) — superseded until w15-build publishes

The wave-12 gate G and the steward 23/23 snapshot are **historical**: ~27+
files changed after it (w12/w13/w15 lanes). w15-build's mission owns the fresh
frozen aggregate GCC/Clang acceptance snapshot (incl. the `LDLIBS_mixer`
pthread fix and the missing `make test-winsock` coverage) plus drift and
fixture-incomplete classification. Until that lands, root's per-package
staging gate is each owner's own verify commands (quoted in the statuses)
plus `python3 tools/repo_guard.py tree`. A fresh actual boot is never part of
gate G — w15-world alone, on the accepted frozen tree.

## 4. Unfinished source changes (in flight — NOT commit candidates)

- `tests/astra_wave10/winsock_test.c` — w15-network's restart regression is
  live but unreported (no `status/w15-network.md` yet); its outbox records the
  dependency-drift stop and the adoption plan (§6.1).
- w15 lanes with build activity but no published sources yet (build dirs only):
  w15-world (LNG loader lane — `misc_adapters.c`/`pe_image.*` untouched as of
  ~19:15), w15-app-audio, w15-map-trace, w15-save-db, w15-storm,
  w15-protocol-fixtures (new `tests/net/test_fixture_repro.py` +
  `fixture_manifest.json` + PROTOCOL_FIXTURE_MANIFEST.md drafted),
  w15-mapview (`tools/mapview.py` edited, no status), w15-build
  (BUILD.md / check_all.sh / FLEET_STATUS.md edited, no status).
- w12-cine — still active, **no status ever posted**; inherited untracked
  `platform/host/cine.{h,cine_ffmpeg.c,cine_test.c}` are not commit-ready.
- Owner-less modified files must not be staged from stale claims; if a file
  above is not in any owner's READY list, leave it for the owner's report.

## 5. Superseded verdicts (delta vs the wave-12 refresh below)

| Wave-12 refresh said | Now |
|---|---|
| §1 milestone = captured hero-class selection; P13 boot-lead is last word | **SUPERSEDED** — initial save creation measured (§2); boot package is w12-boot's, next boot is w15-world's |
| P5 lifter: pcodelift `a89260a9…`, flag-summary constraints | **SUPERSEDED** — w13-fp80-lifter union (A6); old SHA historic |
| P7 adapters: winshim `749aff37…` "do not split" | **SUPERSEDED** — w12-adapters reservation bytes (A13); split guidance replaced by A13's two-file winshim closure |
| P8 net-winsock 9 files READY | **PARTIALLY SUPERSEDED** — 8 files byte-stable; winsock_test.c in flight (§6.1) |
| §6.1 ROOT: assign address_space predicate owner | **RESOLVED** — w15-memory DONE (A1) |
| §6.2 validator tracking proposal | **RESOLVED** — tracked `test_port_names.py` (A2) |
| §5 w12-track table | **SUPERSEDED** — §1 mapping table above |
| w12-session "session API missing" blocker for Apple launch | **PARTIALLY RESOLVED** — game_session + apple_session packages exist (A10/A11); boot-owned lifecycle still open, gate closed |
| gate G with steward snapshot as freshest aggregate | **SUPERSEDED** — wait for w15-build's fresh snapshot |
| w13-network "review acceptance draft" task | **SUPERSEDED** — no report was published (failed capacity); w15-network resumed it |

## 6. Open root decisions and cross-owner items

1. **Staging A13's drifted test file**: either wait for `status/w15-network.md`
   (it inherits the net-winsock READY list and will republish), or stage the
   wave-11 test bytes explicitly accepting w15-network's unverified addition.
   Root's call; the other eight A13/A12-cluster files are unaffected.
2. **`platform/host/game_session.*` ownership**: w13-app-session (terminal)
   was the last owner of the w12-session∪w12-apple union; wave 15 assigns only
   `platform/apple/**` + apple.md to w15-app-audio. The platform/host session
   paths have no wave-15 owner — root assigns or leaves terminal.
3. **Residual unowned set** (unchanged from wave-12 §6.3 minus resolved rows):
   BOOT_FORECAST.md + metadata/boot_forecast/ (finding itself already
   addressed by w12-boot's LSTATUS/HRESULT reclassification), tools/perf/ +
   PERF.md, docs/research/SCOUT.md + scout.toml, tools/net/** +
   metadata/net/** (post-P2; only tests/net is w15-owned), FLEET_STATUS.md is
   now w15-build's (in flight). **ROOT: commit as-is, fold, or leave.**
4. **Indirect 46-target supplement**: canonical coverage is honestly 0/46
   (A16); promotion is w15-world's decision only if an executed path requires
   it. The current LNG blocker does not involve those targets.
5. **media-maintenance→adapters countersign request** (wave-12 §6.5): drop —
   both lanes are terminal with the F2 fix corroborated in the steward
   snapshot; w15-build's fresh aggregate supersedes any countersign.

## 7. Historic appendix — wave-12 refresh (superseded, verbatim)

Everything below the marker is the wave-12 refresh exactly as w12-queue left
it (699 lines: 356 refresh + 343-line verbatim wave-11 triage including the
root follow-up preamble). Owner pointers, file hashes, package lists and gate
commands in it are **superseded by §§1–6 above** wherever they conflict; the
appendix is kept unmodified for provenance because nothing is committed and
git holds no earlier copy. Do not execute from this section.

---8<--- wave-12 refresh (verbatim) ---8<---
# Integration queue — wave 12 refresh

Generated 2026-10-07 ~18:52 CEST by **w12-queue** (glm-5.3-flash). Base HEAD
`80c922e` (wave-10 fleet docs). **No package is committed and root has not
globally accepted any package** — every candidate below is untracked or
modified vs HEAD. This refresh supersedes the wave-11 triage, which is kept
verbatim in the appendix (section 7), including the root follow-up embedded at
its top. I ran **no builds, no tests and no git writes**.

Verdict vocabulary (used throughout):

- **OWNER-CLAIM** — result quoted from the owner's terminal status/outbox with
  a named log/snapshot path. Not executed by me.
- **ROOT-RERUN** — root independently executed it (recorded in the root
  follow-up at the top of the appendix: 34 naming tests, the 1,829-entry
  provenance validator, seven lifter regressions per compiler, probe-3 frame +
  12/12 input-log inspection).
- **CORROBORATED** — a second party reproduced it: build-steward's final wave-11
  aggregate snapshot `build/build-steward-wave11/20261007T164205Z-k6dmm5mg`
  (23/23 PASS, gcc+clang) or smoke-verifier's frozen reproductions
  (`docs/fleet/status/smoke-verifier.md`).
- **SUPERSEDED** — an earlier verdict no longer applies.
- **COMMITTED** — nothing carries this status yet.

Mtimes were used only to bound snapshot validity, never as acceptance. SHAs
marked "my measurement" were computed by me on the live tree just now.

## 1. Global state at snapshot (~18:52 CEST)

- `git status --porcelain=v1 | wc -l` → **160** changed/untracked paths (136 at
  18:45, 156 at 18:55 per the wave-11 triage; the tree is still growing —
  wave12 build dirs `build/w12-{audio,difftest,seh}` exist).
- Hash drift check, live tree vs terminal-recorded values (**my measurement,
  all match — no drift on the critical path**):
  - `runtime/src/winshim.c` = `749aff37…d4202f` = adapters' and net-winsock's
    final recorded winshim SHA.
  - `tools/recomp/pcodelift.py` = `a89260a9…b36f03b` = lifter's final
    recorded SHA.
  - `platform/host/boot_probe.c` = `bdc391f2…` = boot-lead's recorded frozen
    probe SHA.
  - `build/game/libgame114b.a` = `aa714de2…0e89d` = boot-lead's recorded
    canonical library SHA (canonical build not rebuilt).
- Steward final aggregate `20261007T164205Z-k6dmm5mg`: **23/23 PASS** — gcc and
  clang `poc test runtime host`, `runtime-sanitize`, kernel32 sync/files
  sanitizer lanes, all four `test-audio-adapters*` lanes, repo-guard. I
  re-hashed 9 of its frozen sources (winshim.c, pcodelift.py,
  game114b_names.toml, mixer.c, sdl_audio.c, kernel32_sync_test.c,
  winsock_adapters.c, run_boot.py, boot_probe.c): **9/9 byte-identical to the
  live tree**. The gate therefore covers the terminal package bytes for this
  (bounded) sample; root should still diff `source-sha256.json` against staged
  files at commit time and rerun any lane whose file drifted after 18:42 CEST.
- **F1 (stale sync/files registration tables) and F2 (mixer.c:504 GCC O1
  maybe-uninitialized) are CLEARED.** adapter-tests and media-maintenance
  posted terminal DONE reports; the previously failing lanes pass in the
  steward final snapshot on both compilers. Wave-11 §F is historical.
- Milestone boundary: **captured hero-class selection is the confirmed
  milestone** (ROOT-RERUN frame/input-log inspection + boot-lead verified-2:
  12/12 steps, hero-class shot). No character creation, save, world entry,
  gameplay, networking, Apple-device or determinism claim has execution
  evidence. Boot runs end `blocked rc=4` at the watchdog **by design** — that
  is not a success exit.

## 2. Superseded wave-11 verdicts

| Old verdict | Status now |
|---|---|
| A1 boot-lead docs READY; run_boot/boot_probe "in progress" | **SUPERSEDED** — boot-lead terminal 8-file package (P13) |
| A5 audio-adapters READY but blocked on mixer fix | Blocker cleared by media-maintenance; commit P9+P10 together |
| B1 adapters Batch A "superseded, republish" | **SUPERSEDED** — adapters terminal package (P7), 26/26 dual-compiler lanes incl. the peer fixtures |
| B2 net-winsock "READY claim predates edits" | **SUPERSEDED** — net-winsock terminal 9-file package (P8), fully refreshed after the winshim event-list change; zero final drift |
| B3 asset-finisher list "superseded" | mixer/sdl_audio set re-claimed and DONE by media-maintenance (P9); remaining orphans now have wave12 owners (§5) |
| §F1/F§F2 global blockers | **CLEARED** (§1) |
| §G ownership gaps | Most resolved by the wave12 roster; residual list in §6 |

## 3. Concrete integration order

Root alone stages/commits. Packages are independently committable in batch
order; dependencies must not be inverted. File lists are the owners' READY
lists verbatim (see each `docs/fleet/status/<owner>.md`); I checked membership
and mtimes but did not re-verify each file's contents.

### Batch A — independent, highest corroboration

**P1 naming** (10 files + status/outbox): `tools/recomp/port_names.py`,
`tools/recomp/version_match.py`, `tools/recomp/test_version_match.py`,
`tools/recomp/mac_twin.py`, `metadata/names/game114b_names.toml`,
`metadata/names/game114b_modules.toml`, `metadata/names/fleet_verified.toml`,
`metadata/version_map/README.md`, `docs/reversing/VERSION_MAP.md`,
`docs/reversing/NAMES.md`.
Evidence: 34 tests and the 1,829-entry provenance validator **ROOT-RERUN**
(passed); byte-identical determinism sha256 over two `port_names.py port`
runs **OWNER-CLAIM**. Placeholder-primary defect fixed with exactly one tracked
entry renamed. `build/naming-wave11/validate.py` is ignored — tracking
proposal in §6.

**P2 net-protocol** (8 files + status/outbox): `docs/reversing/MULTIPLAYER.md`,
`metadata/net/packet_sizes_114b.json`, `metadata/net/functions_114b.json`,
`tools/net/dissect.py`, `tools/net/verify_image.py`, `tools/net/README.md`,
`tests/net/test_dissect.py`, `tests/net/make_synthetic.py`.
Evidence: `make test-net` 32 OK **CORROBORATED** (steward 161511Z ×2;
smoke-verifier 32/32); `verify_image.py` PASS with identical hashes
**CORROBORATED** (smoke-verifier). Static facts only — no live
interoperability claim. Future `tests/net/**` edits belong to
w12-protocol-tests.

**P3 abyss-harvest** (9 files + status/outbox):
`docs/research/prior-art/abyssengine.md`,
`metadata/prior-art/abyssengine.toml`,
`tools/xcheck/{abyss_inventory,abyss_xcheck,abyss_stages}.py`,
`tools/xcheck/{abyss_xcheck,abyss_stages}.c`,
`tests/xcheck/{test_abyss_xcheck,test_abyss_stages}.py`.
Evidence: 12 tests OK, gcc and clang **CORROBORATED** (steward; smoke-verifier).
The real-corpus sweep (457/95) stays optional and is not an all-green gate.
Future edits: w12-xcheck.

**P4 ios-portability** (13 files + status/outbox):
`docs/platform/IOS_PORTABILITY.md`,
`tools/portability/{scan,check,check_fleet}.py`,
`tools/portability/freestanding/{math,stdio,stdlib,string,time}.h`,
`tests/portability/{test_scan.py,arena_test.c,apple_abi.c,cine_alignment_test.c}`.
Evidence: 7 tests OK; `check.py --samples 0` → 76 commands, 0 failed
**CORROBORATED** (smoke-verifier; +1 command vs owner's 75 — recorded drift,
green either way). No SDK/device proof exists anywhere. Future edits:
w12-portability.

**P5 lifter** (4 files + status/outbox): `tools/recomp/pcodelift.py`,
`tools/recomp/test_pcodelift_flags.py`, `runtime/include/d2r/cpu.h`,
`docs/reversing/LIFTER.md`.
Evidence: seven flag regressions per compiler **ROOT-RERUN** (passed); 178
semantic cases, 32 regressions / 1,496 native samples, 2×17,280 shift-flag
samples, 411 x87 supported / 8 documented gaps, cpu_test under UBSan both
compilers, final live dependency drift `[]` **OWNER-CLAIM** (frozen snapshot);
live pcodelift.py matches the recorded SHA (**my measurement**).
Integration constraints: keep whole-module flag summaries default-off until
executed-path evidence justifies enabling; `cpu.h` changed (comment-only per
owner) — consumers that froze on the older header (win-ui snapshot) must
recompile.

### Batch B — adapter/socket cluster (strict order)

**P6 adapter-tests** (2 files + status/outbox):
`tests/claude_wave4/kernel32_sync_test.c`,
`tests/glm_wave1/files_adapter_test.c`.
Evidence: 29-row sync table derived from
`metadata/win32-import-contracts.json` (not the implementation dump),
bounds-safe positional loop, negative controls (+1 appended row → clean count
FAILs; +1 middle row → positional FAILs, no segfault), O0 + ASan/UBSan on both
compilers **OWNER-CLAIM**; also green inside adapters' frozen closure and in
the steward sanitizer lanes **CORROBORATED**. Land with/before P7.

**P7 adapters** (9 + 2 files): `runtime/include/d2r/winshim.h`,
`runtime/src/winshim.c`, `runtime/src/winshim_test.c`,
`runtime/src/kernel32_files_adapters.c`,
`runtime/src/kernel32_sync_adapters.c`,
`tests/claude_wave4/kernel32_memory_test.c`,
`docs/reversing/adapters/IOCP.md`,
`docs/reversing/adapters/KERNEL32_FILES.md`,
`docs/reversing/adapters/KERNEL32_SYNC.md`; plus status/outbox. Do **not**
stage a winshim-only subset as the old "Batch A" — the winshim files carry the
IOCP event-delivery fix and old-A changes together.
Evidence: 26/26 dual-compiler lanes in `build/adapters-wave11/final-taeux8aj`
(incl. P6 fixtures, native winsock, owned matrix 15/15), ASan/UBSan winshim +
raw winsock, negative control fails exactly as designed **OWNER-CLAIM**;
sanitizer + sync/files lanes **CORROBORATED** (steward final snapshot); live
winshim.c matches the final recorded SHA (**my measurement**).
The known next defect — completion packets are not reserved before accepting
I/O — is inherited by w12-adapters; do not block P7 on it.

**P8 net-winsock** (7 files + status/outbox): `runtime/src/winsock_adapters.c`,
`runtime/include/d2r/winsock_adapters.h`,
`tests/astra_wave10/winsock_test.c`,
`tests/astra_wave10/winsock_inventory.py`,
`tests/astra_wave10/winsock_verify.py`,
`docs/reversing/adapters/SOCKETS.md`, `docs/reversing/adapters/WINSOCK.md`.
Evidence: 4 configurations × 3/3 suites in
`build/net-winsock-wave11/final-w3p841c2` (two-process loopback, 30 ordinals,
256 ordered cancellation completions), zero final dependency drift
**OWNER-CLAIM**; its recorded winshim dependency SHA equals the live file
(**my measurement**). Depends on P7 (IOCP resolver/cancel API).
Gap: the steward final snapshot contains no `make test-winsock` lane — add it
to gate G.

### Batch C — audio cluster (land together)

**P9 media-maintenance** (4 tracked files + status/outbox):
`runtime/src/mixer.c` (**untracked — stage the whole file**: inherited wave10
mixer + the 4-line zero-init fix), `platform/host/sdl_audio.c` (new),
`runtime/src/mixer_test.c` and `platform/host/sdl_audio.h` (owned, untouched,
untracked — stage with the package per owner).
Evidence: F2 fix verified at -O0/-O1/-O2/-Os on both compilers with
`-Wall -Wextra -Werror -pedantic`; mixer_test 7295 checks / 0 failures across
normal, ASan/UBSan and TSan; DirectSound + SDL audio lanes ×8 green; per-file
dependency hashes recorded, only mixer.c drifted **OWNER-CLAIM**; all four
audio lanes pass on both compilers in the steward final snapshot, whose frozen
mixer.c/sdl_audio.c are byte-identical to live (**my measurement**).
`d2r_sound_main` remains declared-but-unimplemented under `D2R_SOUND_CLI`
(pre-existing; nothing builds with it — w12-mixer re-checks).

**P10 audio-adapters** (terminal wave10; 7 files + status/outbox):
`runtime/include/d2r/dsound_adapters.h`, `runtime/src/dsound_adapters.c`,
`tests/astra_wave10/audio_adapter_test.c`, `tests/astra_wave10/audio_run.py`,
`tests/astra_wave10/audio_inventory.py`,
`docs/reversing/adapters/AUDIO.md`, `docs/reversing/adapters/AUDIO_STUBS.md`.
Evidence: 12,916 checks + exact WAV proof **CORROBORATED** (smoke-verifier ×3
configs; steward ×4 lanes); SDL backend lane 12,946 checks against the
published P9 `sdl_audio.c` **CORROBORATED** (smoke-verifier snapshot B).
Owner dependency ("multi-voice mixer fix lands with the adapter") is satisfied
by staging P9 in the same batch. No game/iPhone audio claim; in-boot dispatch
integration remains a request to the boot owner (w12-boot).

### Batch D — UI/shell

**P11 win-ui** (7 files + status/outbox): `runtime/include/d2r/user32shim.h`,
`runtime/src/user32shim.c`, `runtime/src/user32shim_test.c`,
`platform/host/user32_host_input.h`, `platform/host/user32_host_input.c`,
`tests/claude_wave4/user32_host_input_test.c`,
`docs/platform/USER32_INPUT.md`.
Evidence: 4,625-check virtual-input suite + user32shim tests, both compilers,
frozen snapshot with recorded drift **OWNER-CLAIM**.
Integration constraints: the backend struct **grew** — all consumers (boot
probe, Apple shell) must recompile, and positional backend initializers need a
trailing NULL. Virtual input is exactly the seam w12-apple/w12-session build
on; the synchronized frame/session API is explicitly **not** delivered and is
w12-session's mission. host_main remains a worker-rendered demo.

**P12 apple-shell** (38 files — owner list verbatim in
`docs/fleet/status/apple-shell.md`): `platform/apple/**` sources, cmake,
plists, entitlements, licenses and checks, `docs/platform/apple.md`,
`docs/THIRD_PARTY.md`, + status/outbox.
Evidence: GCC/Clang 11/11 ctest, `validate.py` PASS (47 CMake paths, 3 plists
+ 2 iOS entitlement modes) **OWNER-CLAIM** (frozen closure-24mhj6kf). Its
frozen fleet-gate failure is the **since-cleared F1** — the old failure log is
not evidence against the current tree; root re-freezes for the fresh gate. No
Apple SDK/device execution exists on this machine; game launch stays
configuration-blocked pending the session API. Future edits: w12-apple
(`docs/THIRD_PARTY.md` moves to w12-licenses).

### Batch E — boot (last; consumes B/C/D)

**P13 boot-lead** (6 files + status/outbox): `platform/host/boot_probe.c`,
`tools/recomp/run_boot.py`, `tests/claude_wave4/boot_runner_test.py`,
`metadata/boot/single-player.txt`, `docs/reversing/BOOT_RUNNER.md`,
`docs/reversing/BOOT_PROGRESS.md`.
Evidence: verified-2 frozen run (193,416,457 imports, 881 presents, 12/12
script steps, hero-class frame; watchdog rc=4 by design) with complete
hash manifests **OWNER-CLAIM**; live `boot_probe.c` matches the recorded
frozen probe SHA and the canonical library SHA is unchanged (**my
measurement**). verified-2 detected concurrent winshim drift mid-run
(`live-drift.json`); winshim has been byte-stable since and now equals both
terminal SHAs. Root must still rerun `boot_runner_test.py` +
`boot_probe_test.py` plus the two C11 `-Werror` compile checks on a fresh
freeze after P6–P12 land, per the owner's handoff. Actual further boots are
w12-boot's lane alone; the empty-sandbox 23,679-call baseline is history.

### Gate G — after the batches root accepts

```sh
python3 tools/repo_guard.py tree                          # clean, 0 violations
./tools/check_all.sh --target poc --target test --target runtime --target host --no-sanitize
./tools/check_all.sh --cmake "$PWD/build/apple-shell/tools-venv/bin/cmake" --probe
make test-winsock test-winsock-sanitize                   # absent from steward's final snapshot
nice -n 10 python3 tests/astra_wave10/winsock_verify.py --cc gcc    # repeat: clang, + --sanitize
python3 build/adapters-wave11/final-taeux8aj/verify.py    # frozen 13-lane reproduction
# diff staged files against
# build/build-steward-wave11/20261007T164205Z-k6dmm5mg/source-sha256.json
# and rerun any lane whose inputs drifted after 18:42 CEST.
```

Plus each package's own verify commands from its status file before staging it.
A fresh actual boot is **not** part of gate G; it belongs to w12-boot against
root's accepted, frozen tree.

## 4. Drift ledger (facts, not acceptance)

- Live == recorded terminal SHAs for winshim.c, pcodelift.py, boot_probe.c,
  libgame114b.a (**my measurement**) — no drift on the sampled critical path.
- Steward final snapshot vs live: 9/9 sampled sources byte-identical. Full
  comparison is root's `source-sha256.json` check at commit time.
- boot-lead verified-2 observed winshim.c mid-run drift (event array →
  allocation-free list); adapters and net-winsock both refreshed after it; the
  file has been byte-stable since and matches both owners' final SHAs.
- smoke-verifier recorded +1 command drift in ios-portability `check.py`
  (76 vs 75) — green either way.
- `docs/fleet/status/build-steward.md` still carries a wave-10 header (16:09)
  although the final 23/23 snapshot (18:42 CEST) is announced in its outbox
  and lives under `build/build-steward-wave11/`. Label drift only — flagged,
  not edited (not my file).
- Tree grew 136 → 156 → 160 changed/untracked paths between 18:45 and ~18:52
  while wave12 agents started. Re-check `git status` for the exact P1–P13
  files immediately before staging; a package file edited after its owner's
  terminal posting would need republication.

## 5. Wave12 tracks — expected touchpoints (no READY claims exist)

No `docs/fleet/status/w12-*.md` exists as of snapshot; none of the rows below
is verified. `build/w12-{audio,difftest,seh}` show activity only.

| Track | Inherits / touches | Queue note |
|---|---|---|
| w12-boot | wave11 boot-lead ownership (alone canonical build/boot) | P13 is its baseline; next boot task: class click → name → creation form, per boot-lead NEXT |
| w12-adapters | wave11 adapters ownership | inherited next defect: reserve completion packets before accepting I/O |
| w12-session | win-ui + platform/host game_session | owns THE open blocker for Apple launch (synchronized guest-frame capture, main-thread session API) |
| w12-apple | platform/apple/** | integrates P11 virtual input; keep launch gate closed until a session API exists |
| w12-fp80 | fp80 API + softfloat | 8 documented binary64 bridge gaps (lifter x87 summary) |
| w12-seh | SEH | lifter's landing-pad proposal open; non-local resume requirements wanted |
| w12-crt | crt-native | 78,574-comparison result is historical; override dispatch integration open |
| w12-difftest | tools/recomp/difftest/** | inherits the former unowned wave10 modifications |
| w12-drlg | drlg harness | 279 collision-cell divergence unresolved (historical) |
| w12-audio | DirectSound/SDL lifecycle | P9+P10 are its baseline; boot registration request routes to w12-boot |
| w12-mixer | mixer/wavfile/sdl_audio + headers | repackage P9; both-compiler reruns; D2R_SOUND_CLI leak check |
| w12-saves / w12-map-assets / w12-unit-assets / w12-cine | former asset-finisher orphans | inherit d2s; dt1/ds1; cof/animdata/unitcomp; cine respectively |
| w12-protocol-tests / w12-portability / w12-xcheck / w12-names-check / w12-licenses / w12-build-evidence | their areas | refresh/verify missions; names-check creates `docs/reversing/MAC_TWIN.md`; build-evidence owns the GCC/Clang gate evidence doc |

## 6. Open cross-owner requests and root decisions

1. **address_space writable predicate** (`d2r_mem_can_access` or equivalent in
   `runtime/src/address_space.{c,h}`) — needed by net-winsock (WSAEFAULT
   preflight) and adapters (IOCP protected-output preflight). The file has no
   wave12 owner. **ROOT: assign.**
2. **Track naming's validator** — `build/naming-wave11/validate.py` is
   gitignored; a CI-able home in `tools/recomp/` or `tests/` needs a root
   assignment (naming is terminal; w12-names-check owns only
   `tools/recomp/test_port_names.py` + `docs/reversing/MAC_TWIN.md`).
3. **Still unowned after the wave12 roster**: `platform/host/storm_harness.c`,
   `tools/recomp/run_storm.py`, `tools/mapview.py`,
   `docs/reversing/BOOT_FORECAST.md` + `metadata/boot_forecast/`,
   `metadata/indirect/` + `tools/recomp/indirect_targets.py`(+test),
   `tools/perf/` + `docs/reversing/PERF.md`, `docs/research/SCOUT.md` +
   `metadata/prior-art/scout.toml`, `tools/net/**` + `metadata/net/**`
   (only `tests/net/**` is assigned), `docs/fleet/FLEET_STATUS.md`
   (wave-10 header, stale probe table). **ROOT: commit as-is, fold, or leave.**
4. **boot-forecast's stale-LastError finding** — effectively addressed:
   boot-lead's terminal report reclassified path summaries onto
   LSTATUS/HRESULT/Boolean/handle contracts (366 requests, 69 failed returns,
   not blockers) and dropped the misleading 144 count. The orphaned
   BOOT_FORECAST.md itself remains to fold or drop.
5. **media-maintenance asks adapters to countersign** the mixer zero-init fix
   (initialization only, no mixing-semantics change) — open, non-blocking;
   now spans w12-adapters/w12-mixer awareness.
6. **lifter → boot owner**: decide promotion of the private 46-gap indirect
   supplements; keep flag summaries, SEH landing pads and any fp80 bridge
   opt-in until executed-path evidence exists.
7. Naming keeps the four fleet-verified net names as aliases of
   community-canonical primaries (net-protocol is terminal; no reply
   expected) — recorded, no action.

## 7. Historical appendix — wave-11 triage (superseded, verbatim)

Everything below the marker is the wave-11 triage exactly as it stood
(generated 18:45 CEST by integration-queue, plus the root follow-up preamble
root added after the wave-11 terminal reports). Where §§1–6 above conflict
with it — notably §B supersessions, §C in-progress rows, §F blockers and §I
commands — **this refresh wins**. Kept for provenance; do not commit or
execute from this section.

---8<--- wave-11 snapshot (verbatim) ---8<---
# Wave 11 integration queue — mechanical evidence triage

Root follow-up (2026-10-07, after wave11 terminal reports): the triage below is
a historical snapshot. Adapter-tests and media-maintenance have now published
completed fixes and verification; their previously listed blockers require a
fresh aggregate gate, not further duplicate repair. Net-winsock has republished
its nine-file terminal READY list with a final frozen four-configuration matrix;
use `status/net-winsock.md` instead of the superseded verdict in section B.
Root independently reran the 34 naming tests, the 1,829-entry provenance validator,
and seven lifter regressions with each compiler; all passed. Root also inspected
the probe-3 hero-selection frame and input log (12/12 script steps executed).
That establishes captured hero selection, not character creation or gameplay;
fresh boot reproduction and integration acceptance remain outstanding. No package
is committed or globally accepted by this follow-up.

Generated: 2026-10-07 ~18:45 CEST by **integration-queue** (glm). Base HEAD `80c922e`.
This is evidence triage, **not acceptance**. Every verdict below is derived from owner
status/outbox claims, `build/wave11-predecessor-statuses.json`, `git status`, `git diff`
file lists and file mtimes at triage time. I ran **no builds, no tests, no git writes**;
all quoted results are owner/steward-claimed and must be re-run by root before commit.

Evidence snapshot: 136 changed/untracked paths vs HEAD at ~18:45 CEST (≈30 modified
tracked files, rest untracked; 135 at 18:25). By 18:55 the count was 156 (113
untracked + 43 modified) — owners are adding files while you read this. Wave11 owner
activity verified by mtime: the tree is still being edited (mixer.c 18:35,
sdl_audio.c 18:36, run_boot.py/boot_probe.c 18:35, sync/files tests 18:37).
**Nothing listed in §B (superseded) or §C (in progress) may be committed.**

---

## A. Commit-ready candidates (owner claims + corroborating evidence)

### A1. boot-lead boot-progress docs — READY (docs-only)
- Owner: **boot-lead** (astra, wave11 active). Files:
  - `docs/reversing/BOOT_PROGRESS.md`
  - `docs/fleet/status/boot-lead.md`
- Claim: status 18:20 CEST marks both READY; BOOT_PROGRESS.md mtime 17:57 predates the
  claim (unedited since).
- Evidence: run table — run 2 (previous boot-lead) `--install-data` 11 MPQs:
  244,627,707 calls, main menu, 2,609 GDI presents, 800×600; run 3 (`probe-1`):
  604,143,029 imports, menu fully drawn incl. "v 1.14b", 2,603 presents, timeout 120 s
  idle in the menu message loop (recorded as progress, not a crash). Frame at
  `build/boot-lead/probe-1-frame.png` (ignored).
- Root rerun: docs need no rerun; to reconcile evidence root inspects ignored
  `build/boot-lead/probe-1*` and `build/boot-lead-wave11/reproduce-1` (fresh frozen
  reproduction in progress per boot-lead outbox 18:34, which reports probe-3 shots
  showing **Select Hero Class after a click at 400,307** — still unconfirmed by root).
- Caveat: `tools/recomp/run_boot.py` + `platform/host/boot_probe.c` are mid-edit
  (18:35); a fresh probe run exercises a moving harness. Do not cite one fresh run as
  determinism. Canonical `build/game/libgame114b.a` = commit 379471b (Oct 7 17:05),
  not rebuilt.

### A2. net-protocol passive dissector + research — READY (terminal owner, no wave11 owner)
- Owner: **net-protocol** (gpt-6-astra, wave10 **completed**; JSON summary green). Files:
  - `docs/reversing/MULTIPLAYER.md`
  - `metadata/net/packet_sizes_114b.json`, `metadata/net/functions_114b.json`
  - `tools/net/dissect.py`, `tools/net/verify_image.py`, `tools/net/README.md`
  - `tests/net/test_dissect.py`, `tests/net/make_synthetic.py`
  - `docs/fleet/status/net-protocol.md`, `docs/fleet/outbox/net-protocol.md`
- Evidence: `make test-net` → 32 tests OK (build-steward independently reproduced PASS
  twice, logs `build/build-steward/20261007T161511Z-{wlqz4tht,rq9vqmct}`);
  `python3 tools/net/verify_image.py priv/game/1.14b/PC/Game.exe --compare-114d
  priv/game/1.14d/Game.exe` → PASS (static facts; **no live interoperability claim**);
  repo_guard clean. Files unedited since terminal flush (18:18–18:21).
- Root rerun: `make test-net`; verify_image (needs priv/); `python3 tools/repo_guard.py tree`.

### A3. abyss-harvest prior-art research + xcheck — READY (terminal owner, no wave11 owner)
- Owner: **abyss-harvest** (gpt-6-astra, wave10 **completed**). 11 files:
  - `docs/research/prior-art/abyssengine.md`, `metadata/prior-art/abyssengine.toml`
  - `tools/xcheck/{abyss_inventory,abyss_xcheck,abyss_stages}.py`,
    `tools/xcheck/{abyss_xcheck,abyss_stages}.c`
  - `tests/xcheck/{test_abyss_xcheck,test_abyss_stages}.py`
  - `docs/fleet/status/abyss-harvest.md`, `docs/fleet/outbox/abyss-harvest.md`
- Evidence: `make -j3 test-xcheck` → 12 tests OK (gcc and clang lanes); upstream MIT
  engine built ARM64, ctest 1/1; TOML census 159 files verified; stage sweep 747
  sectors / 0 failures; repo_guard clean; isolated `poc test runtime` PASS. Real-file
  sweep 457 pass / 95 classified nonpassing is documented as **not** an all-green gate
  (optional rerun exits 1 by design).
- Root rerun: `make test-xcheck`; `CC=clang python3 -m unittest discover -s tests/xcheck`;
  TOML census one-liner; repo_guard. Optional: `abyss_xcheck.py --assets priv/game/1.14d --limit 40`.

### A4. ios-portability audit tooling — READY (terminal owner, no wave11 owner)
- Owner: **ios-portability** (gpt-6-astra, wave10 **completed**). 15 files:
  - `docs/platform/IOS_PORTABILITY.md`, `tools/portability/{scan,check,check_fleet}.py`,
    `tools/portability/freestanding/{math,stdio,stdlib,string,time}.h`,
    `tests/portability/{test_scan.py,arena_test.c,apple_abi.c,cine_alignment_test.c}`,
    status + outbox.
- Evidence: `python3 -m unittest discover -s tests/portability -v` → 7 tests OK;
  `tools/portability/check.py --samples 0` → 75 commands, 0 failed; repo_guard 0
  violations; `check_fleet.py` → `make -j3 poc test runtime` exit 2 (**expected until
  §F blockers clear** — that is the documented state, not a regression of this package).
- Root rerun: unittest discovery; check.py into a fresh unique out dir; repo_guard.
- Note: `runtime/include/d2r/fp80.h` (modified 18:10) is **not** in its READY list —
  that edit is unowned (see §G).

### A5. audio-adapters DirectSound adapter — READY, blocked by mixer fix (terminal owner)
- Owner: **audio-adapters** (gpt-6-astra, wave10 **completed**). Files:
  - `runtime/include/d2r/dsound_adapters.h`, `runtime/src/dsound_adapters.c`
  - `tests/astra_wave10/{audio_adapter_test.c,audio_run.py,audio_inventory.py}`
  - `docs/reversing/adapters/AUDIO.md`, `docs/reversing/adapters/AUDIO_STUBS.md`
  - status + outbox.
- Evidence: gcc `make test-audio-adapters` → 12916 checks 0 failures + WAV proof exact;
  clang lane PASS; gcc ASan/UBSan + SDL callback proof PASS (uses draft
  `build/asset-finisher/draft/sdl_audio.c`). Steward wired both targets.
- Blocker: plain GCC O1 lane fails in `runtime/src/mixer.c:504` (maybe-uninitialized,
  `-Werror`) — **not this package's file**; now owned by media-maintenance (§F2).
- Dependency stated by owner: the additive multi-voice mixer fix must land with this
  adapter. No game/iPhone audio claim; dispatch/host wiring into the boot remains an
  open request to boot-lead (§H).

---

## B. Claimed ready but SUPERSEDED — re-confirmation required before commit

### B1. adapters "Batch A" winshim semantics — status predates tree edits
- Owner: **adapters** (astra, wave11 active). Status (17:54, header still says "wave 10")
  marks READY: `runtime/src/winshim.c`, `runtime/include/d2r/winshim.h`,
  `runtime/src/winshim_test.c`, `tests/claude_wave4/kernel32_memory_test.c`.
- Supersession: those files were edited **after** the status (winshim.h 18:00,
  winshim.c 18:01, winshim_test.c 18:07), as were `runtime/src/kernel32_sync_adapters.c`
  (18:09) and `runtime/src/kernel32_files_adapters.c` (18:09). The tree now also
  contains the IOCP engine + `d2r_overlapped_set_socket_resolver`/`d2r_overlapped_cancel_handle`
  API (adapters outbox), which net-winsock's passing tests already consume.
- Verdict: **not commit-ready.** Verify commands exist and stay valid:
  `python3 build/adapters/ck.py all` (gcc+clang, 13 lanes ×2), `make test-winshim-semantics
  test-virtualalloc-reserve test-winshim-layout test-threads test-owned-adapters
  test-adapter-contracts` — but adapters must republish READY against the current tree.

### B2. net-winsock native Winsock sources — READY claim predates 18:25 edits
- Owner: **net-winsock** (astra, wave11 active). Status (18:10) marks READY:
  `runtime/src/winsock_adapters.c`, `runtime/include/d2r/winsock_adapters.h`,
  `tests/astra_wave10/winsock_test.c`, `tests/astra_wave10/winsock_inventory.py`,
  `tests/astra_wave10/winsock_verify.py`; docs (WINSOCK.md) explicitly "still forthcoming".
- Supersession: winsock_adapters.c/.h + WINSOCK.md edited 18:25 (after status);
  SOCKETS.md 18:14. Steward's measured `test-winsock` PASS (gcc 1.82 s, sanitizer
  7.63 s, logs `build/build-steward/20261007T161948Z-2ckq4hs2/`) predates those edits.
- Dependency: adapters' winshim.c IOCP APIs (B1) — must commit together.
- Verdict: **not commit-ready.** Root reruns after owner republishes:
  `nice -n 10 python3 tests/astra_wave10/winsock_verify.py --cc gcc` / `--cc clang` /
  `--cc gcc --sanitize`, and `make test-winsock test-winsock-sanitize`.

### B3. asset-finisher READY list — superseded by wave11 ownership + newer edits
- asset-finisher (wave10 opus, **failed** on rate limit) posted a READY list at 18:09
  covering `d2s.*`, `mixer.*`, `unitcomp_test.c`, `cine*`, `sdl_audio.h`.
- Wave11 supersedes: mixer.c/mixer_test.c/sdl_audio.c/sdl_audio.h → **media-maintenance**
  (already editing: mixer.c 18:35, sdl_audio.c 18:36). Remaining files (mixer.h, d2s.*,
  unitcomp_test.c, cine.h/cine_ffmpeg.c/cine_test.c) have **no wave11 owner** (§G).
- Verdict: **not commit-ready from the stale claim.** Media-maintenance re-claims the
  mixer/SDL set; root decides orphan handling for the rest. Historical verify (owner's):
  `make build/d2s_test build/mixer_test build/unitcomp_test` + binaries; `make
  BUILD_DIR=<uniq> test-cine` → 6330 checks; clang sanitize cine-real → clean.

---

## C. Active wave11 packages in progress (NOT commit-ready)

| Owner | Owned files in flight (mtime) | State / last verified | Dependencies |
|---|---|---|---|
| boot-lead (astra) | `tools/recomp/run_boot.py`, `platform/host/boot_probe.c` (18:35); canonical `build/game/` | Realistic install sandbox + scripted input; probe-3 hero-class frame claimed, frozen reproduce-1 running | win-ui backend contract stability (peek_message/get_cursor_pos); winsock/dsound integration requests queued to it |
| lifter (astra) | `tools/recomp/pcodelift.py` (18:08) | Baselines PASS (178 semantic cases, 32 regression fixtures, 17280+17280 shift flags, 411 x87, 18/18 repros); READY: none | indirect-targets seeds (terminal), crt-native override interface (terminal), perf measurements (terminal, in PERF.md) |
| adapters (astra) | winshim.*, kernel32_{sync,files}_adapters.c (18:00–18:09) | Batch A + IOCP engine in tree; status stale (B1) | adapter-tests table fix (F1) for aggregate green |
| win-ui (astra) | user32shim core rework next; `user32_host_input.*` contract published in outbox (files unmodified so far) | Virtual input API contract sent; reusable host session **explicitly blocked** (outbox 18:34) | apple-shell blocking consumer; boot-lead backend-contract flag |
| net-winsock (astra) | winsock_adapters.*, WINSOCK.md/SOCKETS.md (18:14–18:25) | B2 | adapters winshim IOCP (B1) |
| apple-shell (astra) | `platform/apple/**`, `docs/THIRD_PARTY.md` (…18:25) | Portable suites GCC 9/9, Clang 8/8 incl. 4-GiB arena gate; app entry + game host integration ongoing; **no device claims** (no Xcode/SDK) | win-ui session (blocked), boot-lead coordination, audio pause seam |
| build-steward (glm) | Makefile, host.mk, ci.yml, check_all.sh, BUILD.md, FLEET_STATUS.md (18:09–18:23) | Core suite gcc+clang poc/test/runtime/host all exit 0 (16:0x UTC snapshot); READY: none pending full verification + blocker clears | F1/F2 blockers; per-package source READINEss |
| naming (glm) | version_match.py, test_version_match.py, mac_twin.py, port_names.py, metadata/version_map/, metadata/names/, VERSION_MAP.md | v2 done: 34 tests OK, 11,655/13,226 matched, holdout 99.9%; READY: none (still extending) | net-protocol priority-name facts (terminal; in its outbox) |
| adapter-tests (glm) | `tests/claude_wave4/kernel32_sync_test.c` (18:37), `tests/glm_wave1/files_adapter_test.c` (18:37) | **Just started editing; no status file posted yet.** Owns global blocker F1 | adapters' current registration tables (row counts/names) |
| media-maintenance (glm) | `runtime/src/mixer.c` (18:35), `mixer_test.c`, `platform/host/sdl_audio.c` (18:36), `sdl_audio.h` | **No status file posted yet.** Owns global blocker F2 | audio-adapters dsound package (A5) accompanies |
| integration-queue (glm) | this queue + own status/outbox | this deliverable | — |
| smoke-verifier (glm) | ignored `build/smoke-verifier-wave11/**` only | no status posted yet | — |

---

## D. Orphaned incomplete wave10 work (no wave11 owner — preserve, root decides)

Terminal-but-incomplete agents (from `build/wave11-predecessor-statuses.json`); their
files stay in the tree unedited since their final flush (~18:00–18:26):

- **crt-native** (interrupted): `metadata/crt/`, `runtime/include/d2r/crt_native.h`,
  `runtime/src/crt_native.c`, `crt_native_test.c`, `tools/recomp/crt_match.py`,
  `test_crt_match.py`. 78,574 lifted comparisons pass; sanitizer checks + integration
  notes unfinished. Self-declared READY: none.
- **indirect-targets** (interrupted): `metadata/indirect/`,
  `tools/recomp/indirect_targets.py`, `test_indirect_targets.py`. All 46 confirmed
  target gaps closed in a private build; final metadata/tests/fleet checks unfinished.
  Handoff to boot-lead pending.
- **drlg-harness** (interrupted): `runtime/src/{animdata,cof,ds1,dt1,unitcomp}.c` +
  tests + `runtime/include/d2r/{animdata,cof,ds1,dt1,unitcomp}.h`. First full comparison:
  279 differing collision cells across 3 levels, 36/39 levels exact — unresolved.
  READY: none.
- **asset-finisher orphans** (failed): `runtime/src/wavfile.*`, `runtime/src/d2s.*`,
  `runtime/src/unitcomp_test.c`, `platform/host/cine.h`, `cine_ffmpeg.c`, `cine_test.c`,
  `runtime/include/d2r/mixer.h` (see B3).
- **difftest** (failed, rate-limited): modified `tools/recomp/difftest/{compare,emu,
  harness,image,index,lifted,run,test_difftest}.py` (edits flushed to 18:07) —
  unowned modifications, preserve as-is.
- **boot-forecast** (interrupted): `docs/reversing/BOOT_FORECAST.md`,
  `metadata/boot_forecast/`. Findings flagged to boot-lead: trace summary counts
  successful calls as failures (stale GetLastError); archive order confirmed.
  Note: BOOT_FORECAST.md is **not** in boot-lead's wave11 owned-doc list — root should
  fold it into boot-lead ownership or leave orphaned.
- **perf** (interrupted): `docs/reversing/PERF.md`, `tools/perf/`. Measured lifter
  proposal (guarded unsigned div 1.166×) + startup wait-loop analysis for boot-lead.
- **research-scout** (interrupted): `docs/research/SCOUT.md`,
  `metadata/prior-art/scout.toml`. READY "pending final documentation review".
- **storm-harness** (interrupted): `platform/host/storm_harness.c`,
  `tools/recomp/run_storm.py`. READY: none.
- **gfx-harness** (failed): `tools/mapview.py` unowned.
- **x87 / seh** (failed): `runtime/include/d2r/fp80.h` modified (18:10) — unowned;
  `third_party/softfloat/**` (BSD SoftFloat sources) unowned and unrecorded in
  `docs/THIRD_PARTY.md` (apple-shell owns that doc).

Opus wave10 agents (boot-lead, lifter, adapters, win-ui, difftest, seh, x87,
gfx-harness, storm-harness, asset-finisher, naming) died on Claude rate limits before
final reports; their wave11 successors restarted those tracks and own the current
claims above.

---

## E. Fleet verification state (as measured by build-steward)

- Core lane `./tools/check_all.sh --target poc --target test --target runtime --target host
  --no-sanitize` (gcc+clang): **all exit 0** in snapshot
  `build/build-steward/20261007T155855Z-sz72ld5q/` (first `test` run had 3 fixture
  skips, fixed in later snapshots).
- Supplemental snapshot `build/build-steward/20261007T161948Z-2ckq4hs2/`:
  winshim allocation fix verified (runtime winshim PASS); gcc generic runtime
  ASan/UBSan all modules PASS; test-winsock normal+sanitize PASS; test-net,
  test-xcheck, test-portability, cine, host PASS. Clang lane was still running.
- **Still failing (current source, not snapshot artifacts):** F1 and F2 below.
- All steward snapshots freeze source hashes (`source-sha256.json`); root should
  compare hashes at commit time against the claim times above and report drift.

## F. Global blockers (both now have wave11 owners)

1. **Stale sync/files registration test tables** —
   `tests/claude_wave4/kernel32_sync_test.c:362–368` (expects old 27-row table; walks
   past bound after failed precondition) and `tests/glm_wave1/files_adapter_test.c:278`
   (old row count). Breaks `make runtime`/fleet gate. Owner: **adapter-tests**
   (edits started 18:37; no status yet). Dead-lettered requests that must be re-routed
   to adapter-tests (were addressed to the wave10 "adapters" owner): build-steward
   16:22Z, apple-shell 16:24Z, net-protocol, ios-portability P0, research-scout 16:24Z.
2. **GCC O1 `maybe-uninitialized` in `runtime/src/mixer.c:504`** (`s`/`t`) — fails
   `test-audio-adapters` plain GCC lane (sanitizer lanes pass). Owner:
   **media-maintenance** (mixer.c edited 18:35; no status yet). Dead-lettered requests
   from build-steward 16:23Z and audio-adapters (were addressed to asset-finisher).

## G. Ownership gaps found (root to assign or absorb)

- `runtime/include/d2r/mixer.h` — untracked, not in media-maintenance's owned list.
- `runtime/include/d2r/fp80.h` — modified, no wave11 owner (x87 gone).
- `tools/recomp/difftest/*.py` — modified, no wave11 owner.
- `runtime/src/wavfile.*`, `runtime/src/d2s.*`, `runtime/src/unitcomp_test.c`,
  `platform/host/cine.{h,c}` + `cine_ffmpeg.c`/`cine_test.c`, `tools/mapview.py`,
  `platform/host/storm_harness.c`, `tools/recomp/run_storm.py`,
  `third_party/softfloat/**` — orphaned (§D).
- `tests/astra_wave10/audio_*` — orphaned with audio-adapters terminal (package A5).
- `docs/reversing/BOOT_FORECAST.md`, `metadata/boot_forecast/` — orphaned, boot-adjacent.
- `docs/fleet/FLEET_STATUS.md` still titled wave-10 with a pending probe table (root
  reconciling probe-1; the empty-sandbox 23,679-call baseline row is historical).

## H. Outstanding cross-owner requests (live matrix)

To **boot-lead**: net-winsock — link winsock_adapters.c + socket_stub_adapters.c,
`d2r_register_winsock()` auto-discovery, reset before arena teardown (sources READY
per B2); audio-adapters — DSOUND COM dispatch integration (A5); apple-shell — private
game-data/Apple host coordination (blocking for Apple launch); boot-forecast —
GetLastError false-failure counting finding; drlg-harness — intact 1.14b patch archive
fact; indirect-targets — validate 46-gap recovery (metadata/indirect/); win-ui — keep
peek_message/get_cursor_pos backend contract.

To **adapters**: net-winsock — invoke socket resolver under submission/association
lock (accepted, open); audio-adapters — verify DSOUND ordinal ABI catalogue (sender
terminal; adapters to absorb or drop); reroute of F1 is **not** adapters' task anymore.

To **win-ui**: apple-shell (blocking) — reusable `d2r_game` session + virtual
pointer/key; partially answered 18:34 (virtual input contract published; reusable
session still blocked). boot-lead — flag backend contract changes (answered: none needed).

To **adapter-tests** (rerouted): fix F1 tables against adapters' current registration
rows; announce for fleet rerun.

To **media-maintenance** (rerouted): fix F2 without dropping warnings; note
audio-adapters' multi-voice dependency (A5); publish sdl_audio.c/h status.

To **naming**: mine net-protocol's terminal outbox (priority network names, confirmed
net addresses/anchors) — sender terminal.

To **lifter**: perf's measurements + unsigned-division candidate and research-scout
SC-11/12/13 leads are in PERF.md/SCOUT.md (senders terminal).

To **orchestrator/root** (from agents): net-winsock — additive
`d2r_mem_can_access`/writable-query in unowned `address_space.{c,h}` (WSAEFAULT
preflight); abyss-harvest — MPQ version-evidence gap note; ios-portability — unowned
arena/codec findings; asset-finisher — sdl_audio.c ownership request (superseded by
wave11 assignment to media-maintenance).

## I. Consolidated commands root must re-run (ordered)

```sh
# 0. state + guard
git status --porcelain=v1            # compare against this queue's file lists
python3 tools/repo_guard.py tree     # must stay: clean, 0 violations

# 1. per-package verifies for §A candidates
make test-net                                     # A2: 32 tests OK expected
python3 tools/net/verify_image.py priv/game/1.14b/PC/Game.exe \
    --compare-114d priv/game/1.14d/Game.exe        # A2: PASS expected (static facts)
make -j3 test-xcheck                              # A3: 12 tests OK expected
CC=clang python3 -m unittest discover -s tests/xcheck -v
python3 -I -c "import tomllib; d=tomllib.load(open('metadata/prior-art/abyssengine.toml','rb')); assert sum(r['source_files'] for r in d['repository']) == 159; print('TOML OK')"
python3 -m unittest discover -s tests/portability -v   # A4: 7 tests OK expected
nice -n 10 python3 tools/portability/check.py --samples 0 --out build/root-iq-verify-$(date +%s)
# A5 (after F2 lands):
make CC=gcc test-audio-adapters
python3 tests/astra_wave10/audio_run.py --cc clang
python3 tests/astra_wave10/audio_run.py --cc gcc --sanitize

# 2. after F1+F2 clear and B1/B2 owners republish — full gate
./tools/check_all.sh --target poc --target test --target runtime --target host --no-sanitize
./tools/check_all.sh --cmake "$PWD/build/apple-shell/tools-venv/bin/cmake" --probe
make test-winsock test-winsock-sanitize           # B2: rerun on republished sources
python3 build/adapters/ck.py all                  # B1: 13 lanes x2 PASS expected
```

Boot evidence (A1) is docs + ignored artifacts; only boot-lead runs the actual boot —
root reconciles from `build/boot-lead/probe-1*` and BOOT_PROGRESS.md's run table.

## J. Stale estimates / labels corrected in this queue

- The wave-brief **empty-sandbox 23,679-call `registry_install` baseline is obsolete**
  for progress measurement: installed-data runs 2–3 reach the fully drawn menu
  (244 M / 604 M import calls). FLEET_STATUS.md's probe table keeps it only as history.
- **Milestone**: scripted Single Player interaction from the menu. Boot-lead outbox
  (18:34) claims probe-3 reached "Select Hero Class" after one click — treat as
  **unconfirmed** until the frozen reproduce-1 run and root reconciliation land; one
  run proves reachability, not determinism.
- adapters/naming status headers still read "wave 10" though both are wave11 owners —
  flagged to owners (their files); corrected here only.
- asset-finisher's 18:09 READY list is superseded (B3); do not commit from it.
- No Apple device/SDK execution exists anywhere on this Linux machine; all Apple
  claims are portable-check + syntax only. No gameplay claim beyond menu/hero-class
  frames has evidence.
