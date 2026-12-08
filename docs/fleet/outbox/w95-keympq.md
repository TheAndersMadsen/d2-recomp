# w95-keympq outbox — 2026-12-08

STATUS: DONE

## SUMMARY
Retail MPQ CD-key storage and installer complete and proven end-to-end against
the recompiled 1.14d game with Storm open mode `0`, no loose key files, and no
`D2.ini`.

## FILES
Created:
- `tools/mpq_write.py`
- `tests/w95/mpq_write_reader.c`
- `tests/w95/mpq_write_test.py`
- `docs/fleet/status/w95-keympq.md`
- `docs/fleet/outbox/w95-keympq.md`

Modified:
- `tools/bnet/cdkey.py`
- `tools/bnet/verify_cdkey_lifted.py`
- `tests/w95/cdkey_test.py`
- `tools/bnet/README.md`
- `docs/reversing/CDKEY_FILES.md`

Evidence (untracked, under `build/bnet/w95-keympq/`):
- `build/bnet/w95-keympq/evidence/real_archives.log`
- `build/bnet/w95-keympq/evidence/lifted_archive.log`
- `build/bnet/w95-keympq/evidence/lifted_archive.json`

## EVIDENCE
- Real `d2sfx.mpq` / `d2char.mpq` copies (`evidence/real_archives.log`):
  `mpq_write.py` `add_files` + `tools/mpq.py` + native C `runtime/src/mpq.c`
  all match by SHA-256; `strip` restores exact pristine SHA-256 on both.
- Lifted 1.14d archive-only proof (`evidence/lifted_archive.log`): 18/18 PASS,
  0 failed (43.0 s, `--winsock offline`). Storm open mode `0x779058=0`, no
  loose key files, no `D2.ini`; `0x5234d0` loads classic (`d2sfx.mpq`
  `data\global\sfx\cursor\wavindx.wav`), expansion (`d2char.mpq`
  `data\global\chars\am\cof\amblxbow.cof`), and owner (`d2sfx.mpq`
  `data\global\sfx\cursor\curindx.wav`), and `cdkey.uninstall_archives()`
  restores both archives to their exact original SHA-256. 1.9 GB sandbox
  deleted after capture.
- `python3 -m unittest -v tests/w95/mpq_write_test.py tests/w95/cdkey_test.py`:
  38 tests (37 OK, 1 skipped Unicorn oracle).
- `python3 tools/test_mpq.py`: all tests passed.
- `python3 tools/repo_guard.py tree`: clean (0 violations).

## PROPOSALS
1. Add the following line to `Makefile` `test:` right after line 46
   (`$(PYTHON) tests/w95/cdkey_test.py || failed=1; \`):
   ```makefile
       $(PYTHON) tests/w95/mpq_write_test.py || failed=1; \
   ```
