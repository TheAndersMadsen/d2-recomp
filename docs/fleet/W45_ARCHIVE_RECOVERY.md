# Wave 45 private archive recovery

STATUS: **done for private 1.14b reconstruction and source-only preflight**.
No guest boot, game retranslation, canonical promotion, production/source edit,
shared library write, git write, installation, nested agent, or aggregate gate.
1.14d remains separate and unbuilt. Global gates remain w45-build_audit's lane.

## Inventory and retention

Read fleet rules/README, W45_BOOT, BOOT_RUNNER, shared-tail recovery,
GAMEPLAY_TARGET_W41, ENCODEPOINTER_FLS_DESIGN and boot-report guidance.
A complete build/priv inventory found no libgame archive or game shard objects.
The surviving current generated corpus has79 files:78 C units and one header,
410805857 bytes. Required 1.14b image, headers, contracts, annotations, runner,
probe, compiler, archiver, symbol tool and linker were present.
1.14d image and P-code/metadata are present, but a filename-based inventory
found no 1.14d generated C/archive; no translation was attempted.

Initial storage: build approximately39 GiB, priv2 GiB, filesystem100 GiB free.
The fleet20 GiB bulk-pruning threshold was already exceeded. This lane was capped
at2 GiB, with512 MiB per-file limit and a5 GiB free-space floor for compilation.
Final run size before seal: 692550028 bytes (~660 MiB).
No other lane's data was deleted. Keep manifests, logs, scripts and reports;
objects/source snapshots/archives are regenerable bulk under fleet retention.
If root later prunes this archive, the successor must reconstruct/verify again.

## Result and provenance boundary

Evidence root: `build/w45-archive-recovery/rebuild-114b-4y319t59`.
Archive: `build/w45-archive-recovery/rebuild-114b-4y319t59/libgame114b.a` (55837040 bytes).
Fresh SHA256: `527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c`.
Historical accepted SHA256 remains
`7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`;
**the fresh archive differs and does not inherit historical acceptance**.
Pinned1.14b image SHA256:
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.

All79 generated source files match historical hashes:67 retained compiler-cache
records plus12 latest recovery-chain records. These source matches do not prove
old object bytes, runtime equivalence, or whole-image correctness. Seven recovery
source additions were compiled explicitly with the existing shards; no lifter ran.

Compiler: GCC16.1.1 (20260430), target `aarch64-unknown-linux-gnu`;
GNU ar/nm/ld2.46.0. Compiler driver SHA256: `741ced8152a820a28ab88603dd1ceb2343245728ac784839e4b5390f2411890e`.
Toolchain manifest also identifies cc1 and assembler binaries. One nice10 compiler
at a time, C11/O1/fno-strict-aliasing/Wall/Wextra/Wno-unused-parameter;
78/78 compiled, zero diagnostics, approximately1148.2s.
Exact argv, object/source hashes and dependency files are retained.
83 user dependency paths are frozen and hash-bound; MMD excludes system headers,
so this is not a hermetic reconstruction of the historical system toolchain.

Archive checks:78 unique members;13702 unique lifted definitions with matching
archive-index entries; no unresolved lifted function references or duplicate
strong definitions. `f_0068c9fa` is defined in game_060.c, registered for
0x0068c9fa and indexed exactly once. Whole-archive relocatable link passed.
The31 remaining external runtime/libc symbols resolve in the final probe link.
These are static/link facts; the exact CRT transfer has not been executed here.

## Preflight and limitations

The default runner link failed (rc3) on d2r_font_raster_measure,
d2r_font_raster_text and d2r_tbl_lookup. The successful invocation explicitly
adds frozen font_raster.c, font_tbl.c, dc6.c and tbl.c through --extra-src.
No runtime implementation change was needed.32 probe/runtime units compiled
without warnings. Runner rc0, status preflight, strict pass;322/334 imports bound,
12 unbound; no unfrozen dependencies. The no-run path returns after import setup
before guest thread/entry dispatch. Zero boots and no new captures.

