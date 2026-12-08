# Save creation evidence — boot-created initial saves (w15-save-fixture)

What was independently verified, how, and what is **not** claimed. This file
pins byte-level facts; the verifier itself is
`tests/astra_wave15/save_header_test.py` (Python stdlib only, no game bytes).

## Scope (deliberately narrow)

- Verifies the **header/checksum layer** of boot-created initial `.d2s`
  saves: 335-byte version-96 files that end where the quest block would
  start (`0x14F`); no quest/waypoint/NPC/body sections are present.
- Independent of `runtime/src/d2s.c` on purpose: `d2r_d2s_verify()` requires
  a full 765-byte header and returns `ERR_ARG` ("bad argument") for any
  335-byte file, so the C oracle **cannot** attempt initial saves. Measured
  on the frozen snapshot below, not assumed.
- **Not** claimed: full save parsing, save load/reload acceptance, gameplay,
  determinism. Those need executed boot evidence (world owner's lane).

## Boot-created initial saves (read-only inputs, ignored `build/`)

Two actual creation artifacts from the w12-boot single-player-create runs
(`metadata/boot/single-player-create.txt`), both still present:

| Run       | File (under `build/w12-boot/`)                                    | SHA256                                                            | Stored=computed checksum | Created/saved (UTC)    |
|-----------|-------------------------------------------------------------------|-------------------------------------------------------------------|--------------------------|------------------------|
| frozen    | `frozen/build/create-world/sandbox/entry/Diablo II/Save/FleetHero.d2s` | `05ec5c5e136703bfe39490134228184fa551ba49758da0e66f21fc531ce4a00e` | `0xe952c478`             | 2026-10-07T16:50:07Z   |
| candidate | `candidate/build/create-world/sandbox/entry/Diablo II/Save/FleetHero.d2s` | `39398cfcd2c36fc8b03343bf113cc6c7bdb5e8b281a66da7e8dd7c312be2fd34` | `0x0952c46a`             | 2026-10-07T16:54:19Z   |

Common header facts (both files): magic `0xAA55AA55`, version 96, declared
size 335 == actual 335, name `FleetHero`, status `0x21` (expansion bit set),
class 4 (Barbarian), level 1, active weapon 0, and the same timestamp stored
twice at `0x2C` (undocumented duplicate) and `0x30` (documented save time).
The `frozen` checksum equals the value recorded in
`build/w12-boot/save-evidence.json` and `docs/reversing/BOOT_PROGRESS.md`
(`0xe952c478`) — the test pins this by SHA256.

Repeat-run drift: the two files differ **only** at offsets
`0x0C, 0x0F` (checksum field) and `0x2C, 0x2D, 0x30, 0x31` (timestamp fields)
— everything else byte-identical across two independent game runs.

## Checksum algorithm and cross-check

`sum = rotl32(sum, 1) + byte`, bytes `0x0C..0x0F` read as zero, stored
little-endian at `0x0C` (docs/reversing/D2S.md). The Python test implements
it twice (rotate form + 64-bit-shift/fold form) and pins the same
known-answer vector as `runtime/src/d2s_test.c`
(`f0fd0a1724313e4b5865727f8c99a6b3c0cddae7` → `0x0bcf72cf`).

C cross-check on a frozen snapshot (single `nice -n 10` gcc compile,
`-std=c11 -Wall -Wextra -Werror -O1`, harness + `d2s.c` under ignored
`build/w15-save-fixture/`; snapshot SHA256:
`d2s.c` = `67a2a35ec0c38af2f550a562228cf148e43b5f2d6713bc8f39b54d9d6d84e560`,
`d2s.h` = `c4386bf03b9d621c0f90d9a6f975729a22490353a8fe7b1e215184d3a79d3a29`,
both byte-identical to the tracked-at-time-of-snapshot worktree files):

```text
build/w12-boot/frozen/.../FleetHero.d2s   len=335 checksum=e952c478 verify=1 (bad argument)
build/w12-boot/candidate/.../FleetHero.d2s len=335 checksum=0952c46a verify=1 (bad argument)
build/w15-save-fixture/xcheck-r1/synthetic.d2s len=335 checksum=0785e72d verify=1 (bad argument)
```

C and Python checksums agree on all three files, and `verify=1` (`ERR_ARG`)
demonstrates the 765-byte floor that motivates this independent verifier.

## Verification (2026-10-07)

```sh
$ python3 tests/astra_wave15/save_header_test.py
...
Ran 16 tests in 0.201s
OK
```

16 checks, 0 failures: known-answer + dual formulation; checksum-field
ignored (4×256 mutations); rotate wraparound; synthetic 335-byte fixtures
(seeded pseudorandom fillers, all 7 classes, 15/16-char names) build and
verify; **every one of 335×8 = 2680 single-bit flips is detected**;
checksum-field repair restores the exact original bytes and is idempotent;
body-damage repair converges to a self-consistent file; size/magic/version/
truncation/extension mismatches all detected; existing FleetHero saves (if
present) verify read-only with the pinned frozen SHA256→checksum pair; two
repeat runs differ only inside the volatile offset set
(`0x0C..0x0F`, `0x2C..0x33`).

Standalone CLI on real files (read-only, JSON verdict, exit code 0/1):

```sh
$ python3 tests/astra_wave15/save_header_test.py \
    "build/w12-boot/frozen/build/create-world/sandbox/entry/Diablo II/Save/FleetHero.d2s"
{ "ok": true, ..., "stored_checksum": 3914515576, "computed_checksum": 3914515576,
  "name": "FleetHero", "class": 4, "level": 1, ... "sha256": "05ec5c5e..." }
# exit 0

# negative control (one flipped bit at 0x40, private copy under build/):
$ python3 tests/astra_wave15/save_header_test.py build/w15-save-fixture/xcheck-r1/corrupted.d2s
{ "ok": false, "problems": ["stored checksum 0xe952c478 != computed 0xe9530478"], ... }
# exit 1
```

`python3 tools/repo_guard.py tree` → `clean — no Blizzard binaries/assets
tracked (0 violations)`. No game bytes, no FleetHero bytes in tracked files;
all fixtures are synthetic, and real saves are only ever opened for reading
(the test re-hashes them before/after to enforce this).

## Honest limits

- Header/checksum only; the 335-byte files have no body to parse, and no
  claim is made about the game reloading them.
- The `0x2C` duplicate timestamp and other uninterpreted header bytes are
  reproduced from observation of these two files; other native writers may
  differ (the verifier does not depend on those bytes).
- No Apple/device, determinism, network, or gameplay claim. No user saves
  touched.
