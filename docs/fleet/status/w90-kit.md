# w90-kit — restore_game_data.py + first-boot runbook (wave 90)

Status: **DONE** (2026-10-28, HEAD `f47d5be7`). Worker: Claude Opus 5.5 workflow
lane. No git writes. Nothing was written to the real `priv/`: only `--dry-run`
and `--verify-only` were run against it. All scratch is in `build/w90-kit/`.

## Result

- `tools/first_run/restore_game_data.py`: one command that rebuilds `priv/`
  from the two 1.14b installer tomes. It validates the inputs:
  - presence, naming dangling symlinks;
  - size, sha256 and md5 pins;
  - tome membership through block-table sizes and in-tome member hashes,
    with a hint when the two tomes look swapped;
  - each tome's `(attributes)` CRC32 table via `mpq.verify_archive`.

  It then runs the existing code: `tools/intake.py` for the 1.14d tree,
  `tools/fleet/g2_delta.py` for the G2 decoded set, and a LoD tome mirror for
  `game/1.14b/{PC,PC-100x,MAC,Files}`. It installs with no-overwrite
  semantics (hard link or copy, `0444`; an identical existing file is kept,
  a differing one is refused and reported; nothing is deleted). Pinned bytes
  produced under another name are placed by content. Finally it verifies
  every pin and prints an OK / MISSING / MISMATCH table. Exit codes:
  0 / 2 / 3 INPUT MISSING / 4 INPUT INVALID / 5 STAGE FAILED / 6 CONFLICT /
  7 VERIFY FAILED.
- The pin table comes from tracked files: 67 file pins (56 required, 7 info,
  4 superseded), 4 input pins and 3 report checks (the G1 intake stats and
  the G2 summary). A test asserts that every hash and size string occurs in
  a cited tracked source. The one exception is BNUpdate.exe's full sha256:
  it comes from Ghidra MCP metadata and extends the tracked 16-hex prefix.
- `tools/first_run/restore_game_data_test.py`: 27 tests. They use synthetic
  MPQ fixtures built by `mpq.build_mpq` from ASCII strings, plus the
  pin-citation tests and a read-only real-pack dry-run.
- `docs/platform/RESTORE_GAME_DATA.md`: the user guide (what was lost and
  why, what to supply, where, the command, the layout and its consumers),
  the first-boot runbook (12 steps, each marked RUN / NOT RUN / BLOCKED),
  the expected screenshot table, and the PROPOSAL for a durable data path.
- Tome pins: the LoD tome is pinned (490,397,999 B, sha256 `8f8613c4…`). No
  tracked file pins the classic tome, nor an MD5 for either tome; G3 pinned
  only the patchers. The tool prints the classic tome's sha256 so that it can
  be pinned when it is supplied.

