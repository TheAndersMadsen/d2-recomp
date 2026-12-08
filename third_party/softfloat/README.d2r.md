# README.d2r.md — the d2-recomp SoftFloat wrapper notes

Not part of the SoftFloat distribution. This note describes only the local
wrapper files in `third_party/softfloat/` and how they sit on the vendored
Berkeley SoftFloat 3e subset. It is descriptive, not a legal conclusion; the
full inventory of record is [docs/THIRD_PARTY.md](../../docs/THIRD_PARTY.md),
and `tools/check_third_party.py` re-derives the local facts mechanically.

This file resolves the pointer cited at `d2r_softfloat.c` line 2 (registered
known-dangling by the wave-15 license checker until it was added on
2026-10-07, wave 17 w17-docrefs).

## What is in this directory

- **67 upstream files, copied into the tree:** 59 `.c` files, the 7 upstream
  headers (`internals.h`, `opts-GCC.h`, `primitives.h`, `primitiveTypes.h`,
  `softfloat.h`, `softfloat_types.h`, `specialize.h`), and `COPYING.txt`.
  The subset covers extF80 (80-bit) arithmetic, comparisons, conversions and
  rounding, the f32/f64 conversion targets of those operations, the shared
  128-bit integer primitives, and the state/exception-flag routines.
  Upstream project page:
  <https://www.jhauser.us/arithmetic/SoftFloat.html>
- **4 locally authored files**, each self-identified as "Not part of the
  SoftFloat distribution":
  - `platform.h` — replaces upstream's per-target `build/<target>/platform.h`.
    Pins little-endian hosts only, `INLINE` = `static inline` (header helpers
    need no external definitions, so `-O0` builds link), gcc/clang builtins
    for count-leading-zeros and `unsigned __int128`, `SOFTFLOAT_FAST_INT64`
    (the `extF80_*` value API exists; the `extF80M_*` path is not built), and
    `THREAD_LOCAL` = `_Thread_local`, so the rounding mode, exception flags
    and extF80 rounding precision are per-thread state.
  - `d2r_softfloat.h` — the one header project code includes; it applies
    `platform.h` before upstream `softfloat.h` so declarations and the
    `THREAD_LOCAL` qualifiers match the definitions in the wrapper's build.
  - `d2r_softfloat.c` — a single-translation-unit build that `#include`s all
    59 vendored `.c` files, so consumers compile one object file and need no
    per-file build rules.
  - `README.d2r.md` — this note.

## License

The upstream files are governed by `COPYING.txt` in this directory (Berkeley
SoftFloat Release 3e, John R. Hauser, 2018 January 20; copyright The Regents
of the University of California). That text states it applies to the whole of
Release 3e **and to each source file individually**; it is not reproduced
here, to avoid drift from the authoritative copy. The locally authored
wrapper files carry no separate license text. Nothing in this note modifies,
reinterprets or summarizes away any license condition.

## Build

```sh
cc -std=c11 -Ithird_party/softfloat -c third_party/softfloat/d2r_softfloat.c
```

The upstream sources are included by `d2r_softfloat.c` as they sit in the
tree; three upstream constructs trip the project's `-Wall -Wextra -Werror`
policy, so exactly two diagnostics are silenced for that one translation
unit: `-Wimplicit-fallthrough` (the intended switch fall-through in
`extF80_roundToInt.c`) and `-Wunused-label` (`packReturn` in
`s_roundPackToF32.c` / `s_roundPackToF64.c`). Both gcc and clang compile the
wrapper clean at C11 with those flags; current evidence lives in
[docs/THIRD_PARTY.md](../../docs/THIRD_PARTY.md) and
`docs/fleet/status/w17-docrefs.md`.

## Integration status and limits (re-verified 2026-10-07)

- **No build integration.** No `Makefile`, `platform/host/host.mk`, CMake or
  app target compiles or links this directory, and `d2r_softfloat.h` has no
  consumers outside `third_party/` (grep over `runtime/`, `platform/`,
  `tools/`, `tests/` finds none).
- **The shipped fp80 implementation does not use SoftFloat.**
  `runtime/include/d2r/fp80.h` states "No SoftFloat dependency is needed" and
  `runtime/src/fp80.c` computes its x87 primitives with integer arithmetic.
  The vendored subset is held by the fp80 task lineage to adopt or drop; it
  is dead code for the current build.
- **Provenance is open.** No upstream commit, tag or release hash is recorded
  in the tree and no pristine upstream copy exists on this machine, so
  byte-level identity with upstream Release 3e is **not** verified here. The
  identity evidence is limited to the in-file "Release 3e" notices and the
  `COPYING.txt` date. Do not describe this subset as "unmodified upstream"
  beyond the wrapper's own claim.
- **Checker registration.** `tools/check_third_party.py` lists this file as
  an expected optional entry: while it exists, the `d2r_softfloat.c`
  reference resolves and the formerly known-dangling registry entry is
  inert; the census counts this note among the locally authored files.
