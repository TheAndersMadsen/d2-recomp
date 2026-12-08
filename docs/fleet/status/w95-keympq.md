# w95-keympq — retail MPQ CD-key storage and installer (report, 2026-12-08)

Lane of wave 95 (`docs/fleet/FLEET_WAVE95.md`), brief
`build/bnet/briefs/w95-keympq.md`. Offline throughout; no network; no git
writes; no file outside the lane's ownership; synthetic keys only.

## FILES

Created:
- `tools/mpq_write.py` — clean-room MPQ v1 writer (`add_files`, `strip`,
  `create_archive`, `check_with_reader`, `info`), keeping `tools/mpq.py`
  untouched.
- `tests/w95/mpq_write_reader.c` — small native C reader harness linking
  `runtime/src/mpq.c` + `runtime/src/sha256.c` to verify written archives.
- `tests/w95/mpq_write_test.py` — 8 unit tests (synthetic archives only:
  round-trip in `sectored` and `raw` encodings at header offsets `0` and
  `0x200`, table-order preservation, hash collisions & `DELETED` slot reuse,
  exact byte-identical `strip`, tampered-archive refusal, CLI symlink
  refusal, and native C reader verification against `runtime/src/mpq.c`).
- `docs/fleet/status/w95-keympq.md`, `docs/fleet/outbox/w95-keympq.md` (this).

Updated:
- `tools/bnet/cdkey.py` — retail archive-based `install` (writes into real
  copies of `d2sfx.mpq` and `d2char.mpq`, replacing symlinks without
  modifying targets, writes `cdkey.receipt.json` with no key material,
  refuses double-install and non-game folders, never prints keys),
  `uninstall` (strips added files and verifies restored SHA-256 equals the
  receipt's original before replacing), `show` and `verify` (read from
  archives and loose files), plus `--loose-direct` non-retail fallback.
- `tools/bnet/verify_cdkey_lifted.py` — adapted default `archive` mode that
  stages a sandbox with `cdkey.install()`, NO loose key files and NO
  `D2.ini`, proves lifted `0x5234d0` loads all three keys with Storm open
  mode `0`, proves `cdkey.uninstall_archives()` restores exact original
  SHA-256, and deletes the ~1.9 GB sandbox automatically.
- `tests/w95/cdkey_test.py` — updated to test retail archive install,
  symlink replacement, receipt hygiene, double-install refusal, tampered
  uninstall refusal, `show`/`verify`/`uninstall`, and `--loose-direct`
  fallback (30 tests, 29 without Unicorn oracle).
- `tools/bnet/README.md`, `docs/reversing/CDKEY_FILES.md` — documented
  retail archive storage, lifted proof, and updated commands.

Build/evidence (untracked, under `build/bnet/w95-keympq/`):
- `build/bnet/w95-keympq/evidence/real_archives.log` — `mpq_write.py` +
  `tools/mpq.py` + native C `runtime/src/mpq.c` + exact `strip` SHA-256
  restoration on copies of real `d2sfx.mpq` and `d2char.mpq`.
- `build/bnet/w95-keympq/evidence/lifted_archive.log` and
  `lifted_archive.json` — lifted 1.14d archive-only proof (18/18 PASS, 0
  failed; 1.9 GB sandbox deleted afterward).

## WHAT WAS PROVEN

1. **MPQ v1 writer & exact inverse (`tools/mpq_write.py`):**
   - Appends new blocks at the old first-table offset, rewrites the encrypted
     hash and block tables after them in their original order, updates header
     fields, and leaves every pre-existing block byte-identical at its
     original offset.
   - `strip` is the exact byte-identical inverse, verified by SHA-256 before
     writing.
   - Tested on real `d2sfx.mpq` (48,928,963 → 48,929,147 → 48,928,963 bytes)
     and `d2char.mpq` (263,369,609 → 263,369,705 → 263,369,609 bytes) copies
     in `evidence/real_archives.log`: both `tools/mpq.py` AND native C
     `runtime/src/mpq.c` read all added files (`sectored` `0x80030200` and
     `raw` `0x80030000`) and pre-existing `(listfile)` with identical
     SHA-256; `strip` restored both archives to the exact pristine SHA-256.
2. **Recompiled 1.14d game reads all three keys from the archives with NO
   loose files and NO `D2.ini` (`evidence/lifted_archive.log`):**
   - 18/18 checks PASS, 0 failed (43.0 s, `--winsock offline`).
   - Sandbox had zero loose key files and no `D2.ini`; `d2sfx.mpq` and
     `d2char.mpq` were real copies (not symlinks).
   - Storm open mode `0x779058` remained `0` (`archive_list = 0x7ed807c0`).
   - Lifted `0x5234d0` returned all three buffers and each decoded to the
     planted synthetic string:
     - classic key from `d2sfx.mpq` (`data\global\sfx\cursor\wavindx.wav`) → `0x7e3902a0`
     - expansion key from `d2char.mpq` (`data\global\chars\am\cof\amblxbow.cof`) → `0x7e390350`
     - owner string from `d2sfx.mpq` (`data\global\sfx\cursor\curindx.wav`) → `0x7e3902f8`
   - Lifted `0x5239c0` freed the slots; lifted codec (`0x522bc0`, `0x522e10`,
     `0x523060`) matched `cdkey.py`; `cdkey.uninstall_archives()` restored
     both archives to their exact original SHA-256.
3. **Unit tests & repo hygiene:**
   - `python3 -m unittest -v tests/w95/mpq_write_test.py tests/w95/cdkey_test.py`: 38 tests run, 37 OK, 1 skipped (Unicorn x86 oracle).
   - `python3 tools/test_mpq.py`: all tests passed (`tools/mpq.py` unchanged).
   - `python3 tools/repo_guard.py tree`: clean (0 violations).

## PROPOSALS

Root owns `Makefile` at fold. Please register `tests/w95/mpq_write_test.py`
in `Makefile` right after line 46 (`$(PYTHON) tests/w95/cdkey_test.py || failed=1; \`):

```makefile
	$(PYTHON) tests/w95/mpq_write_test.py || failed=1; \
```