## FILES
- tools/first_run/restore_game_data.py (new)
- tools/first_run/restore_game_data_test.py (new)
- docs/platform/RESTORE_GAME_DATA.md (new)
- docs/fleet/status/w90-kit.md (this file)
- build/w90-kit/** (scratch and evidence: real-dryrun.txt, real-verify-only.txt,
  test-run.txt, smoke-*.txt, real-patchers/{out.txt,restore-out.txt,run1/*.log,
  run1/RESTORE_REPORT.json}, scan_pins.{py,tsv}, real_patchers_{dryrun,restore}.py)

## VERIFY
1. `D2R_RESTORE_TEST_DIR=build/w90-kit/tests python3 -W error -X dev tools/first_run/restore_game_data_test.py`
   gave `Ran 27 tests in 2.277s` / `OK` (rc 0).
2. `python3 tools/first_run/restore_game_data.py --dry-run` (the real pack)
   gave rc 3. Both tomes show as `DANGLING … dangling symlink ->
   /srv/dev/agent-archives/d2-installers-20261015/{base,expansion}/Installer
   Tome.mpq (target is gone)`, and the "WHAT TO SUPPLY" block names both pack
   paths plus `--tome-classic` / `--tome-lod`. Final lines:
   `== SUMMARY ABSENT 2, INFO-OK 6, MISSING 49, OK 10, SUPERSEDED 3` and
   `== EXIT 3 (INPUT MISSING)`. The 10 OK rows are w90-pe's restored files:
   Game.exe 1.14b/1.14d, D2CMP/D2Client/D2gfx, and BNUpdate/Patch.txt at both
   1.14d paths.
3. `python3 tools/first_run/restore_game_data.py --verify-only` gave rc 7
   (same summary; read-only).
4. `python3 build/w90-kit/real_patchers_dryrun.py` (the real patchers with
   synthetic tomes) gave `VALID classic 1.14d patcher 10,671,384 B sha256
   eea16f31…`, `VALID LoD 1.14d patcher 6,343,200 B sha256 5ee5b6f0…` (md5
   also checked) and `RC 0`.
5. `python3 build/w90-kit/real_patchers_restore.py` (a full run into a
   build/w90-kit scratch priv, 55 s wall):
   - intake rc 2: OK, deltas skipped as expected.
   - g2 rc 2: FAILED. `P1 LODPatch_114d.exe: MATCH`, `P1 D2Patch_114d.exe:
     MATCH`, 1232 targets, then `unresolved targets: 164`. Those targets
     need the real tomes' 1.14b data.
   - OK rows: `game/1.14d/Game.exe 3,618,792 B sha256 631066c1…` (md5 and
     sha1 also pinned), BNUpdate.exe `4c720560…` (full sha256) and Patch.txt
     `102,646 B 322b26af…`, at both 1.14d paths.
   - The INTAKE_REPORT check matched `stats.full=1140`, `targets#len=1232`
     and `problems#len=0` (== G1). Only the tome-dependent stats differed.
   - `EXIT 5 (STAGE FAILED)`. The bulk was pruned afterwards.
6. `bash tools/first_run/smoke.sh --fast --game-dir priv/game/1.14d` gave
   `33 pass, 10 fail, 6 skip`. The fails are the 8 required tome MPQs,
   D2.LNG and patch_d2.mpq. Without `--game-dir`: `31 pass, 0 fail, 4 skip`.
7. `python3 tools/repo_guard.py tree` gave `clean — … (0 violations)`. The
   repo_guard `path_violations` and `content_violations` checks on the four
   untracked deliverables: clean. No trailing whitespace or tabs.
8. `python3 tools/check_doc_links.py`: the new doc has no broken links. The 5
   broken links it reports all predate this lane.
9. Disk: `df -h /srv/dev` is at 44%, and `build/w90-kit` is 244K.

## STATUS
done. These steps were not executed, because they need the user's tomes
and/or the w90-lift archive:
- the real restore;
- the runbook's lift, preflight and boot steps;
- `gamectl` (blocked on the untracked `run3.py`).

## PROPOSALS (files I do not own)
1. Makefile `test` target: add `$(PYTHON) tools/first_run/restore_game_data_test.py || failed=1; \`
   next to `tools/test_intake.py` (Makefile:42).
2. `tools/first_run/smoke.sh`: accept `410e37ac015e6c8ad2d215976c00ca9992592960267a82d00bcb785351ab6971`
   (24,682,927 B, the G1 fresh rebuild) as a patch_d2 identity. Without it a
   restored tree fails its patch_d2 check.
3. `tools/intake.py destination()` and `tools/ghidra/seed_functions.py
   private_path()`: also accept the resolved target of `<repo>/priv`. This is
   the prerequisite for item 4.
4. Durable data path (RESTORE_GAME_DATA.md §5): `/data/d2-recomp-priv/{installers,priv}`
   with `<worktree>/priv` as a symlink, put on the cleanup never-delete list,
   plus one off-box copy of the two tomes.
5. Track the w82 boot runner `run3.py` (build-only, lost; root may find it in
   the 2026-10-16 backup triage) so `tools/fleet/lane_run.sh` works again.
6. After the tomes are supplied: pin the classic tome's printed sha256 (and
   both tomes' MD5s) in a tracked doc and in `default_pins()`.
7. `docs/fleet/PROVENANCE_114D_G1.md:38`: the link `D2S_TABLE_PROVENANCE.md`
   should be `../reversing/D2S_TABLE_PROVENANCE.md` (pre-existing).

## NEXT
The user supplies the two `Installer Tome.mpq` files (§2 of the guide). Then
run `python3 tools/first_run/restore_game_data.py` and expect exit 0. After
that comes runbook step 8, the create smoke, on w90-lift's archive.
