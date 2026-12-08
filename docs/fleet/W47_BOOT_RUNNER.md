# W47 boot runner dependency closure

STATUS: done; focused GCC/Clang verification passed. READY TO COMMIT.

The default runner now includes `font_raster.c`, `font_tbl.c`, `dc6.c`, and
`tbl.c` in its runtime source list. Existing missing-input checks and freezing
therefore cover them automatically. `user32_text_adapters.c` consumes font
measurement/rendering and TBL lookup; font rasterization in turn consumes the
font table and DC6 decoder. No runtime implementation was changed.

Compilation units are deduplicated by resolved path, with the first unit's
flags retained. Existing invocations supplying the newly default sources as
`--extra-src` remain linkable. Discovered adapter duplicates retain registration
tracing; default runtime duplicates retain their original flags. Different
source files sharing a basename remain separate units.

## Focused verification

```sh
nice -n 10 python3 -B tests/astra_wave47/boot_dependencies_test.py
```

The asset-free test compiles the actual probe, runtime, and discovered adapters
with GCC and Clang sequentially, against an authored object defining only the
lifted-library interface arrays/counts. It creates no archive and never executes
the linked probe. Default and duplicate-extra links are checked independently.
Each compiler also performs four negative links, removing each new object in
turn and requiring an unresolved-symbol failure. Missing-source cases verify
runner rc=2, the exact missing path, and no compiler output directory.

Duplicate coverage includes repeated default sources, a direct build API source
symlink alias, repeated discovered adapters, preserved compilation flags, and
two distinct extra sources both named `tbl.c`. The alias test applies to
`build_probe`; it does not claim CLI freezing deduplicates differently named
symlink inputs.

Every compiler input dependency is checked against the frozen manifest (system
headers excluded by the runner's existing `-MMD` behavior). Live source/header
hashes are checked against the frozen bytes after linking; runner and test
hashes are also recorded and checked for drift. Build records preserve argv,
warnings, depfiles and source hashes in unique lane-private evidence directories.

No private game inputs, guest boots, archive writes, aggregate builds, shared
build outputs, installs, git writes, or nested agents. This proves native link
closure, not startup, gameplay, archive correctness, or current live-tree
acceptance after subsequent edits. Prior frozen boot packages are unchanged.

PROPOSALS: none required.
NEXT: root can integrate these owned files; future runner invocations no longer
need the four explicit extra sources. Boot diagnosis remains the boot owner's
separate lane.

## Recorded result

Final evidence: `build/w47-boot-runner/dependencies-p_td7wgk/`.
Console log: `build/w47-boot-runner/verification.log`.

```text
PASS gcc default link: 32 units, zero warnings, frozen dependencies
PASS gcc duplicate-extra link: 34 units, zero warnings, frozen dependencies
PASS clang default link: 32 units, zero warnings, frozen dependencies
PASS clang duplicate-extra link: 34 units, zero warnings, frozen dependencies
Ran 2 tests in 39.241s
OK
```

Both compiler manifests report `drift: []`. Four missing-input subcases and
eight omitted-object negative links passed within those two tests.
Scoped `git diff --check` returned 0 with no output.
