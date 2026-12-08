# DRLG comparison harness

Wave12 provides `tools/recomp/run_drlg.py`, a bounded, stdlib-only comparison
reader for private native DRLG captures and an existing local libd2 ABI-5
library. It does not build or boot the game. The predecessor's native C
harness remains a private draft; `platform/host/drlg_harness.c` has not been
promoted. No game assets, map dumps or reference implementation are embedded.

## Verified result (2026-10-07)

Seed 1, Nightmare, Act I: the historical **279 differing cells** describes
held-active sampling, not an invariant map-generation result. Rechecking the
three affected levels gives:

| Level | Held-active differences | Sequential differences | Sequential native → libd2 flags |
| --- | ---: | ---: | --- |
| 26 | 154 | 154 | 0x0005 → 0x0007 |
| 28 | 75 | 75 | 0x0005 → 0x0001 |
| 30 | 50 | 25 | 0x0005 → 0x0001 |

The sequential total is **254**. The previous 36/39 matches were collision-only
observations, not full room/preset equivalence. This wave reread the previous
39-level summaries but only recomputed comparisons for levels 26, 28 and 30.

A fresh level-30-only native run for each ordering independently reproduces
50 versus 25 differences. Both native processes returned zero. There were
zero conflicting overlap cells, and room geometry matched libd2. Full room
metadata still differs. The sequential residual is the 5×5 patch at
level-local subtile x=180..184, y=120..124 (native 5, oracle 1).
The held run instead has two 5×5 differences beginning at (240,60) and
(180,120), native 0 versus oracle 5 and 1 respectively.

## Ordering and comparison contract

The existing frozen harnesses differ only in room activation/sampling:

- Held: initialize level; capture room metadata; activate all rooms through
  1.14b entry 0x619db0; capture their collision maps.
- Sequential: initialize level; capture room metadata; for each room call
  0x619db0, capture its map immediately, then release through 0x619e00.

All 99 other frozen inputs compared equal. Their frozen translated archive
and the canonical read-only archive had SHA256
`aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d`.
The oracle library SHA256 was
`e2cb38c023c40d42279b4f9059ffa071eab4d52f8a89afc572390ac0625bdde8`.
There was no observed library drift. These are frozen predecessor executables;
this wave did not compile current runtime sources or establish their parity.

Neither ordering is declared universally correct. Sampling after activation
also changes room type fields, which explains another historical comparison
artifact. Keep pre-activation metadata separate from activated collision.

The reader clips room grids to the level rectangle and ORs overlapping cells,
matching the predecessor's policy. It uses separate coverage storage so a
legitimate 0xFFFF cell cannot be mistaken for an unvisited cell. This defect
is covered by a synthetic regression, but did not cause the measured cases:
they have no overlap conflicts. Truncated captures, malformed payloads,
seed/difficulty mismatch, wrong ABI and inconsistent dimensions fail closed.

## Exact remaining blockers

1. **Version/data alignment:** native captures use the recovered original
   1.14b archives. The existing libd2 C API describes 1.14d and has a no-argument
   context constructor; it exposes neither archive paths nor version selection.
   `reference/libd2/packages/drlg/src/ds1_data.zig` embeds its own DS1 blob.
   Changing a seed/difficulty argument cannot align those assets. The version
   labels in the report are capture/API contracts, not binary-version detection.
   An aligned 1.14b oracle asset set or an independently matched 1.14d native
   capture is required before blaming a translation defect or a version change.
2. **Preset semantics:** libd2 `collectLevelPresets` in
   `reference/libd2/packages/drlg/src/lib.zig` filters/deduplicates map presets,
   clips boundaries, uses DBM monster identifiers and adds outdoor shrines.
   The native draft dumps activated room preset chains. libd2 collects those
   presets before composing collision. Raw sets from these two interfaces are
   not an acceptance test. Add explicit phase and identifier normalization
   before comparing; do not simply discard unexpected native objects.
3. **Residual collision:** instrument the level-30 5×5 residual at its first
   write during 0x619db0 and align the oracle sampling phase/data. This is a
   collision parity blocker, not a crash, boot blocker or demonstrated lifter
   defect. No failure PC exists: both custom-entry calls completed.

## Reproduce

Synthetic checks require no private inputs:

```sh
python3 tests/drlg_harness_test.py
```

Private artifacts for this bounded run live under `build/w12-drlg/repro/`.
Run from the repository root (the two executables are already copied/frozen):

