# Initial/incomplete D2S inspection

`d2r_d2s_initial_inspect` in `runtime/src/d2s_initial.c` is a read-only,
allocation-free version-96 base-header inspector. Its successful return means
that magic, version, declared length and checksum agree. It NEVER establishes
full-save validity, reloadability, inventory/quest completeness or game acceptance.
The existing parser and its 765-byte minimum are unchanged.

## Why a separate module

The existing public `d2r_d2s_verify` rejects lengths below 765 with `ERR_ARG`.
The internal `parse_header` is private and reads quest/waypoint/NPC records;
there is no existing public base-header inspection API to reuse. The new module
reuses `d2r_d2s_checksum` and existing errors/constants from `d2r/d2s.h` rather
than implementing a second production checksum. Link it with `d2s.c`.

The observed 335-byte files end at offset `0x14F`, exactly where the full-save
quest section starts. Within that base header, the existing parser documents
and reads version at `0x04`, size at `0x08`, checksum at `0x0C`, name at `0x14`
(16 bytes), status at `0x24`, class at `0x28`, and level at `0x2B`. Three private
creation artifacts agree with those offsets and with the recorded creation
identity. No decompiled code or game data is included in this package.

## Contract and classification

The caller supplies a complete immutable buffer and a separate output struct;
input/output overlap is unsupported. The function performs no file IO or writes
to the input. NULL arguments return `ERR_ARG`; a non-NULL buffer shorter than
335 returns `ERR_TRUNCATED`. Magic, version, size and checksum failures return
the corresponding existing error. Any non-NULL output is zeroed on failure,
including its `INITIAL_NONE` state; failed inspection exposes no metadata.

Successful results include version, declared size, verified stored checksum,
16 copied name bytes plus an appended NUL, raw class/level/status, state, and
`truncated` (length below the full 765-byte header minimum):

- Exactly 335 bytes: `D2R_D2S_INITIAL_INCOMPLETE`, `truncated=1`.
- 336 through 764: `D2R_D2S_INITIAL_TRUNCATED_HEADER`, `truncated=1`.
- 765 or more: `D2R_D2S_INITIAL_BODY_UNCHECKED`, `truncated=0`.

These are length classifications after envelope verification, not parser modes.
An independently checksummed cut-down file can look like an initial save; size
and checksum cannot prove its origin. The intermediate-length classification is
conservative, not evidence that the game produces those lengths. Likewise,
`truncated=0` says only that 765 bytes exist, not that their sections are valid.
Use the full parser separately. Tests prove an envelope-valid 765-byte fixture
can pass inspection and still fail strict parsing for missing section tags.

Class, level, status and name bytes are observations, not semantic validation.
No undocumented status-bit meaning is inferred. There is no name encoding or
allowed-character policy, and no class/level range check. Consumers must not equate `D2R_D2S_OK` with a usable character. No inventory, quests, stats, skills, body or serialization
API is provided here.

## Bounded private observations (2026-10-07)

Read-only original artifacts:

- `build/w12-boot/frozen/build/create-world/sandbox/entry/Diablo II/Save/FleetHero.d2s`
  SHA-256 `05ec5c5e136703bfe39490134228184fa551ba49758da0e66f21fc531ce4a00e`;
  checksum `0xe952c478`.
- `build/w12-boot/candidate/build/create-world/sandbox/entry/Diablo II/Save/FleetHero.d2s`
  SHA-256 `39398cfcd2c36fc8b03343bf113cc6c7bdb5e8b281a66da7e8dd7c312be2fd34`;
  checksum `0x0952c46a`.
- `build/w17-world/candidate/build/create-world/sandbox/entry/Diablo II/Save/FleetHero.d2s`
  SHA-256 `6b9200ba9627c58ec965c2253f7cd9c556adac6bc04b9bf3e068e22c2a159a5c`;
  checksum `0x8952c571`.

All three: actual/declared length 335, version 96, name FleetHero, class 4,
level 1, status `0x21`. The C inspector verified each private frozen copy; an
independent Python arithmetic implementation recomputed each checksum. The
originals were reread and compared after verification and were unchanged.
These are creation-run artifacts, not imported user saves. Historical boot
context: [w12 boot](../fleet/status/w12-boot.md),
[w17 world](../fleet/status/w17-world.md). Existing strict parser scope remains
in [D2S.md](D2S.md); its historical "335-byte unsupported" statement continues
to apply to full parsing, while this separate API only inspects the header.

## Verification

Frozen run: `build/w24-initial-save/run-zuw3jddl/`. `inputs.json` pins the
unchanged core source, core test and header; `published.json` pins the three
promoted owned files. `observations.json` binds original private paths/hashes.
Private bytes, private observation probe, executables and logs remain ignored.

Actual command from the worktree root:

```sh
python3 build/w24-initial-save/run-zuw3jddl/verify.py
```

The runner creates a unique child output directory, invokes one nice10 compiler
at a time, and tests GCC and Clang at C11/O1/Wall/Wextra/Werror, both plain and
ASan+UBSan (`detect_leaks=1`, halt on errors). Each combination produced:

```text
d2s_initial_test: 5897 checks, 0 failures
d2s_test: 199 checks, 0 failures
```

All four private C observation runs reported each file as `initial/incomplete`
and `full_parse=1` (`D2R_D2S_ERR_ARG`). No compiler or sanitizer diagnostics.
The final checks reported:

```text
PASS frozen core inputs unchanged; three original saves unchanged
```

Synthetic tests use only authored bytes and an independent widened-arithmetic
checksum. The known checksum for the authored 335-byte fixture is `0xd5e5396a`.
They cover every short length 0..334 with exact allocations, every envelope
length 335..800, raw/nonterminated/embedded-NUL names, raw out-of-range values,
NULL arguments, output clearing, length/magic/version/checksum errors, each
single-byte high-bit corruption, a >32-bit length rejection where supported,
input preservation, and rejection by the existing full parser. The existing
199-check suite is also run unmodified.

Portable synthetic-only reproduction (new output directory each time):

```sh
mkdir -p build/w24-initial-save
r=$(mktemp -d build/w24-initial-save/recheck-XXXXXX)
mkdir -p "$r/include/d2r"
cp runtime/include/d2r/d2s.h runtime/include/d2r/d2s_initial.h "$r/include/d2r/"
cp runtime/src/d2s.c runtime/src/d2s_initial.c runtime/src/d2s_test.c "$r/"
cp tests/astra_wave24/d2s_initial_test.c "$r/"
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror \
    -fsanitize=address,undefined -fno-omit-frame-pointer -I "$r/include" \
    "$r/d2s.c" "$r/d2s_initial.c" "$r/d2s_initial_test.c" -o "$r/initial-$cc" || exit
  ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$r/initial-$cc" || exit
done
python3 tools/repo_guard.py tree
```

No shared aggregate targets were run during concurrent ownership. Root/build
owner retains `make poc test runtime` acceptance and registration decisions.
This work adds no world-frame, Apple launch, multiplayer, guest-resume or
full-save reload proof. The supplied latest context remains actual boot/menu/
hero/initial-save creation, 15/46 reviewed targets at last check, and active
unit-creation recovery; this inspection work does not update that count.
