# RESEARCH: jhaizhou-ops/d2r-mobile (assessed 2026-10-13)

User-flagged repo: https://github.com/jhaizhou-ops/d2r-mobile — an MIT,
bring-your-own-files iOS compatibility layer that runs the **Diablo II:
Resurrected Switch release** (aarch64 NSO, claimed version 3.3.94012)
natively on iPhone/iPad. 831 stars / 341 forks but only 13 commits and 2
watchers; closed-beta claims (44 devices, 60 fps) are unverifiable from
the repo alone. Treat all performance/compatibility claims as
unverified.

## Why its core mechanism does NOT transfer to d2-recomp

Their entire approach rests on **ISA equality**: the Switch D2R binary is
already aarch64, so `dm/tools/patch_nso.py` rewrites only OS-facing
instructions (`x18`, `tpidr_el0`/`tpidrro_el0`, `svc #n`,
`cntpct_el0` — ~7 rules plus per-build CUTS/OBS tables) and the game's
own code executes unmodified under the Apple kernel. A C host then plays
Horizon: loader, thread slots, syscall dispatch, SDK-service takeover by
name, NVN→Metal command record/replay with offline shader translation.

Our target (D2 LoD **1.14d**) is x86 32-bit PE. Same-ISA patching is
impossible; that is precisely why this project lifts to p-code and
recompiles through C (pcodelift → TU → native) with the differential
corpus standing behind every verdict. Nothing in their rewriter, loader,
or gate machinery is reusable for a cross-ISA recompilation.

## What IS worth taking (architecture validations)

1. **Verification-first culture is the viable shape** — their
   `dm/verify/regress.sh` does a before/after **equivalence trial of
   every rewritten site under Unicorn** plus structural checks and
   gated regressions for every change; per-tick state checksums
   recorded from the original are the comparison baselines. This is
   the same philosophy as our difftest oracle-vs-lifted corpus; an
   independent project converging on it is evidence we are not
   over-engineering.
2. **Strict HLE registry discipline** — every host takeover
   (`HLE`/`HLE_FORCE`) must state a reason, and *an entry that is
   registered but referenced by no module aborts at load time*;
   unimplemented imports resolve to named stubs that log
   `UN_impl <name>` and return 0. A stricter version of our
   winshim/kernel32 adapter bookkeeping — worth adopting: fail loudly
   on both unresolved AND unused shim entries.
3. **iOS no-JIT compliance** — no runtime code generation: rewritten
   images are embedded as signed `__TEXT` segments and all gate
   addresses are fetched through read-only pages. Our recompiled C is
   statically compiled and already compliant; this confirms static
   recompilation is effectively the only clean route for any D2
   binary on iOS.
4. **Metal rendering shape** — NVN calls are *recorded* then *replayed*
   as Metal, shaders translated offline and compiled ahead of time
   (no first-scene compile stutter). For 1.14d the equivalent surface
   is our d2gfx/d2gdi/d2direct3d/d2glide modules over a Metal backend;
   the record/replay + offline-bake pattern is a reasonable template.
5. **Platform reach** — their daily regressions run the same package
   on Apple silicon Macs (macOS/iPhone one-codebase), and they name
   Android as the same-ISA next step. Consistent with this project's
   macOS+iPhone target.

## Multiplayer: the contrast that defines us

d2r-mobile is **offline-only by design** — networking/friends/shop
interfaces answer "unavailable", and 7 of its rewrite rules come from a
community offline fix (LFS Mod Offline Fix; the README honestly admits
the provenance is unknown). Bypassing an online entitlement check is
also a DRM-circumvention liability we must NOT import.

This project's differentiator stands: classic 1.14d multiplayer is
ordinary TCP/IP + Battle.net-era protocol code that lives in modules
we already hold in the corpus (d2net 63 rows, bnclient 54,
d2mcpclient 79+82, d2multi 41) and can be *reconstructed*, not
stubbed. No reuse from d2r-mobile here.

## Different game, different binaries — scope guard

D2R (2021 remaster, its own engine) and D2 LoD 1.14d (2001, x86 PE)
share almost no code. The "Reign of the Warlock" expansion the repo
requires is not a Blizzard product line verifiable from this repo; the
claimed Switch-only game version pins all ~800 hardcoded offsets. Keep
this repo strictly as a research citation; zero code or data import.

## Verdict

Interesting same-ISA compatibility-layer precedent; excellent process
documentation; **not a dependency and not a code source for
d2-recomp**. Adopt two ideas (strict HLE registry validation;
record/replay Metal template) when we reach the winshim/rendering
milestones. Cite as prior art for "original code running natively on
iPhone" in the same sentence as our own approach: ours achieves it by
recompilation where theirs achieves it by ISA luck.