```sh
(cd build/w12-drlg/repro/sequential && nice -n 10 ./probe --image "$PWD/Game.exe" --mode act --root "$PWD/sandbox" --level 30) > build/w12-drlg/repro/sequential/stdout 2> build/w12-drlg/repro/sequential/stderr
(cd build/w12-drlg/repro/held && nice -n 10 ./probe --image "$PWD/Game.exe" --mode act --root "$PWD/sandbox" --level 30) > build/w12-drlg/repro/held/stdout 2> build/w12-drlg/repro/held/stderr
nice -n 10 python3 tools/recomp/run_drlg.py --native-log build/w12-drlg/repro/sequential/stdout --oracle build/w12-drlg/repro/libd2drlg.so --levels 30 --activation sequential
nice -n 10 python3 tools/recomp/run_drlg.py --native-log build/w12-drlg/repro/held/stdout --oracle build/w12-drlg/repro/libd2drlg.so --levels 30 --activation held
```

For retained whole-act captures, substitute `sequential-act.stdout` or
`held-act.stdout` and omit `--levels 30` to inspect only 26/28/30. The oracle
generates one Act I for the given seed, preserving its whole-act semantics;
this is not a seed/difficulty sweep. At most three levels can be compared.

Exit zero means an observation was produced, **not equivalence**. JSON always
marks successful comparisons `observation_only`, reports input hashes and
checks hash drift after execution; errors/drift exit 2. The activation option
is a required caller declaration, not inferred from older capture records.
No world gameplay, network, device execution or determinism is established.

## Wave13: bounded residual provenance and asset alignment

The reader now adds `mismatch_trace` for the first differing cell, including
its world/local coordinates, every covering native collision record and byte
offset, both covering room metadata records, XOR bits, and the inclusive
bounds of all differences. Room records are joined by geometry, not list
order. A matching level has a null trace. This is **capture provenance**, not
an instruction-level first-write trace or an equivalence verdict.

One frozen level-30 sequential capture was compared; no native executable,
canonical build or actual boot was run. It still has 25 differences, no overlap
conflicts, and equal room geometry. The witness is:

- Level-local subtile (180,120), world subtile (17680,6620), local tile (36,24).
- Native collision record 3 (zero-based), rectangle (17680,6620,60,60),
  room-local subtile (0,0), payload byte offset 0, value 5; oracle value 1.
- All residuals lie in inclusive rectangle (180,120)..(184,124), XOR bit 4.
- Both covering rooms have world tile rectangle (3536,1324,12,12), type 0,
  preset type 2. Native pre-activation `picked_file` is 0; oracle is 1.
  This is not evidence that the actually loaded DS1 variants differ: the
  native log lacks the post-activation selector, LevelPrest ID and DS1 path.
  Preset type 2 is a room classification, not a LevelPrest identifier.

The asset blocker is now narrower than wave12 established. A private audit
resolved files in patch_d2/d2exp/d2data order, comparing the seven LevelType 8
(Jail) DT1s and global Blank.dt1 with the oracle's compact records. **8/8
records, containing 166 tiles, are identical**, including tile order,
orientation/main/sub identity, rarity and every 25-byte collision block.
This compares the fields retained by the oracle, not the discarded DT1 art.
The files are Barracks basewall, barset, exitdn, floor, Torture, objects,
stairup, and Outdoors blank. All resolved from d2data.mpq. Relevant Levels.txt
row 30 and LvlTypes.txt row 8 also match the reference source rows; both native
text tables resolve from patch_d2.mpq. This does not verify runtime BIN table
contents or prove those source rows were compiled into the oracle library.

Both complete compressed blob byte strings were found inside the exact
frozen oracle library, binding the audited DT1 records to that artifact:

- DT1 blob SHA256: `05d728433ded1f155a7d718ebfda90865abd632f2bdf588f9ff2f89973a76603`.
- DS1 blob SHA256: `38b0a376de859f68d3946ecec6281a71549a8b715f289e308e818f58b8fe634a`.
- Oracle SHA256 remains `e2cb38c023c40d42279b4f9059ffa071eab4d52f8a89afc572390ac0625bdde8`.
- Native capture SHA256: `7611f509c15e9edbbe9fc444b735b56ec124c14a91f9e0fa41cf6f5ec323a1df`.

DS1 **content alignment remains unverified**. Blob identification is not DS1
parity. The selected preset ID/path and its activation phase are the next
required observations; raw activated unit chains remain incomparable with
filtered DBM identifiers. No translation fault or version-change cause is
established. The top-left room tile is now a precise target for a subsequent
private harness first-write probe, once the selected DS1 is known.

