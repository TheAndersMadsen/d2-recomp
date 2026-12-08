# Apple game identity validation (w23-apple-identity)

Bounded, read-only, build-time validator for the exact PE hash identity that
Apple resource preparation consumes. Owner: w23-apple-identity. Status:
complete for the contracted scope; the CMake wiring itself is a proposal to
w22-apple-cmake (nothing outside the owned files was changed).

## What exists and why

- `tools/check_apple_game_identity.py` — stdlib-only CLI. Explicit
  `--executable` + `--manifest` (both required), optional
  `--identity-header`, optional `--json`. Never writes, never reads anything
  beyond the named files, never prints executable bytes.
- `tests/test_apple_game_identity.py` — 30 synthetic-fixture cases covering
  the full exit-code contract. No game assets, no `priv/` access.
- No pre-existing validator fulfilled this contract (checked before writing):
  `platform/apple/checks/validate.py` is source/plist validation,
  `apple_platform.m` `verify_pe` is the runtime ObjC check (not build-time,
  not Python), `tools/summarize_boot_report.py` hashes source trees, not an
  executable-vs-manifest identity.

## Conventions it is based on

- Generated header: `platform/apple/cmake/game_identity.h.in` defines
  `D2R_GAME_PE_SHA256 "<64 lowercase hex>"`, produced by
  `file(SHA256 ...)` in `TranslatedGame.cmake` and consumed by
  `app_main.c` → `apple_platform.m` (runtime `verify_pe`).
- Manifest facts: same shape as the build report / supplement-manifest
  conventions in `tools/recomp/build_game.py` — provenance `path` +
  `sha256` rows, 64-lowercase-hex requirement, integer `image_base` /
  `machine` identity fields (`image identity mismatch` precedent), strict
  schema_version and duplicate-JSON-key rejection.

## Contract

```
python3 tools/check_apple_game_identity.py \
    --executable <private PE image> \
    --manifest <identity manifest JSON> \
    [--identity-header <generated game_identity.h>] [--json]
```

Manifest (schema_version 1):

```json
{
  "schema_version": 1,
  "image": {
    "path": "informational only — never validated, never used for identity",
    "sha256": "64 lowercase hex (required)",
    "size_bytes": 3590120,
    "image_base": 4194304,
    "machine": 332
  }
}
```

Identity is content-addressed: only the bytes decide. A file named
`Game.exe` proves nothing; this is asserted by tests in both directions.

Exit codes / failure classes:

| code | class        | meaning |
|------|--------------|---------|
| 0    | ok           | executable matches the recorded identity; header when given matches the manifest |
| 1    | operational  | usage, unreadable/not-JSON/duplicate-key/schema-invalid manifest, ambiguous header (2+ defines) |
| 2    | missing      | executable or header absent / not a regular file; header without a usable `D2R_GAME_PE_SHA256` define (incl. unconfigured `@...@` template) |
| 3    | mismatched   | actual sha256, size, or recorded PE header facts (`image_base`/`machine`) differ from the manifest record |
| 4    | stale        | header define != manifest sha256 (generated identity from a different image generation) |

Several classes at once: every finding is reported; exit code takes the
precedence STALE > MISMATCHED > MISSING.

## Verification (all commands run and outputs pasted from this worktree)

Synthetic suite:

```
$ PYTHONDONTWRITEBYTECODE=1 python3 tests/test_apple_game_identity.py
...
Ran 30 tests in 1.316s

OK
```

Real read-only spot-check (manifest authored under gitignored
`build/w23-apple-identity/`; the recorded hash is the independently
published RE-A fact `build/rea/original-game-identity-check.json` for 1.14b;
outputs at `build/w23-apple-identity/real-203727/`):

```
$ python3 tools/check_apple_game_identity.py \
    --executable priv/game/1.14b/PC/Game.exe \
    --manifest "$B/game-114b-identity.json" \
    --identity-header "$B/game_identity_114b.h"
apple game identity: OK (priv/game/1.14b/PC/Game.exe matches the recorded identity, identity header matches)
exit=0

$ python3 tools/check_apple_game_identity.py \
    --executable priv/game/1.14d/Game.exe \
    --manifest "$B/game-114b-identity.json"
apple game identity: mismatched: sha256 mismatch: executable 631066c1... != recorded 0680e266...
apple game identity: mismatched: size mismatch: executable 3618792 != recorded 3590120
apple game identity: FAIL (mismatched)
exit=3
```

The 1.14d image has exactly the same filename as the 1.14b image and is
rejected purely on bytes — the no-filename-inference rule on real data.
A header generated from the 1.14d image against the 1.14b manifest yields
`exit=4` (`stale identity: header define 631066c1... != manifest sha256
0680e266...`).

Repo health (unchanged by this task, verified after the additions):

