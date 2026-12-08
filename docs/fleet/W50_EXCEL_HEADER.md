# W50 excel-header — fifth public-header module (flash, test)

Date: 2026-10-08. Lane owner: w50-excel-header. Shared worktree; no git
writes, no nested agents, no installs, no schedules. Existing W47 header
report (`docs/fleet/W47_HEADER_CHECK.md`) is historical and read-only.

## Task

Extend the committed 24-check `tests/glm_wave47/public_header_test.py`
(four modules × six checks: C11 gcc/clang standalone, C++17 g++/clang++
standalone, C++17 g++/clang++ link-and-run against the real implementation
object) with a fifth module `excel_compile`, per FLEET_WAVE50.md:

- C11/C++17 with a real C object link (the C++17 consumer links against a
  gcc-compiled `runtime/src/excel_compile.o`).
- Grounded in commit a6d5c22 ("Add typed table compiler with persistent
  linker semantics"): `d2r_excel_linkers_create/free`,
  `d2r_excel_compile_source_order` and the rest of the published linker API.
- One small, meaningful create → retain → compile → free C++ consumer; no
  duplication of the whole-function suites in tests/astra_wave45..47.
- Prior four modules keep their exact behavior; run is serial, nice-10,
  with frozen sha256 inputs and post-run drift proof. No production or
  Makefile edits.

## Change

`tests/glm_wave47/public_header_test.py` only (owned):

1. New `MODULES` entry `excel_compile`
   (`runtime/include/d2r/excel_compile.h`, impl closure
   `runtime/src/excel_compile.c`, no extra libs — no pkg-config, no
   pthread/m).
2. Probe TU references every published symbol by address
   (`d2r_excel_compile`, `d2r_excel_compile_source_order`,
   `d2r_excel_linkers_create/free/register/resolve/count`,
   `d2r_excel_bin_free`, `d2r_excel_builtin_schema`) plus the public types
   (`d2r_excel_column/schema/status/error/bin/callbacks`, opaque
   `d2r_excel_linkers`) and the full status enum
   (`D2R_EXCEL_OK`..`D2R_EXCEL_CALLBACK`).
3. C++17 link main: minimal consumer —
   - argument-level rejections (zero-length compile,
     `d2r_excel_linkers_count(NULL,..)`, unknown builtin name);
   - `create` one scratch collection, wire it as
     `register_link`/`resolve_link` callbacks;
   - table one (type 17 registration, slot 7) over authored TSV: ids
     0,1,0 — the third row dedupes "Alpha";
   - table two (type 19 string reference, same slot 7) compiled against
     the RETAINED collection: resolves Beta=1, Alpha=0, miss=UINT32_MAX;
     `d2r_excel_linkers_count` still 2 (lookups never grow the slot);
   - `d2r_excel_bin_free` zeroes the handle;
   - `d2r_excel_builtin_schema("EXPERIENCE")` existence (8 columns,
     stride 32, ASCII case-insensitive);
   - `free` the retained collection + documented `free(NULL)` no-op.
   The deep type/rollback/oracle matrix stays in tests/astra_wave45..47.
4. `excel_compile.h` graduated off the WATCHED list (it sat there during
   W47 concurrent authoring, non-gating) into the frozen, used input set.
   WATCHED is now empty; the drift messages were made generic.

## Verify (exact commands and real output)

```
$ python3 tests/glm_wave47/public_header_test.py
run dir: .../build/w47-header-check/run-1791446090-422813-nziisu0f
d2pal                PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++17/g++=PASS C++17/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
dt1                  PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++17/g++=PASS C++17/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
dsound_adapters      PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++17/g++=PASS C++17/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
game_audio_binding   PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++17/g++=PASS C++17/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
excel_compile        PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++17/g++=PASS C++17/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
frozen source drift: none
overall: PASS
```

30 checks total (5 × 6), all PASS, zero drift. excel_compile run stage
(identical under g++ and clang++):

```
argument rejections ok
table one: ids 0,1,0 (dedupe)
table two: retained resolves Beta=1 Alpha=0 miss=4294967295
excel_compile create-retain-compile/free consumer ok
```

Frozen hashes recorded by the run (results.json, before == after):

- `runtime/include/d2r/excel_compile.h`
  `8c17f67db6f410886c1982614fbf94d2605ac5790b40d968b60323a9eba9e8e2`
- `runtime/src/excel_compile.c`
  `beb357d47e913607f267534ced1db37a7efbbde15dbb2ff43511acf480a3b324`

`python3 tools/repo_guard.py tree` → clean (0 violations). No boot, no
aggregate, no game bytes, no production/Makefile edits.

## Boundaries

- The fifth module proves the header contract and the linker lifecycle;
  it makes no gameplay, loader, or 36-table claim (the builtin schemas
  are checked for existence only).
- The existing W47 header report remains the historical record for the
  four original modules; this lane's evidence is the run above.
