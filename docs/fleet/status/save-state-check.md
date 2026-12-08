# Save state preservation check — 2026-10-11

STATUS: done, bounded synthetic regression coverage. Production code unchanged.

The existing `runtime/src/d2s_test.c` checks patterned quest/waypoint roundtrip,
and `tests/glm_wave2/save_variant_matrix_test.c` checks a difficulty byte.
Neither independently pins individual waypoint edits across all difficulties
or whole-file isolation of act/travel edits. The new
`tests/astra_waypoint_state/save_state_test.c` addresses that gap with an
independently authored minimal full-save fixture and independently edited byte
expectations. `tests/astra_waypoint_state/README.md` contains the exact command.

Verified GCC and Clang with `-std=c11 -Wall -Wextra -Werror -O1 -g
-fsanitize=address,undefined -fno-omit-frame-pointer`, linking only
`runtime/src/d2s.c`; ASan leak detection and UBSan halt-on-error enabled.
Both compiler runs exited 0 with:

```
save_state_test: 262 cases, 3930 checks, 0 failures (synthetic only)
```

`python3 tools/repo_guard.py tree` exited 0:

```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Shared aggregate `make poc test runtime` is left to root per assigned ownership;
this lane used only unique `build/save-state-check/run-*` outputs. No git actions,
original-save writes, guest boots, Makefile edits or runtime source changes.

Acceptance offsets sent to waypoint_resume:

- Difficulty at `0xA8+d`: bits 0–2 = zero-based act; bit 7 active. Normal Act I
  is `80 00 00`; Normal Act II commonly becomes `81 00 00`.
- Quest block `0x159+96*d`: travel shorts at +14/+30/+46/+56. These tests use
  two-byte sentinels to prove preservation, not assert required gameplay bits.
- Waypoint block `0x281+24*d`: first two bytes `02 01`; actual five-byte mask
  starts **`0x283+24*d`**. Bits 0–38 span the five acts; bit 0 is Rogue Camp.
  The remaining 17 bytes, unused bit 39 and trailer `0x2C9` must survive.
- No tile x/y field. Preserve unrelated bytes and repair checksum after edits.

Limit: this proves library parse/edit/write/reparse isolation, not the lifted
save writer, waypoint UI, act travel, game-valid edited saves or retail parity.
All retained save fixtures described in SAVE_POSITION_ENCODING are generated
by this runtime; a retail-written save remains an independent follow-up.

NEXT: pair waypoint/act-travel guest evidence with the corresponding mask/act
bytes before and after save/reload. Confirm gameplay quest flags from executed
travel rather than inferring them from synthetic sentinels.