```
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
$ python3 -c "compile(open('tools/check_apple_game_identity.py').read(),'x','exec'); compile(open('tests/test_apple_game_identity.py').read(),'x','exec')"
$ nice -n 10 make poc          # PASS: recompiled x86 matched expectation
$ nice -n 10 make -j3 test     # Ran 24 tests in 56.796s — OK
$ nice -n 10 make -j3 runtime  # ... PASS runtime/winshim (all modules PASS)
```

Note: `tools/check_test_registration.py --candidate
tests/test_apple_game_identity.py` currently reports UNREGISTERED (expected
until the Makefile lane below lands; the checker's own suite is
fixture-based and unaffected).

## CMake integration proposal → w22-apple-cmake (exact, no edits made)

Landed-path note (2026-10-07, privatebuild doc-reference fix): the proposal
below is preserved verbatim. Its template path
`platform/apple/cmake/game_identity.json.in` was never created; the realized
manifest template landed at `platform/apple/game_identity.json.in` (wave-24
roster, w24-apple-identity-wire) and is configured in
`platform/apple/CMakeLists.txt`, not from the `cmake/` subdirectory sketched
here. Treat this section as the historical proposal; the landed wave-24
files are authoritative for actual wiring.

1. New template `platform/apple/cmake/game_identity.json.in`:

   ```
   {
       "schema_version": 1,
       "image": {
           "path": "@D2R_GAME_IMAGE@",
           "sha256": "@D2R_GAME_PE_SHA256@",
           "size_bytes": @D2R_GAME_PE_SIZE@
       }
   }
   ```

2. In `d2r_add_translated_game()` (`platform/apple/cmake/TranslatedGame.cmake`),
   directly after the existing `configure_file(... game_identity.h ...)`:

   ```cmake
   file(SIZE "${D2R_GAME_IMAGE}" D2R_GAME_PE_SIZE)
   configure_file("${D2R_APPLE_DIR}/cmake/game_identity.json.in"
       "${CMAKE_CURRENT_BINARY_DIR}/game_identity.json" @ONLY)
   find_package(Python3 COMPONENTS Interpreter REQUIRED)
   add_custom_target(d2r-apple-identity-check
       COMMAND "${Python3_EXECUTABLE}"
           "${D2R_ROOT}/tools/check_apple_game_identity.py"
           --executable "${D2R_GAME_IMAGE}"
           --manifest "${CMAKE_CURRENT_BINARY_DIR}/game_identity.json"
           --identity-header "${CMAKE_CURRENT_BINARY_DIR}/game_identity.h"
       DEPENDS "${D2R_GAME_IMAGE}"
           "${CMAKE_CURRENT_BINARY_DIR}/game_identity.json"
       COMMENT "Verifying the game image matches its recorded identity"
       VERBATIM)
   add_dependencies(game114b d2r-apple-identity-check)
   ```

   Why this shape: `file(SHA256)` runs only at configure time, so an image
   swapped afterwards would silently build with a stale identity header;
   the custom target re-runs at build time whenever the image (or the
   configure-time manifest) is newer than the last check, and fails the
   build with exit 3/4 before the stale identity can be linked into the
   app. It lives entirely inside `d2r_add_translated_game()`, so
   `D2R_APPLE_GAME=OFF` synthetic configs are untouched, and it works
   unchanged for both `D2R_GAME_SOURCE_DIR` and `D2R_GAME_ARCHIVE` modes
   (`D2R_GAME_IMAGE` is already mandatory there). No new dependency, no
   install, no output files written by the validator.

3. Explicitly out of scope of this proposal: the launch gate in
   `platform/apple/CMakeLists.txt` (`D2R_APPLE_GAME` fatal on Apple shells)
   stays exactly as it is. This validator is a build-time gate only and
   makes no statement about launch readiness.

## Makefile lane proposal → w21-aggregate (owner of Makefile/check_all)

```make
.PHONY: test-apple-identity
test-apple-identity:
	PYTHONDONTWRITEBYTECODE=1 $(PYTHON) tests/test_apple_game_identity.py
```

Once the target exists, `check_test_registration.py` classifies the suite
REGISTERED automatically (it reads make rules); `check_all.sh` discovers it
via its existing `test-*` scan.

## Limitations (read before citing this as evidence)

- Hash identity is not authenticity: matching the recorded sha256 proves
  byte-identity with the previously recorded image, not retail provenance.
- The tool does not whitelist versions and accepts whatever its manifest
  records; using a 1.14d image with a 1.14d manifest would pass by design.
  The 1.14d image above is only a negative fixture against the 1.14b
  identity the Apple flow records.
- PE parsing is bounded to fixed DOS/NT header offsets (`Machine`,
  `Magic`, `ImageBase`); it is not a general PE validator, and header facts
  are checked only when the manifest records them.
- Nothing is wired into CMake/CI yet (proposals pending with their owners);
  the launch gate remains closed and no Apple launch, guest resume, or
  multiplayer capability is claimed or implied.
