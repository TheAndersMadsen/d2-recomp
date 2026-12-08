# w95-cdkey — the CD-key file codec and installer (report, 2026-12-08)

Lane of wave 95 (`docs/fleet/FLEET_WAVE95.md`), brief
`build/bnet/briefs/w95-cdkey.md`. Offline throughout; no network; no git
writes; no file outside the lane's ownership; synthetic keys only.

Note on the build directory: the brief names `build/bnet/cdkey/`, the launch
message `build/bnet/w95-cdkey/`. Everything of this lane is under
`build/bnet/w95-cdkey/`.

## FILES

Created (all new; nothing tracked was modified by this lane):

- `tools/bnet/cdkey.py` — the codec in Python and the installer (`install`,
  `show`, `verify`, `enable-direct`).
- `tools/bnet/verify_cdkey_x86.py` — the retail x86 under Unicorn beside
  the Python.
- `tools/bnet/verify_cdkey_lifted.py` — the recompiled game, booted offline,
  beside the Python.
- `tools/bnet/README.md`.
- `tests/w95/cdkey_test.py` — 28 tests (27 without the oracle).
- `docs/reversing/CDKEY_FILES.md` — the format with addresses and how each
  fact was established.
- `docs/fleet/status/w95-cdkey.md`, `docs/fleet/outbox/w95-cdkey.md` (this).
- `build/bnet/w95-cdkey/**` (untracked, 193 MB): `venv/` (Unicorn 2.1.4,
  installed here because no `build/venv` exists on this tree), `gh/`
  (listings and decompiles), `lifted/` (probe build and the probes' logs;
  the staged sandboxes were deleted after the runs), `evidence/` (logs,
  reports, path logs, three screenshots), `make.log`, `repo_guard.log`.

This lane modified no tracked file; `git status` lists only the eight new
files above. `tools/bnet/` and `tests/w95/` are shared with root's and the
w95-bncs lane's files (`run_bnet.py`, `retail_time_test.c`,
`network_policy_test.c`), which are committed and untouched. Other lanes
committed while this one ran — among them `tools/recomp/run_boot.py` (a
`Temp` folder and preserved file times, 21:12) — and the lifted proof was
re-run after that change.

## WHAT WAS PROVEN

"**x86**" = the retail bytes executed under Unicorn
(`build/bnet/w95-cdkey/venv/bin/python tools/bnet/verify_cdkey_x86.py --count 8`;
22 checks, 0 failed; `evidence/x86_verify.log`). "**lifted**" = the
recompiled game (`python3 tools/bnet/verify_cdkey_lifted.py`; 21 checks,
0 failed; `evidence/lifted_verify.log`).

1. **The codec.** `cdkey.py` equals the game's own code, byte for byte.
   - x86 `encode/`: the encoder `0x523060`'s output equals `cdkey.encode`
     on 26 payloads — 16- and 26-character keys and strings of 63…1088
     characters, which reach blocks 0, 8 and 16.
   - x86 `decode/`: the validator `0x5232b0` returns 1 and the original
     string for exactly the 20 payloads that carry a NUL within 128 bytes,
     0 for the other 6.
   - x86 `state/`: after `0x522c30` the three IDEA schedules (`0x882878`)
     and the three hash contexts (`0x882760`) equal the Python ones, in
     both modes; x86 `table/`: the 20 bytes of `0x522bc0` are equal.
   - lifted: `0x522bc0`, `0x522e10`, `0x523060` agree on 16-, 26- and
     65-character payloads, so the lifted CRT generator is the MSVC one.
2. **`0x523060` is the inverse of `0x522e10`**, and the file is its output
   verbatim: `k` blocks of 64 bytes, then the 8-byte trailer. x86
   `roundtrip/`: the x86 encoder's output decodes under the x86 validator
   and under `cdkey.decode`.
3. **The file layout** (listing `0x522e10` at `0x522eb0`–`0x522fb7`): the
   blocks come first and the 8 bytes last. The brief had them reversed.
4. **Acceptance rules of `0x5232b0`** (x86 `rejects/`, `edges/`,
   `size/`, `time/`): sizes not 8 + 64k, truncation, a changed trailer
   word, trailer byte 4 ≠ 0, zero length, a flipped ciphertext byte and an
   empty file are refused; a 1096-byte file (17 blocks) is accepted whole,
   so there is no 0x400 cap; a payload of one NUL byte is **accepted**; a
   second `time()` value changes nothing.
5. **The fatal codes** (x86 `fatal/`): `0x522e10` 0x91 and 0x92, `0x522c30`
   0x4e, `0x523060` 0x105, 0x106, 0x108, `0x523020` 0xf2, the loader
   0x213. `0x523020(len)` is a function: round up to 64, add 8 (x86
   `size/`).
