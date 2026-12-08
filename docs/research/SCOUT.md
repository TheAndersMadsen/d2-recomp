# Research scout — wave 10

Checked **2026-10-07**. Scope: additions and corrections to the existing
research corpus, with actionable handoffs in
[`research-scout` outbox](../fleet/outbox/research-scout.md).
Machine-readable provenance: [`scout.toml`](../../metadata/prior-art/scout.toml).

## Top 10 time-savers

| Rank | Finding | Removes or accelerates | Owner |
|---|---|---|---|
| 1 | [SC-01 / SC-02](#sc-01--official-crt-fingerprints-are-already-installed) — official CRT FIDs and a bounded VC8 fingerprint | Removes the search for redistributed CRT libraries; directs matching to VS2005 without inventing a service pack | crt-native |
| 2 | [SC-11](#sc-11--microsofts-mit-seh-and-c-eh-test-corpora) — Microsoft SEH test corpora | Supplies nested/collided unwind, continuation and cleanup cases | seh, lifter, difftest |
| 3 | [SC-03](#sc-03--an-actual-diablo-ii-static-arm-port-existed-in-2015) — released D2 static ARM port | Supplies a much closer feasibility precedent and concrete portability regressions | boot-lead, net-protocol, perf |
| 4 | [SC-07](#sc-07--testfloat-supplies-extf80-cases-and-a-separate-slow-reference) — TestFloat / SlowFloat | Avoids writing a generic extF80 operand corpus from scratch | x87 |
| 5 | [SC-08](#sc-08--ghidra-already-has-switch-recovery-and-persistent-overrides) — installed Ghidra switch tools | Avoids a new override storage format and recovers some existing switch cases | indirect-targets |
| 6 | [SC-05](#sc-05--vcmi-is-a-native-ios-user-data-and-multiplayer-precedent) — VCMI iOS | Provides a real user-data import and external-beta precedent | apple-shell |
| 7 | [SC-04](#sc-04--dark-magic-is-a-new-rewrite-with-a-different-network-goal) — Dark Magic, August 2026 | Adds format-test/research leads; rules out a misleading multiplayer shortcut | abyss-harvest, asset-finisher |
| 8 | [SC-09](#sc-09--pvpgn-catalogue-support-is-not-game-server-compatibility) — PvPGN configuration facts | Corrects the realm port and separates version recognition from gameplay compatibility | net-protocol |
| 9 | [SC-06](#sc-06--distribution-precedents-and-eligibility-need-date-corrections) — current Apple routes | Prevents planning around an obsolete single EU eligibility criterion | apple-shell |
| 10 | [SC-10](#sc-10--classic-service-evidence-and-the-warden-evidence-gap) — classic service and Warden evidence boundary | Avoids treating another game's anti-cheat packet documentation as D2 evidence | net-protocol |

Evidence: **[V]** source/files read; **[R]** primary announcement/documentation
read; **[S]** secondhand. Reading implementation is not executing it. All
newly downloaded research code was inspected only; none was run.
No game packages were acquired. Source clones and page caches are confined to
ignored `reference/scout/`. Publication dates below are distinguished from the
2026-10-07 check date. License labels cover the identified source, not every
dependency or the original game's code/assets.

## SC-01 — Official CRT fingerprints are already installed

**[V] · source revision 2025-07-17 · Apache-2.0 · route: crt-native.**
The official [Ghidra FunctionID distribution](https://github.com/NationalSecurityAgency/ghidra-data/tree/da6c2ae8f8507ebdb6c92ec2e260db8bb6e50643/FunctionID)
and [build instructions](https://github.com/NationalSecurityAgency/ghidra/blob/master/Ghidra/Features/FunctionID/data/building_fid.txt)
cover VS1998/2003/2005/2008/2010 debug/release libraries. The local Ghidra
12.1.4 installation already contains `vsOlder_x86.fidbf` under
`/home/anders/.local/share/ghidra-agent/ghidra_12.1.4_PUBLIC/Ghidra/Features/FunctionID/data/`.
Root [license](https://github.com/NationalSecurityAgency/ghidra-data/blob/da6c2ae8f8507ebdb6c92ec2e260db8bb6e50643/LICENSE) was read.

**Action:** use this database before building or finding another CRT signature
collection. The build instructions describe common-symbol handling and
force-relation/force-specific/auto-fail exclusions; a matching short function
is not automatically a unique identification. The CRT owner subsequently
reported 569 library matches in the main CRT range, 547 including VS2005
Release among compatible libraries. Those counts are the owner's result, not
a Ghidra run by this scout; see the owner's
[reply](../fleet/outbox/crt-native.md). This finding removes database hunting,
not candidate disambiguation or ABI-equivalence tests.

## SC-02 — Rich IDs support VS2005, but cannot resolve its service pack

**[V] · source revision 2026-09-24 · BSD-2-Clause · route: crt-native.**
Read [`richprint`'s catalogue](https://github.com/dishather/richprint/blob/49f2dc93504db4a669c968fa80eb9b34591cb557/comp_id.txt)
and [COPYING](https://github.com/dishather/richprint/blob/49f2dc93504db4a669c968fa80eb9b34591cb557/COPYING).
The VS2005 section explicitly says SP1 emits the same IDs as RTM. This is an
author-maintained catalogue with inferred entries marked, not a Microsoft
specification.

An independent stdlib header inspection of the user's local 1.14b `Game.exe`
returned PE linker **8.0**, C compiler product **109:50727** count **164**,
C++ compiler **110:50727** count **506**, and linker **120:50727** count **1**.
The CRT owner independently confirmed those facts. They support
**VS2005 / VC8 / compiler 14.00**, not VS2015. Older object IDs coexist.
**Action:** select the VS2005 FID family; retain **service pack unknown** and
allow mixed compiler inputs. No binary bytes or decompilation are included here.

## SC-03 — An actual Diablo II static ARM port existed in 2015

**[R] · released 2015-11-22, updated 2015-12-05 · game translation license
not established · routes: boot-lead, net-protocol, perf.**
The maintainer's [Pandora package page](https://repo.openpandora.org/?app=package.diablo2&p=2&page=detail)
describes notaz's **LoD 1.13d**, statically recompiled to ARM and bundled with
ARM Wine, requiring the user's data. This is additional evidence beyond the
already-known StarCraft/ia32rtools precedent. A package redistribution flag
does not establish permission to copy translated Blizzard code; no package
was downloaded and no reusable D2 translation source was located.

Release notes identify alignment faults, case-sensitive file checks,
touch-release clicks and wait-loop sleeps as real port issues. The reported
approximately 250 mW saving is the maintainer's historical measurement, not
our result or an iPhone forecast. The [release thread](https://pyra-handheld.com/boards/threads/diablo-2.76632/)
contains a tester's multiplayer demonstration in post 14; the linked video
was not independently watched or reproduced. A [later thread page](https://pyra-handheld.com/boards/threads/diablo-2.76632/page-5)
reports a PC/Mac update breaking LAN compatibility with the 1.13d port.

**Action:** add these concrete regression categories and keep cross-play
claims tied to exact game versions. This supports native ARM feasibility,
not 1.14b compatibility, ARM64/iOS compatibility, current Battle.net access,
or a drop-in runtime. Perf acknowledged the lead and deferred device power
measurement until an interactive frame exists.

## SC-04 — Dark Magic is a new rewrite with a different network goal

**[V] · revision 2026-08-20 · MIT root license; dependencies separate ·
routes: abyss-harvest, asset-finisher.**
[`gravestench/dark-magic`](https://github.com/gravestench/dark-magic/tree/f1a302c2c40763040ff89371c87fd7145a7ea6b0)
is an incomplete Go/Lua D2 1.14d Expansion rewrite with Ebitengine/raylib
dependencies. Read README, [ROADMAP](https://github.com/gravestench/dark-magic/blob/f1a302c2c40763040ff89371c87fd7145a7ea6b0/ROADMAP.md),
LICENSE, `go.mod`, networking documentation and decoder wrappers/tests.
The roadmap explicitly excludes vanilla client/server protocol compatibility.
The networking design uses its own QUIC/TLS sessions. A familiar port number
does not make those sessions the original protocol.

**Action:** inspect [`docs/formats/SOURCE_MATRIX.md`](https://github.com/gravestench/dark-magic/blob/f1a302c2c40763040ff89371c87fd7145a7ea6b0/docs/formats/SOURCE_MATRIX.md)
and the research verification queues for precise unresolved format questions.
The actual decoders are separate `gravestench/{dcc,dc6,cof,ds1,dt1,...}` modules;
their licenses and pinned implementations require separate review. Wrapper
tests are not proof of decoder correctness on retail data. This can accelerate
synthetic test design and corroboration, but does not remove original-protocol
multiplayer work. No iOS build or complete playthrough was verified.

**Pinned-module follow-up [V], 2026-10-07:** inspected COF v0.2.1
(`fefe92fa128bd72b16546b5057d94d8f7cb659d0`, 2026-08-10), DS1
(`c25fae6ef7a88b8365c172318c87d4bc5991922d`, 2026-08-19) and DT1
(`e413758e7628fde1d65ed2fab4c242ed79d15818`, 2026-08-11).
Their complete trees contain no license/COPYING/NOTICE file; inspected
READMEs and source headers establish **no reuse grant**. Do not inherit the
parent application's MIT label.

The DS1 [manual corpus test](https://github.com/gravestench/ds1/blob/c25fae6ef7a88b8365c172318c87d4bc5991922d/pkg/corpus_manual_test.go)
skips unless `DS1_TEST_CORPUS` is provided. Its
[version helpers](https://github.com/gravestench/ds1/blob/c25fae6ef7a88b8365c172318c87d4bc5991922d/pkg/version.go)
start NPC records/actions at versions 14/15; our `runtime/src/ds1.c` uses
15/16. Its [v12 group test](https://github.com/gravestench/ds1/blob/c25fae6ef7a88b8365c172318c87d4bc5991922d/pkg/siramy_regression_test.go)
expects four dwords, while our parser currently reads five.
**Action:** settle these narrow discrepancies against owned files or the
original loader before changing either interpretation. No local bug is
declared from parser disagreement alone. Asset-finisher received the exact
checks; abyss-harvest acknowledged the original lead and licensing follow-up
was sent separately.

## SC-05 — VCMI is a native iOS user-data and multiplayer precedent

**[V/R] · source revision 2026-10-06; iOS/multiplayer release 2022-12-23 ·
GPL-2.0-or-later code, study only · route: apple-shell.**
VCMI's [official download page](https://vcmi.eu/download/) offers iOS TestFlight
and IPA downloads and requires Heroes III data. Its pinned
[iOS guide](https://github.com/vcmi/vcmi/blob/c251cd613211beaff45fd96777d67807198a3d74/docs/players/Installation_iOS.md)
documents GOG installer/archive import and Files/Finder data placement, with
AltStore Classic/SideStore alternatives. The official
[1.1.0 announcement](https://vcmi.eu/blog/2022/12/23/vcmi-110-released/)
announced iOS support and cross-platform multiplayer.

The guide calls App Store publication a goal: **do not label VCMI as App Store
approved**. Beta slot availability was not checked. Read
[`clientapp/ios/startSDL.mm`](https://github.com/vcmi/vcmi/blob/c251cd613211beaff45fd96777d67807198a3d74/clientapp/ios/startSDL.mm):
its header explicitly says GPL v2 or later; it handles SDL2/SDL3 entry paths
and UIKit integration. This is a useful implementation reference, not
permissive source to transplant into our runtime.

**Action:** use its supported import workflows and current external-beta
route when designing our shell. The precedent concerns an independently
implemented engine plus user data; it does not establish approval or
redistribution rights for a translated proprietary executable.

## SC-06 — Distribution precedents and eligibility need date corrections

**[R] · primary pages checked 2026-10-07; EU effective date 2026-10-01 ·
Apple documentation, no code reuse; ScummVM code GPL-3.0 · route: apple-shell.**
ScummVM's [2023-12-30 release announcement](https://www.scummvm.org/news/20231230/)
already links its App Store app. The older survey's April 2024 launch date
must not be propagated. Its public TestFlight announcement is
[2023-09-07](https://www.scummvm.org/news/20230907/).

Apple's current [EU Web Distribution page](https://developer.apple.com/support/web-distribution-eu/)
lists multiple organizational eligibility routes, including qualifying
financial/organizational credentials alongside the established-developer
route. The two-years/one-million-installs condition is **not the sole route**
on the page read today. It also describes unified EU terms effective
2026-10-01. Eligibility, notarization and the actual applicable agreement
still need to be checked for this developer; this is a dated planning input.

Apple's [TestFlight documentation](https://developer.apple.com/testflight/)
requires review of the first external-testing build. The
[App Review Guidelines](https://developer.apple.com/app-store/review/guidelines/)
remain relevant to executable behavior, game distribution and IP rights.
**Action:** keep personal native builds, an externally tested shell, and a
publicly distributed translated executable as distinct packaging decisions.
AOT alone settles neither content rights nor review acceptance. No legal
clearance or distribution approval is asserted.

**Build-tool requirement [R]:** Apple's [current submission requirement](https://developer.apple.com/news/upcoming-requirements/?id=04282026a)
has required Xcode 26 or later and the iOS/iPadOS 26 SDK or later for App Store
Connect uploads since 2026-04-28. Select a conforming SDK for an eventual
TestFlight/App Store archive. This is a build-SDK floor, not an instruction
to change our iOS 16 deployment target to iOS 26.

## SC-07 — TestFloat supplies extF80 cases and a separate slow reference

**[V/R] · TestFloat 3e release 2018-01; author page updated 2024-10-18;
repository revision 2025-03-07 · BSD-3-Clause · route: x87.**
This is **TestFloat**, additional to the already-known SoftFloat.
Read the [author's documentation](https://www.jhauser.us/arithmetic/TestFloat.html),
[`testfloat_gen` manual](https://github.com/ucb-bar/berkeley-testfloat-3/blob/a9c849f1b0eb0264b626d9686ffae167d996e3be/doc/testfloat_gen.html)
and [COPYING](https://github.com/ucb-bar/berkeley-testfloat-3/blob/a9c849f1b0eb0264b626d9686ffae167d996e3be/COPYING.txt).
It supplies seeded extF80 cases and rounding/precision controls;
`testsoftfloat` compares against the separately implemented SlowFloat.

**Action:** reuse case-generation machinery or case design, with attribution,
to expand fp80 arithmetic coverage. `-precision64` means double-format
precision, **53 significand bits**, not x87's 64-significand-bit precision.
Ordinary generated expected results use SoftFloat, so they are not an
independent oracle when the tested implementation also uses SoftFloat.
Keep x87-specific hardware tests for tag/stack faults, denormal operands and
transcendentals. No tool in this package was built or executed here.

## SC-08 — Ghidra already has switch recovery and persistent overrides

**[V] · local Ghidra 12.1.4 files checked 2026-10-07 · Apache-2.0 ·
route: indirect-targets.**
Read installed `FixSwitchStatementsWithDecompiler.java` and
[`SwitchOverride.java`](https://github.com/NationalSecurityAgency/ghidra/blob/master/Ghidra/Features/Decompiler/ghidra_scripts/SwitchOverride.java)
under `Ghidra/Features/Decompiler/ghidra_scripts/`. The former uses
`DecompilerSwitchAnalysisCmd`. The latter stores `JumpTable.writeOverride`,
computed-jump references and a function-body fixup.

**Action:** adapt those database APIs after bounded analysis proves the
destinations. The existing GUI script is not a ready-made headless command.
The recovery script filters to computed jumps with one or two references;
it skips zero and more than two, so it is not a complete unresolved-jump
census. Export jump destinations as block targets where appropriate, not
automatically as callable function entries. No Ghidra analysis was run by
this scout. This removes override-format design, not target validation.

## SC-09 — PvPGN catalogue support is not game-server compatibility

**[V] · revision 2026-08-08 · GPL-2.0 source, configuration facts only ·
route: net-protocol.**
Read [`conf/realm.conf.in`](https://github.com/pvpgn/pvpgn-server/blob/9cd173f4e02ba3d9f8f15a67ca308b5eb78723e4/conf/realm.conf.in)
and [`conf/versioncheck.json.in`](https://github.com/pvpgn/pvpgn-server/blob/9cd173f4e02ba3d9f8f15a67ca308b5eb78723e4/conf/versioncheck.json.in).
The documented default MCP/d2cs port is **6113**, separate from BNCS 6112.
The previous Apple/media survey conflates them. The version catalogue lists
LoD 1.14b as 1.14.1.0 and 1.14d as 1.14.3.0.

**Action:** correct the port map and label these as authentication/version
catalogue entries. They do not establish a compatible D2GS ABI, working
1.14 gameplay or an ARM-native realm server. No remote service was probed.
This finding narrows the compatibility investigation; it does not replace it.

## SC-10 — Classic service evidence and the Warden evidence gap

**[R] · Blizzard announcement 2026-06-12; BNETDocs page updated 2026-01-18 ·
copyrighted primary pages, no code reuse · route: net-protocol.**
Blizzard Community Manager Marcoose's
[classic ladder maintenance/reset announcement](https://us.forums.blizzard.com/en/d2r/t/d2-classic-ladder-reset-and-maintenance-downtime/176666)
is primary evidence that the classic service operated in 2026. The forum
JSON confirms the author as moderator/community-manager and the post date
as 2026-06-12. This is not an October 7 reachability measurement or permission
for modified clients.

The [BNETDocs SID_WARDEN page](https://bnetdocs.org/packet/431/sid-warden)
lists StarCraft/Warcraft III clients, **not Diablo II**. Its BNCS 0x5E flow
cannot establish D2 1.14 challenge behavior. **Action:** retain an explicit
unknown for current D2-specific modified-client enforcement; require a
version-specific primary source before closing it. No bypass or client
impersonation work was performed. This prevents an unsupported compatibility
claim; it is not a solution to Battle.net interoperability.

## SC-11 — Microsoft's MIT SEH and C++ EH test corpora

**[V] · revisions 2025-05-08 and 2023-06-13 · MIT · routes: seh, lifter,
difftest.** Two first-party source corpora were shallow-cloned and inspected:

- [`microsoft/windows_seh_tests`](https://github.com/microsoft/windows_seh_tests/tree/2e8b7bb654d9aebf03f28801c4b1400489ba6a0c):
  XCPT4 local-frame tests, NESTED_COLLIDED dispatch/unwind and XFRAME tests
  across frames/modules. README requires `/Ob0` so inlining does not erase
  coverage. Read `src/nested_collided/nestcol.c` and cross-frame source.
- [`microsoft/compiler-tests`](https://github.com/microsoft/compiler-tests/tree/b7d933f93ae2fcaa7404ed7176eb888de27214b7):
  [`seh/seh0020.c`](https://github.com/microsoft/compiler-tests/blob/b7d933f93ae2fcaa7404ed7176eb888de27214b7/seh/seh0020.c)
  is a minimal `_setjmp`/`longjmp` case; `sehframes.cpp` and `eh/ihateeh.cxx`
  add frame and object-lifetime cases. Both root license texts were read.

**Action:** adapt the case intent into synthetic guest-state fixtures, then
compile self-owned x86 fixtures with the relevant toolchain for oracle
comparison. Tests spanning multiple lifted functions matter for abandoned
host frames and non-local resumes. Some upstream checks use products of
event primes: those detect which events occurred, but alone cannot establish
their order. Add an event trace when order is the assertion.

These are compiler tests, not a portable SEH runtime. Architecture-dependent
cases and compiler output must be checked before claiming coverage of VC8
handler3/handler4. None was built/run here. The saving is acceptance-case
design, not elimination of SEH implementation work.

## Other screened leads

### SC-12 — uwin: useful archaeology, unsuitable shipping fallback

**[V/R] · repository last-pushed metadata 2023-04-19 · no license established
in the inspected tree · route: lifter (screened, no adoption).**
[`DCNick3/uwin`](https://github.com/DCNick3/uwin) describes a PE-to-LLVM
prototype using `rusty-x86`, with an interpreter fallback and basic console
Win32 coverage. README and recompiler documentation were read. It is older
than this search's 2024–2026 focus, not C11, and the fallback violates our
shipping constraint. **Saving:** avoid a false migration lead; architecture
study only until licensing and useful isolated components are established.

### SC-13 — X-Wing Alliance recompilation: a 2026 peer, not an ARM proof

**[V] · revision 2026-10-07 · MIT author repository; game rights separate ·
route: lifter (study only).**
Read pinned [README](https://github.com/sp00nznet/xwa/blob/7eabaa951f48fd0178dc7b9485d68173f3fce963/README.md),
[architecture](https://github.com/sp00nznet/xwa/blob/7eabaa951f48fd0178dc7b9485d68173f3fce963/docs/architecture.md)
and LICENSE. It describes PE32-to-C with Win32/DirectX adapters, currently
built for **Windows x86 / MSVC2022 / D3D11**. The README calls it alpha and
does not claim a complete playable game; progress/regression numbers are
author reports, not independently reproduced results.

**Action:** follow as a peer project for small, independently verified helper
ideas. Its documented global register model and automatic preservation of
callee-saved registers are assumptions to audit against real guest behavior,
not patterns to adopt wholesale. No ARM/iOS, exact x87 or general SEH proof
was found in the files read. Only documentation/license files were fetched;
no protected game content or generated game translation was acquired.

### SC-14 — NukeHour's September 2026 iOS source archive

**[V] · archived revision 2026-09-08; historical build 2026-09-05 · GPL-3.0
root license, dependencies separate, study only · route: apple-shell.**
Read the [archived README](https://github.com/kveinjay-google/NUKEHOUR/blob/15b9f6292069f7fc1d0c5110aa1a6127b39eed29/README.md),
LICENSE, iOS host documentation and
[project configuration](https://github.com/kveinjay-google/NUKEHOUR/blob/15b9f6292069f7fc1d0c5110aa1a6127b39eed29/ios/OpenRA.iOS/OpenRA.iOS.csproj).
This OpenRA/RA2 port configures `net8.0-ios`, Mono AOT and generated constructor
registration, with no interpreter enabled in that project setting. It is a
native-engine source-port precedent, not PE-to-C tooling.

The archive excludes the IPA and original game data. Its
[publication report](https://github.com/kveinjay-google/NUKEHOUR/blob/15b9f6292069f7fc1d0c5110aa1a6127b39eed29/BUILD4_PUBLICATION_FINAL_GATE.md)
reports an unsigned ARM64 build and a matching regenerated factory registry,
while explicitly distinguishing semantic correspondence from bit-identical
binary reproducibility and disclosing unrelated failing tests. These are
upstream results, not scout execution. An older iOS README has a narrower
build-only verification limit; do not merge its historical state with later
claims into an invented end-to-end test result.

**Action:** study its separation of public source, user-imported data and
private signing/build artifacts when documenting our reproducible shell.
This is a **source-only** public release, not evidence of public TestFlight
or App Store acceptance. It supplements VCMI; it does not remove our native
C11 engine, multiplayer or on-device verification work.

## Remaining work and verification boundary

- Continue Dark Magic's standalone-module audit beyond COF/DS1/DT1; establish
  reuse permission before copying and resolve the DS1 disagreements with
  owned-corpus/original-loader evidence.
- Re-check new D2/ARM/iOS efforts and concrete distribution releases. This
  pass located no verified newer complete native iOS D2 engine; that is a
  search result, not proof that none exists.
- Find D2-specific primary documentation of current Battle.net client
  compatibility. Keep offline/TCP-IP and public-service questions separate.
- Follow owner responses and record whether the suggested sources actually
  remove work. No runtime feature is marked complete from literature alone.

Validation results and exact reproduction commands are maintained in the
scout [status file](../fleet/status/research-scout.md). The scout owns only
this report, its metadata and its coordination files; corrections to other
research documents are proposals for their owners/orchestrator.