Private audit code, frozen inputs, per-file raw/projected hashes and results
stay under `build/w13-drlg/`. Reproduction from this workspace:

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w13-drlg/asset_audit.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w13-drlg/trace-a66wrg1t/verified/tools/recomp/run_drlg.py --native-log build/w13-drlg/trace-a66wrg1t/inputs/build/w12-drlg/repro/sequential/stdout --oracle build/w13-drlg/trace-a66wrg1t/inputs/build/w12-drlg/repro/libd2drlg.so --levels 30 --activation sequential
```

Nine synthetic tests pass (including overlap provenance, world origin,
reordered room lists, half-open boundaries, and a matching negative control).
Frozen input and archive hashes showed no drift. No C was added or promoted;
GCC/Clang builds were unnecessary. This wave does not repeat the three-level
ordering experiment or make gameplay/device/determinism claims.

## Wave15: selected DS1 and activation state aligned

A fresh, bounded level-30 custom-entry run of the frozen predecessor executable
under GDB identifies the room at world tile (3536,1324,12,12):

- LevelPrest **215**, before and after activation.
- Room payload `picked_file`: **0 → 0**.
- Owning map file selector: **2 → 2** (zero-based, File3).
- Runtime LevelPrest table File3:
  `DATA\GLOBAL\TILES\Act1\Barracks\JailNE3.ds1`.
- The exact frozen oracle, observed during collision materialization, has map
  rectangle (3536,1324,12,12), LevelPrest **215**, selector **2**, and path
  `Act1/Barracks/JailNE3.ds1`.

The room payload selector is distinct from the owning map's DS1 selector.
The earlier native0/oracle1 room metadata comparison therefore does **not**
establish different selected files. These observations supersede the missing
ID/path/post-activation prerequisites above, for this one room only.

Patch/expansion/base archive lookup resolves the selected DS1 from d2data.mpq.
Its 4,334 raw bytes have SHA256
`c51be12a827be3bb9cbb2a9c03990dd54fadde74fea5306eeb036b2a993baf64`.
All ten compared structural fields match the record in the embedded oracle
blob: width, height, substitution type, act ID, walls/orientations, floors,
shadow, substitution tags, objects and substitution groups. Both normalized
JSON projections have SHA256
`90523e545bc01253aaea40efeb15f55f439c26eafaed081e79fa247ec2603620`.
The complete compressed blob occurs verbatim in the pinned oracle library.
This comparison excludes NPC paths and other fields omitted by that blob.

The post-activation native DS1 buffer is **not** byte-identical to the source:
313 bytes differ, with XOR4 on192 bytes and XOR132 on121 bytes. This is an
observed activated-buffer delta, not evidence that the archive differs, nor
proof that those deltas cause the collision residual. Its buffer pointer and
file structure were captured separately from the source archive. No first-write
instruction or timing of these mutations was observed.

The new collision capture still gives **25 differences**, overlap conflicts0,
and first witness (17680,6620), native5/oracle1. DS1 selection and the retained
source structure are now aligned; the residual cause is still unresolved.
Next work should trace collision construction at this room's top-left subtile,
including neighboring-room tile updates and the effective loaded DT1 set.
No translation defect, full asset parity or game equivalence is established.

Private evidence is `build/w15-map-trace/trace-zabim8bb/`: frozen inputs and
SHA256 manifest, native/oracle selections, native stdout/stderr, activated
buffer, asset-alignment.json, comparison.json and verification.json. The probe
SHA256 is `d3c678fba5852ade5785c768f627f1b2d2bd96b276019b7d0df1c2a3866132c1`;
the oracle hash is the wave13 hash above. Source and frozen-input drift checks
returned an empty list. GDB observes the existing executables; no C source
was changed or compiled. All raw assets, memory dumps and debugger scripts
remain ignored. No canonical build, boot or gameplay was performed.

Read-only-input verification (reports remain under the ignored run directory):

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w15-map-trace/align.py
PYTHONDONTWRITEBYTECODE=1 python3 build/w15-map-trace/verify.py
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

The first two commands use `build/w15-map-trace/current` to select the evidence
run. `trace-command.json` retains the exact native GDB command. The companion
`build/w15-map-trace/oracle_trace.py` observes the frozen oracle with:
`nice -n 10 gdb -q -batch -ex 'source build/w15-map-trace/oracle_trace.py' --args /usr/bin/python3`.
Initial debugger attempts exited early due to argument-redirection and optimized
parameter assumptions; corrected entry breakpoints completed normally. The
successful final observations, not those incomplete attempts, support this report.

## Wave17: first observed changing write and loaded tile provenance

A bounded GDB observation of the same frozen sequential custom-entry executable
locates the first residual cell, world subtile **(17680,6620)**, and watches its
host backing memory from the pre-activation level dump through the target room's
collision sample. A separate locating run supplies the guest address; each
observed run checks the actual sampled room's collision pointer against that
address. The watch is installed before any room activation in this level.
Three instrumented runs (write, source operand, tile provenance) completed
normally and each observed one value change:

- **0 → 5 at guest PC `0x0064d7b8`**, inside `0x0064d720`.
- Caller chain includes `0x0064d9f0`, `0x0064db80`, `0x006195b0`,
  `0x00643720`, `0x0061aed0` and `0x0061b010`.
- Harness phase: `room_tiles` for **(3536,1324)** itself, before its immediate
  sequential sample. No preceding room activation changed this watched value.
- The source operand byte is **5**, with low DI also 5, source index zero,
  and destination equal to the subsequently confirmed collision-cell pointer.
- Observing the tile-block accessor `0x00603dd0` ties this byte to offset
  **60** of its runtime tile record: collision-block offset 40 plus 20,
  consistent with the bottom source row supplying the top destination row.

The loaded record's orientation/main/sub identity is **(0,30,0)**, rarity 0.
Its retained 41-byte projection (identity/rarity and collision block) matches
**Act1/Outdoors/Blank.dt1, index 1**, resolved from **d2data.mpq**, and the same
record in the oracle's embedded DT1 blob. All 25 collision bytes are 5.
Projection SHA256:
`b05b75e9889b173f992a1becc66df8b36fde0c5f53ea888183594889188d0ea2`.
This proves membership of this selected runtime record; it does not audit the
entire effective runtime library or identify every tile contributing nearby.

The fresh traced capture still differs at **25 cells**, with **0 conflicting
overlap cells**, native5/oracle1 at the original witness. Thus this sequential
residual is already present during its own room construction, rather than being
introduced by a later room before this sample. The writer receives bit4 in its
source byte; the observed write does not demonstrate an OR/store translation
fault. Earlier activation may still influence tile selection. Why native stamps
this blank tile while the oracle ends with1 remains unresolved: trace the native
selection and oracle materialization decision next. No translator fix, ordering
fix, version-change attribution or oracle-algorithm fix is justified yet.

These are **first observed value-changing writes**, not a complete store log:
GDB's value watch omits same-value stores, including possible zero initialization.
Only the first subtile was watched, not all25. Observation stops at its sample,
before release; it does not establish subsequent held-active behavior. The
prior 50-versus25 ordering result, selected LevelPrest215/selector2/JailNE3.ds1
alignment, ten-field DS1 parity, unexplained activated DS1 mutations, incomplete
cross-version asset coverage and preset phase/identifier objections still stand.
No oracle first-write trace or original-x86 differential execution was done.

Private artifacts: `build/w17-map-write/write-08zogzrm/`. `manifest.json` pins
nine copied input files, including executable, image, three MPQs, oracle,
comparison reader, MPQ reader and DT1 blob. Source and copy drift checks are
empty. Probe and oracle SHA256 remain the wave15 values above. Debugger scripts,
raw runtime tile, register/backtrace evidence and captures stay ignored under
`build/w17-map-write/`. Each debugger invocation has a 120-second bound and the
watch has a 64-change bound. No C was added/promoted or compiled; no boot,
canonical build, gameplay, device or determinism claim is made.

Verification (uses the private `current` pointer):

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w17-map-write/tile_audit.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w17-map-write/verify.py
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

The verifier re-compares the traced capture with the frozen oracle, asserts the
watch/source/tile evidence and checks every source and frozen input hash before
and after. `verification.json` records evidence hashes. The tracked comparison
reader and its nine synthetic tests are unchanged.

## Wave18: the residual crosses a later seam-update phase

A bounded private trace now explains why this sequential sample retains the
blank tile while the oracle stamps collision1. At world tile **(3536,1324)**,
the owner is the **northern room (3536,1312)**, local tile **(0,12)**, in its
far-edge row. It is not an independently selected floor owned by the sampled
room. The native lookup at `0x006704f0` and update at `0x00671420` show:

1. Northern-room activation selects `(orientation,main,sub)=(0,30,0)`, rarity0,
   using grid flags `0x81e00046`. The selected collision block is uniformly5.
2. Target-room activation `(3536,1324)` revisits that tile with the same grid
   flags. Its tile pointer and draw flags `0x6008` remain unchanged. The target
   collision sample is5, with exactly this first update already observed.
3. Later activation `(3524,1312)` also leaves the same tile unchanged.
4. Later activation **(3524,1324)** passes grid flags **`0x800200c6`**. The same
   native tile-data record changes its library pointer to `(0,0,0)`, rarity1,
   with a uniformly-zero collision block; draw flags become **`0x6049`**.

The frozen oracle's final stamp at target room-local tile(0,0) has exactly one
contributor, from northern room(3536,1312). Its original retained tile is the
same blank identity, local(0,12), flags `0x6008`, collision5. Its effective
post-replacement tile is `(0,0,0)`, rarity11, collision0, draw flags `0x6049`.
The flag-to-collision rule contributes1 from flag `0x40`, and neither flag
`0x02` nor `0x80` contributes. Thus its effective tile contribution is1.
Native and oracle rarity differ; this observation establishes equal effective
collision blocks here, not identical RNG streams or tile selection globally.

This identifies a **sampling-phase difference** for the witness: the native
sequential capture is taken before the later seam re-selection that the oracle
has incorporated before stamping. Earlier activation supplies the northern
owner's blank; a later activation supplies its replacement. The earlier
first-write result remains valid:5 is stamped during the target activation.
These statements describe successive states of the same seam, not contradictory
asset observations or an observed translator defect.

The fresh native capture still has **25 differences, overlap conflicts0**, with
native5/oracle1 at(17680,6620). No collision mismatch is claimed fixed. This
trace does not measure the target collision cell after its release, prove that
resampling would eliminate the full patch, or resolve the held-active50 case.
Native tile-state convergence does not prove post-release collision-state
convergence. No owned harness defect was demonstrated, so no C harness,
comparison reader or test change was promoted. No decoder/lifter edit proposed.

Private evidence is `build/w18-map-selection/selection-vpfja3sx/`: native
selection entry/return pairs, three before/after updates of one tile-data
record, the immediate target sample, oracle original/effective stamp, fresh
native capture, frozen dependencies and SHA256 manifest. Eight source/copy
inputs check without drift. Both final debugger runs exit normally. Initial
oracle attempts had ineffective callback filtering and unavailable optimized
probe variables; only the completed explicitly filtered run supports the
oracle claim. Each debugger invocation is timeout120/nice10. No compiler,
canonical build, boot, installation or game-byte promotion was performed.

Exact read-only-input verification (writes reports only in the private dir):

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w18-map-selection/verify.py
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

To repeat the observations with the frozen inputs:

```sh
timeout 120 nice -n 10 gdb -q -batch -ex 'source build/w18-map-selection/native.py' --args build/w18-map-selection/selection-vpfja3sx/inputs/probe > build/w18-map-selection/native-gdb-final.log 2>&1
timeout 120 nice -n 10 gdb -q -batch -ex 'source build/w18-map-selection/oracle.py' --args /usr/bin/python3 > build/w18-map-selection/oracle-gdb-final.log 2>&1
```

Next: define and instrument matched collision sampling phases, including native
collision update/removal when this northern tile is replaced after the target's
release. Preserve the existing sequential/held observations; do not silently
replace their contract with the oracle's final materialization phase. Selected
DS1 alignment, omitted fields, other levels and preset semantics remain scoped
as in the preceding sections.

## Wave19: final collision resampling does not converge

The value watch now continues through all 15 sequential room activations and
releases, including the later seam replacement. Two fresh bounded runs of the
same frozen native executable complete normally. The original immediate
sequential capture remains **25 differences**, overlap conflicts0, first world
subtile **(17680,6620), native5/oracle1**. Its provenance and contract are unchanged.

Calling the release entry does **not** clear this target's active-room pointer
in this experiment. From the immediate target sample through the last release,
its active-room, collision-map and cell pointers remain unchanged. The northern
owner also retains an active-room pointer at the observed boundaries. The
later activation **(3524,1324)** therefore updates the target's still-referenced
collision map, not merely an unreferenced old buffer:

- First observed value change: **0→5 at `0x0064d7b8`**, during target activation
  (3536,1324), as previously reported.
- Second observed change: **5→0 at `0x0064d87b`**, in `0x0064d7e0`, reached
  through replacement helper `0x0064dad0` from seam update `0x00671420` during
  (3524,1324). All25 patch cells change from5 to0 across this update.
- A separate scoped `d2r_store16` entry trace records **25 clear stores5→0** at
  `0x0064d87b`, followed by **25 same-value stores0→0** at `0x0064d7b8` through
  `0x0064d720`. These cover every cell of the 5×5 target patch exactly once
  in each pass. The replacement zero block is applied.
- Tile flags remain `0x6008` through clearing and replacement stamping.
  `0x006707d0` then changes them to `0x6049`; collision stays0. No entry to
  extra-flag collision routine `0x0064d960` occurs within this scoped update.
  This observes the executed call sequence, not a proof that a missing call
  should be added to the native game or translator.

A final read of **all15 still-active room collision maps after the complete
sequential activate/sample/release loop** gives **50 differences**, overlap
conflicts0: 25 cells native0/oracle5 at level-local(240,60)..(244,64), and the
original25 cells now native0/oracle1 at(180,120)..(184,124). The full million-cell
composite equals the historical held-active composite, not only its mismatch
count. The first final mismatch sorts at world(17740,6560); the original target
remains world(17680,6620). Pre-activation room geometry remains equal; full room
metadata and preset semantics are still not equal/aligned.

A fresh oracle trace again observes one target contributor from the northern
owner, effective zero block and flags`0x6049`, yielding1. Thus sampling after
all room activations narrows the phase comparison but **does not establish
collision convergence**: native final0 still differs from oracle final1.
The prior native-rarity1/oracle-rarity11 difference remains. The held50 versus
sequential25 observation is now consistent with reading different times in a
collision state that later converges to the held grid. No phase-only correction
to the harness is demonstrated, so the C draft remains private and the reader
and tests are unchanged. Do not replace the original25 result with the final50,
or label the final resample as an immediate sequential capture.

The long-lived hardware watch still reports **value changes only** and cannot
exclude same-value stores elsewhere. Only the additional scoped store-entry
trace observes the 25 zero→zero writes; it is not a global exhaustive store log
or a trace of other store widths. Pointer retention was observed at call/update
boundaries, not an exhaustive allocation-lifetime proof. No forced destruction,
reactivation, original-x86 differential run, gameplay or device run was done.
DS1 mutation causality, omitted asset fields, cross-version coverage, other
levels and preset normalization retain their earlier limitations. No decoder,
lifter, game-data or oracle patch is justified by this observation alone.

Private evidence: `build/w19-map-phase/phase-sppucaxr/`. `native-phase.json`
contains lifetime snapshots and changing writes; `detail/` contains the second
trace plus scoped call/store entries; `final-collision.json` contains all final
room grids; `oracle-stamps.json` contains the fresh oracle observation.
`phase-comparison.json` explicitly distinguishes immediate sequential, final
resample and historical held sampling. `manifest.json`, frozen `scripts/` and
`verification.json` retain input/evidence hashes. Probe/oracle hashes remain
those reported above; all15 source/copy input pairs verify without drift.
An initial debugger setup failed before execution because `act` was inlined;
the corrected observer uses the final release return. Only the two normal
native runs and normal oracle run support these conclusions. All debugger runs
use timeout120/nice10; no compilation, canonical build or boot was performed.
GCC/Clang checks are inapplicable because no C was changed.

Verification (writes private reports only, with `current` selecting this run):

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 build/w19-map-phase/verify.py
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

For a fresh unique replay, run `python3 build/w19-map-phase/prepare.py`, use its
printed directory as `RUN`, and run these commands from the repository root:

```sh
timeout 120 nice -n 10 gdb -q -batch -ex 'source build/w19-map-phase/native.py' --args "$RUN/inputs/probe" > "$RUN/native-gdb-final.log" 2>&1
timeout 120 nice -n 10 gdb -q -batch -ex 'source build/w19-map-phase/detail.py' --args "$RUN/inputs/probe" > "$RUN/detail-gdb.log" 2>&1
timeout 120 nice -n 10 gdb -q -batch -ex 'source build/w19-map-phase/oracle.py' --args /usr/bin/python3 > "$RUN/oracle-gdb.log" 2>&1
```

Next: independently compare original-x86 replacement/flag ordering with the
observed translated update, and investigate the second final patch before
attributing the final mismatch to either native translation or oracle logic.
Changing collision bits or restamping flags to force a match is not warranted.

## Wave24: original-x86 replay confirms the scoped replacement ordering

The existing private difftest environment (`build/venv`, Unicorn 2.1.4) supports
an original-x86 check without installation or a shipped emulator. Default
system Python lacks Unicorn; the documented virtual environment does not.
A bounded private GDB observer captures the exact translated entry state at
`0x00671420` for world tile (3536,1324), during later activation (3524,1324).
Before allowing the translated function to continue, it executes the original
x86 function and its reached callees against copies of that entry memory.

The completed replay executes **1,942 instructions across 23 frozen pages**,
returns normally, and uses **no callee/import stubs**. Every executed instruction
is checked byte-for-byte against the frozen original 1.14b PE, whose SHA256 is
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
The native probe and libd2 hashes remain the predecessor hashes above.
An offline replay from the saved pages independently reproduces the instruction
and write sequences. At the translated return, all eight general registers,
seven modeled arithmetic/direction flags and **334 distinct bytes written by
x86** agree. A one-bit corruption of the expected-byte comparison is detected.

Original x86 executes the same scoped order observed in wave19:

- Replacement helper `0x0064dad0`, clear `0x0064d7e0`, stamp `0x0064d720`,
  then flag helper `0x006707d0`.
- Every cell of the target 5×5 patch receives a zero clear at `0x0064d87b`,
  followed by a zero restamp at `0x0064d7b8`: 25 stores in each pass.
- Flag-helper stores follow those collision stores, with values `0x6008`,
  `0x6009`, `0x6049`, `0x6049`, `0x6049`. The intermediate `0x6009` is now
  observed within the helper; the previous boundary observation remains valid.
- No entry to `0x0064d960` occurs in this replay. The x86 final patch is zero,
  matching the translated result for this exact pre-update state.

The same native process completes all15 activation/release pairs. Its immediate
capture still has **25 differences**, native5/libd2 1 at the original witness.
Its final resample has **50 differences**, comprising 25 native0/libd2 5 cells
at local(240,60)..(244,64) and 25 native0/libd2 1 cells at(180,120)..(184,124).
Overlap conflicts remain0. The complete final composite again equals the
historical held-active composite. No result was replaced or normalized away.

This is a **matched-entry original-instruction replay**, not an original-game
DRLG run from initialization. The input state was produced by the frozen
translated executable. Upstream state/RNG/lifetime differences remain possible;
the second patch was not traced. The check compares final values at all addresses
written by x86, not an exhaustive trace of native-only writes, and checks only
the seven modeled flags, not all architectural state. Lazy memory snapshots
come from the paused native arena; this is not an independent Win32 permission
or allocation model. There were no stubs on this executed path. The replay has
200,000-instruction/512-page bounds and the GDB process has timeout120/nice10.

Consequently the observed clear/restamp/flag ordering is **not unique to the
translation** for this input. This narrows attribution but does not establish
that libd2 is globally wrong or that the whole native map matches original x86.
No harness, reader, test, lifter or oracle fix is justified. Existing DS1,
rarity, omitted-data and preset limitations stand. No C was written/compiled,
no canonical build or boot was run, and no world-frame, Apple launch,
multiplayer or guest-resume proof is supplied.

Private evidence: `build/w24-map-original/original-mo_5wny5/`, including
`pages/`, `original-comparison.json`, `final-collision.json`, `gdb.log`, frozen
`scripts/`, `manifest.json` and `evidence-hashes.json`. All15 source/copy pairs
verify without drift. An earlier successful exploratory run is retained at
`build/w24-map-original/original-vypxifn9/`; final conclusions use the second run,
which also captures all final room grids. All raw instructions/state stay ignored.

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 build/venv/bin/python build/w24-map-original/verify.py build/w24-map-original/original-mo_5wny5
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

The first command replays frozen x86 pages, checks PE identity, native return
values, ordering, the negative control, input/evidence hashes, and all three
collision sampling contracts. Next: trace the second patch or obtain independently
initialized original-game state before attributing the remaining map divergence.

## Wave25: second patch loses overlapping collision during seam replacement

Three bounded frozen native runs now trace the other final patch: world subtile
**(17740,6560)**, world tile **(3548,1312)**, level-local subtiles
(240,60)..(244,64). Its immediate sample is uniformly5; its final sample is
uniformly0, while libd2 remains5. The original patch and both bad comparison
results are preserved: **immediate25 differences; final50; overlap conflicts0**.
All three final full grids equal the historical held-active grid.

Two distinct native floor records cover the second patch. Room(3548,1312)
owns a blank at local(0,0). Room(3536,1312) owns another blank at local(12,0),
on its eastern edge. Both initially reference the same blank library record,
identity/rarity(0,30,0,0), collision5, flags0x6008. The target's own blank record
remains unchanged from its first sample through all14 subsequent release-return
observations, including the final release. The collision pointers also remain
unchanged at observed boundaries. These are boundary observations, not an
exhaustive allocation-lifetime or same-value-write trace.

During later activation **(3536,1300)**, seam entry **0x00671420**, grid flags
**0x800200c6**, replaces only the western owner's record. It becomes
identity/rarity **(0,0,0,11)**, uniformly-zero collision, flags0x6049. A first-cell
hardware watch, installed before this level's activations and checked against
the actual sample pointer, records exactly two value changes:

- 0→5 at **0x0064d7b8**, during target activation(3548,1312).
- 5→0 at **0x0064d87b**, during activation(3536,1300), inside clear0x0064d7e0
  reached through replacement0x0064dad0 and seam update0x00671420.

The complete patch is5 before that update and0 after it. This is the earliest
observed operation causing the second patch's collision divergence: clearing
the replaced blank removes bits also represented by the retained self blank.
It is not evidence that the retained blank was removed or that a different
collision source byte was loaded.

A fresh oracle stamp trace finds exactly **two contributors** at this location:
the target's own blank contributes5; the western owner's effective replacement
has zero collision and flags0x6049, contributing1. Their final OR is5. Both
native final floor records have the same retained identity, rarity, collision
block and flags as these oracle contributors. In this patch even replacement
rarity11 agrees; the first patch's prior rarity1/11 discrepancy remains.
The frozen reference source corroborates final OR composition and its extra
flag rule. Therefore agreement of final tile records does **not** imply
agreement with the history-dependent native collision buffer. The reader's
zero overlap-conflict count concerns overlapping room grids, not overlapping
tile contributors within one room; it does not contradict this result.

Original x86 replay of this second seam update executes **1,842 exact-PE
instructions, 22 frozen pages, no stubs**, returns normally, and matches native
in eight GPRs, seven modeled flags and **334 distinct x86-written bytes**.
Offline replay reproduces the exact instruction/write sequence. All25 patch
cells begin5, receive a zero clear at0x0064d87b, then a zero restamp at0x0064d7b8.
Only afterward do tile flags pass6008/6009/6049. There is no0x0064d960 entry.
A one-bit expected-byte corruption is detected by the comparison. The x86
write trace is complete for this bounded replay; native observation comprises
the first-cell value watch, patch snapshots and return-state comparison, not
an exhaustive native store log.

This narrows the discrepancy to **live clear/restamp history versus final
contributor composition for the observed state**. No owned harness defect or
input-initialization difference is needed to explain this local result. It
still does not prove that original-game initialization reaches the captured
state: the replay starts from translated memory. Do not infer full original
parity, global oracle incorrectness, or an upstream RNG/DS1/lifetime fix.
Prior omitted-data, version, preset, first-patch and whole-game limitations
remain. No collision bit correction or harness promotion is justified.

Private evidence: `build/w25-map-second-patch/second-dtr_kl14/`. Initial native
trace, `ownership/`, `replay/`, original pages, oracle stamps, frozen scripts,
23 source/copy pairs and evidence hashes are retained. Native executable, PE
and oracle hashes equal wave24. All source/copy hash checks report drift[].
Current reader and tests were also frozen and remain unchanged; the historical
executable is not a build of current runtime sources. Each GDB run is bounded
by timeout120/nice10; x86 retains200000-instruction/512-page limits. No compiler,
Ghidra, install, canonical build, game boot, git write or delegation was used.
One initial verifier assertion guessed12 remaining release boundaries; the
recorded count is14 (target is second activation), and the verifier was corrected
without rerunning or changing observations. All four debugger runs exited
normally. No tracked game-derived bytes were added.

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 build/venv/bin/python build/w25-map-second-patch/verify.py build/w25-map-second-patch/second-dtr_kl14
PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py
python3 tools/repo_guard.py tree
```

The focused private verifier checks both owners, unchanged self record, source
blocks, changing writes, exact original replay and negative control, all three
native captures, the two oracle contributions, both residual sets, complete
held-grid equality and drift. No production reader/test changes were necessary.
Next blocker: establish independently initialized original state at these seam
entries, or explicitly validate an oracle temporal-collision contract against
that independent run. Rebuilding collision by OR-ing final tile records is
not a proven substitute for native update history. No runtime/lifter/CPU or
oracle patch is proposed on this evidence alone.