6. **The hash is not SHA-1 and the IDEA schedule is not the textbook one.**
   `0x523af0` loads little-endian, uses the unrotated schedule and
   "rotates" with `SAR`; `0x524360` has its own recurrence. Both were
   found by execution: `hashlib` and the textbook schedule do not reproduce
   the x86 (listing of `0x523af0`, `gh/dis_0x00523af0.txt`).
7. **The alphabet is 24 characters, `246789BCDEFGHJKMNPRTVWXZ`** — read
   from the table at `0x6df238` (x86 `alphabet/`). The community list in
   the brief has a letter Y too many. The 16-character check (`0x51ddd0`)
   is transcribed: 8 synthetic keys pass it and fail once a character is
   changed (x86 `keys/`).
8. **The game's loader reads the files only with its own `DIRECT` setting**
   (lifted, two boots with the three files in `C:\Diablo II\`):
   - control, no `D2.ini`: Storm open mode `0x779058` = 0, archive list
     `0x7ed807c0`; `0x5234d0` returns 0, 0, 0 and the path log holds no
     request for any key file (`evidence/lifted_control.paths.txt`).
   - `D2.ini` = `[FILEIO]` / `DIRECT=1`: mode 1; the same call returns the
     three buffers, each decoding to the planted string:
     `.\font\font.gid` → `C:\Diablo II\font\font.gid`
     (`evidence/lifted_direct.paths.txt`).
   The setting is the game's: table entry 47 at `0x705091` maps `+0x204` of
   the init structure to `[FILEIO] DIRECT`; `0x405450` → `0x405c30` →
   `0x406870` → `0x415f70` copies it to `0x779058`; `0x418b50` builds the
   search scope from it (listings).
9. **Pressing BATTLE.NET does not change that** (lifted, third boot): the
   button was hit (`evidence/click-01-after-342.png`: "Unable to connect to
   Battle.net"); mode 0 and the list unchanged afterwards. In each of the
   three logon functions that close an archive (`0x51e6d0`, `0x51ed00`,
   `0x51fab0`) the handle is one the same function opened for a downloaded
   file (decompiles).
10. **Slot 1 (`font\font.clh`) is a plain string, not a key.** `0x521dc0`
    copies it after the exe-information string into SID_AUTH_CHECK
    (listing `0x521f10`–`0x521f3b`). Without it `0x4135d0` copies nothing,
    records Storm error 0x57 and returns 0 (x86 `slot1/`), and
    `0x413750(0)` likewise returns 0: no fault. The retail `Installer.exe`
    carries `{EnterGameOwnerName}`, `{EnterGameCDKey%dFromCase}`,
    `cdkey16`, `cdkey26`, `cdkey1encode`, `cdkey2encode` (`strings` on the
    player's pack).
11. **The installer** (`tests/w95/cdkey_test.py`): writes exactly
    `font/font.gid` and `data/global/chars/am/cof/amblxbow.cof`, 72 bytes
    each, mode 0600 also over an existing file; `--owner` adds `font/font.clh`; refuses a
    folder without `Game.exe` or an MPQ; never prints a key; `show` masks;
    `verify` exits 0 / 1 / 2; `enable-direct` writes `D2.ini` once and
    never rewrites an existing one.
12. **With `DIRECT=1` Storm probes the disk before the archives** for every
    file: the boot's path log grows from 396 to 1763 lines (50 → 732
    `GetFileAttributesA`).

## WHAT WAS NOT PROVEN

1. How a retail installation makes the loader see the files. Neither the
   installer nor the two 1.14d patchers carry `D2.ini`, `FILEIO` or
   `DIRECT` as ASCII or UTF-16 strings; the installer tomes are dangling
   symlinks on this tree, so the installed file list could not be read.
2. The archive list at the moment a **successful** logon calls `0x5234d0`.
   Only the offline state was observed.
3. The 26-character key decoder (`0x51df90` → `0x522ae0`): not transcribed;
   synthetic 26-character strings have the right length and alphabet only.
4. What the server does with the owner string, and with a zeroed key
   record.
5. The live build and send of SID_AUTH_CHECK: never executed.
6. That the installer's encoders are this codec: an inference from the
   game reading the format, not shown.
7. The precedence of a loose file over archive content under `DIRECT=1`:
   the disk-first probing is observed, the precedence is from the listing
   only.

## GAPS (for root)

- **The recompiled client cannot read the key files as it is.** With the
  files installed and no `D2.ini`, its own loader returns nothing and by
  the listing it would send a zeroed key record (`0x51dfc0` builds none
  when `strlen(NULL)` returns 0). The game-native fix is
  `<GameData>/D2.ini` containing `[FILEIO]` / `DIRECT=1`
  (`cdkey.py enable-direct`). This is a setting with a visible side effect
  (item 12), so it is root's and the owner's decision, not the lane's.
- **The integration point.** The host calls no game function. It sees to it
  that `<GameData>/font/font.gid`,
  `<GameData>/data/global/chars/am/cof/amblxbow.cof` (and optionally
  `<GameData>/font/font.clh`) exist, written by
  `cdkey.install(game_dir, classic, expansion, owner)` or the command
  `install --game-dir <GameData>` with the keys on stdin, and that
  `<GameData>/D2.ini` carries the setting. The game then runs `0x5234d0`
  itself when the user presses Battle.net (`0x521dc0`). The host must not
  call `0x5234d0` ahead of that: a second call with a slot still set ends
  the process with 0x213 (x86 `fatal/`); `0x5239c0` clears the slots.
- **`tests/w95/cdkey_test.py` is unregistered**
  (`python3 tools/check_test_registration.py --candidate tests/w95/cdkey_test.py`
  → `UNREGISTERED`): the Makefile is not this lane's.
- **No `build/venv` on this tree**, although the context names it as the
  Unicorn location. Unicorn 2.1.4 was installed into
  `build/bnet/w95-cdkey/venv`.
- `tools/check_doc_links.py` reports 8 broken references, all in other
  files (`docs/fleet/status/w95-bncs.md`, `docs/fleet/outbox/w95-bncs.md`,
  `docs/fleet/status/boot-inventory-resume.md`,
  `docs/realm/WINSOCK_GATE_HOOK.md` referenced from
  `runtime/src/winsock_adapters.c` and its header); none in this lane's
  files (`build/bnet/w95-cdkey/doc_links.txt`).

## VERIFICATION

- `make BUILD_DIR=build/bnet/w95-cdkey/make poc test runtime` → exit 0,
  37 × `PASS runtime/` (`build/bnet/w95-cdkey/make.log`). Root's baseline
  (`build/bnet/baseline.log`) has 36; the extra is `runtime/sha256`,
  which arrived with another lane's commit.
- `python3 tools/repo_guard.py` → `clean — no Blizzard binaries/assets
  tracked (0 violations)`. The guard scans tracked files only; its
  `path_violations` / `content_violations` were applied by hand to this
  lane's new files: 0 violations.
- `python3 tests/w95/cdkey_test.py` → 28 tests OK with
  `D2R_CDKEY_VENV=build/bnet/w95-cdkey/venv/bin/python` (27 OK, 1 skipped
  without).
- `verify_cdkey_x86.py --count 8` → 22 checks, 0 failed, image
  `631066c1649c4ea9…`.
- `verify_cdkey_lifted.py --skip-build` → 21 checks, 0 failed, 61 s, probe
  `--winsock offline`, re-run after the other lane's `run_boot.py` change.
- Disk: `/srv/dev` at 61 %, `build/` 13 G, of which this lane 193 MB after
  the runs. Each staged sandbox (`run_boot`'s `--install-data`) costs
  1.9 G on this filesystem — it has no reflinks, so `cp --reflink=auto`
  copies in full; four of them had taken this lane to 7.8 G before they
  were deleted.

## NEXT

1. Decide on `<GameData>/D2.ini` with `[FILEIO]` / `DIRECT=1` for the host
   (gap 1). If yes: have the host's key-install step write it
   (`cdkey.enable_direct`) and tell the owner about the disk-first side
   effect.
2. Wire the key install into the host's UI: `cdkey.install(<GameData>,
   classic, expansion, owner=None)`; the owner string is optional and the
   owner's choice.
3. Register the test. In the `test:` target of `Makefile`, after the
   `tools/fleet/test_game_control_addrs.py` line:
   `$(PYTHON) tests/w95/cdkey_test.py || failed=1; \`
4. For the live lane: stage the key files and the `D2.ini` into the probe's
   sandbox through a `--state-dir` whose `files/Diablo II/` holds them
   (`verify_cdkey_lifted.py`, `stage()`), then watch `0x5234d0` at the
   SID_AUTH_CHECK build: the pointers at `0x882744` / `0x88274c` /
   `0x882750` must be non-zero.
5. If a retail game folder is available to the owner: look for a `D2.ini`
   there, to settle how retail meets the condition.
6. Optional: transcribe `0x522ae0` so synthetic 26-character keys can be
   structurally valid too.