Retry audit limitation: the helper's second argv accidentally reused its own
first private preflight output directory, while its summary reader expected a
new name. The runner succeeded; helper postprocessing initially returned1.
The summary path was corrected without another run. The original rc3 command,
result and failure log remain, but its report was overwritten by the successful
report. This affected only new lane scratch; no historical output was touched.
See retry-note.json and the two command/result/log sets. Do not rerun preparation
or sealing scripts against this immutable package.

Frozen runner provenance is complete/stable. Separate comparison to the original
shared tree records8 changed files (d2pal/dt1/dsound/excel headers and d2pal,
d2pal_test, dt1, dsound_adapters sources). These changes were not adopted.
No generated game source drift was found. The result is specific to the sealed
snapshot, not the latest shared runtime and not the historical w22/w41 runtime.

Remaining boundaries:12 unbound imports may become dynamic blockers; no current
CRT, menu, world, save/reload or gameplay claim; no accepted archive reproduction;
no1.14d archive/entry/annotation closure. No install assets or saved-state overlays
are supplied by the successor CRT diagnostic; reaching asset loading may stop it.

## Verification

`nice -n 10 python3 -B build/w45-archive-recovery/validate_archive.py` ran before sealing:

```text
PASS archive: 78 members, 13702 lifted definitions/index entries, target0068c9fa present
PASS 83 frozen dependency paths; whole-archive relocatable link; 31 external runtime/libc symbols remain for probe link
```

Read-only recheck (use this; do not rerun the build or validation writer):

```sh
python3 -B build/w45-archive-recovery/verify.py --require-ready
python3 tools/repo_guard.py tree
bash -n build/w45-archive-recovery/successor.sh
```

```text
PASS 708 sealed files; 79/79 generated sources match retained historical hashes
PASS 78 archive members; 13702 lifted symbols/index entries; target0068c9fa; complete frozen user-header dependencies
PASS whole-archive link; fresh archive SHA256 527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c
PREFLIGHT rc=0 status=preflight; 0 guest boots; 1.14d untouched
PASS source-only preflight; strict provenance/confinement checks
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Safe successor diagnostic — NOT EXECUTED

```sh
bash build/w45-archive-recovery/successor.sh
```

The script first checks the708-file seal and passing preflight, then allocates a
new entry-diagnostic directory under this snapshot's ignored build tree. It uses
nice10, the frozen1.14b image/runner/runtime, the fresh private archive and all
four explicit runtime additions; `--plan entry --timeout 180`. It does not reuse
historical paths, install assets or saved state. Exact script is also sealed at
`build/w45-archive-recovery/rebuild-114b-4y319t59/control/successor.sh`.

PROPOSAL: runner owner may add the four runtime dependencies to its default
link closure, with focused validation. This lane did not change that runner.
NEXT: boot owner may run the exact successor diagnostic and report the real
blocker. Keep canonical promotion and1.14d work separate.

## Root successor diagnostic — executed 2026-10-08

After independently passing `verify.py --require-ready`, root ran the sealed
`successor.sh` once. Output: `rebuild-114b-4y319t59/frozen/build/entry-diagnostic-EVh5SJ/`
under this lane. Build passed with zero warnings. Entry 0x006854f2 made 24,449
import calls and reached the runner's lower-bound stage `mpq_load` (#15), then
ended with `guest-exit` (process rc=0). **Strict acceptance failed** because
status was guest-exit; no frame was produced. Preflight bound 322/334 imports;
309 path/registry requests included 69 failures. This is execution evidence
for the fresh sealed snapshot only, not a gameplay or historical-archive claim.
The earlier "not executed" sections describe the worker handoff before this run.
Next: diagnose the path/registry and module requests with a properly configured
asset environment; preserve this first diagnostic rather than overwriting it.
