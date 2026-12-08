# w15-queue — status

Updated: 2026-10-07 ~19:25 CEST. Agent: w15-queue (glm-5.3-flash). Owned:
`docs/fleet/INTEGRATION_QUEUE.md` + these two fleet files. Base HEAD `80c922e`
(nothing committed; 201 changed/untracked paths at ~19:08 CEST).

## Current task

Wave-15 refresh of the integration queue — **DONE** (bounded deliverable).

Inputs read in full: FLEET.md, fleet/README.md, FLEET_WAVE15.md plus
WAVE10/11/12/13 rosters, the complete predecessor status/outbox
(`docs/fleet/{status,outbox}/w12-queue.md`) and the prior INTEGRATION_QUEUE.md,
and the current terminal reports that supersede it: w12-boot, w12-adapters,
w12-session, w12-audio, w12-apple, w12-mixer, w12-saves, w12-crt, w12-fp80,
w12-portability, w12-licenses, w12-protocol-tests, w12-build-evidence,
w13-fp80-lifter, w13-difftest, w13-drlg, w13-gfx, w13-app-session, w13-seh,
w13-xcheck, w13-map-assets, w13-unit-assets, net-winsock (wave-11 terminal),
w15-memory (DONE), w15-indirect (DONE), outbox/w15-network. No builds, no
tests, no peer edits, no git writes.

## What the refresh establishes

- **Owner pointers replaced with wave 15** (§1 mapping table): boot→w15-world,
  net-winsock→w15-network, session/apple→w15-app-audio, drlg→w15-map-trace,
  saves→w15-save-db, storm/indirect/mapview orphans→w15-* owners, build
  steward lineage→w15-build, protocol-tests→w15-protocol-fixtures,
  licenses→w15-license-check, xcheck→w15-xcheck-sample (doc/run only);
  w12-names-check, w12-cine, w13-fp80-lifter, w13-difftest retain ownership.
- **Only quiescent commit candidates listed** (§3, groups A1–A20), each with
  evidence class and dependency order. "Quiescent" = live bytes equal the
  owner's final recorded manifest (my SHA-256 measurements, not mtimes).
- **Dependency closures recorded**: predicate A1 before SEH A12 and any
  winsock adoption; fp80 bridge before fp80-lifter emitter (A6 together);
  P6 fixtures → adapters → net-winsock order kept; boot package (A14) after
  the adapter/audio/UI batches; difftest evidence predates the new emitter
  (A18 ordering note); `game_session.*` unowned (§6.2).
- **Unfinished source changes recorded** (§4): `winsock_test.c` carries an
  unpublished w15-network regression (live `fe577a63…` vs wave-11 final
  `1c190b2d…`); w15 lanes with build dirs but no published sources;
  `tools/mapview.py`, `docs/BUILD.md`, `tools/check_all.sh`,
  `FLEET_STATUS.md` edited without status; w12-cine active with no report.
- **Milestone updated** (§2): initial character-save creation measured by
  w12-boot (335-byte v96 save, checksum valid, verify_evidence.py PASS ×3);
  world entry **blocked at `LoadLibraryExA("D2.LNG",NULL,2)`→0/LastError126**
  ("Unable to start LNG manager." → ExitProcess 0; caller 0x44c940→0x44c9c0→
  branch 0x44c9cb). Owner: w15-world; no bypass/stub. Hero-class-only
  milestone and P5/P7/P8 bytes from the wave-12 refresh marked superseded.
- Reports / root-reruns / commits are distinguished throughout
  (OWNER-REPORT / ROOT-RERUN / CORROBORATED / SUPERSEDED / COMMITTED=none /
  MY MEASUREMENT); nothing is committed and root has accepted nothing.

## Last verified results (my measurements this session)

```
$ git rev-parse HEAD && git status --porcelain=v1 | wc -l
80c922e556af47c3f89ddbc313fd67c1938c060f
201

$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

$ wc -l docs/fleet/INTEGRATION_QUEUE.md
1005          # 306 new + 699 preserved verbatim

$ tail -n 699 docs/fleet/INTEGRATION_QUEUE.md | diff - /tmp/opencode/w12-queue-refresh-699.md && echo PRESERVED-VERBATIM-OK
PRESERVED-VERBATIM-OK

$ tail -n 699 docs/fleet/INTEGRATION_QUEUE.md | git hash-object --stdin
34c830c33c4b6bb4e6e17c9c5b0688b90c31d928   # == pre-refresh file hash

$ tail -n 343 docs/fleet/INTEGRATION_QUEUE.md | git hash-object --stdin
91c8e17e70660155ffd7a41db06b3182c27102dd   # wave-11 triage appendix, unchanged
```

Quiescence spot-checks (live == recorded manifest), all run today:

- w15-memory: address_space.c `dd646859…`, address_space.h `48aebf39…`,
  memory_access_test.c `96334dda…` — MATCH published-sha256.
- w13-fp80-lifter: pcodelift.py `878a050a…`, cpu.h `87f24396…`,
  test_x87_regressions.py `5176b519…` — MATCH run01/run02 final-hashes.json
  (tested==live); its tested fp80.c/.h (822ec292…/3a400dcd…) are the live
  w12-fp80 bytes.
- w12-adapters: winshim.c `5f2c6dff…`, winshim_test.c `464afaad…` MATCH;
  winshim.h live `a1a75b0f…` = owner's own final comment addition (documented
  in its drift.json). winsock_adapters.c `2f6809bd…` + header + inventory/
  verify MATCH. **winsock_test.c DRIFT** (w15-network, in flight).
- w12-audio: dsound_adapters.{c,h}, audio_adapter_test.c MATCH its final
  published-run inputs.json (`dccb8de5…`, `3622099…`, `993b3126…`).
- w13-gfx: 4/4 published files MATCH. w12-session: 5/5 MATCH.
  w13-app-session: 6/6 MATCH. w13-seh: seh.{h,c,test}.c 3/3 MATCH snapshot.
- w13-difftest: compare.py `de966f91…`, test_difftest.py `df933023…` MATCH
  frozen tested copies. w13-drlg: run_drlg.py + drlg_harness_test.py MATCH.
- w13-xcheck: 7/7 owned files MATCH input-hashes.txt.
- naming package: 6/6 sampled files byte-match steward final snapshot
  `20261007T164205Z-k6dmm5mg` (work-1 copies).
- w12-boot: boot_probe.c, run_boot.py, boot_runner_test.py MATCH the tested
  candidate; canonical `build/game/libgame114b.a` still `aa714de2…` (never
  rebuilt). `metadata/boot/single-player-create.txt` has no recorded hash
  (published script; verify_evidence.py PASSed its match-to-executed-input —
  OWNER-REPORT, not my measurement).

## READY TO COMMIT

- docs/fleet/INTEGRATION_QUEUE.md
- docs/fleet/status/w15-queue.md
- docs/fleet/outbox/w15-queue.md

Verify commands for root:

```
python3 tools/repo_guard.py tree                       # clean, 0 violations
git status --porcelain=v1 -- docs/fleet/INTEGRATION_QUEUE.md \
    docs/fleet/status/w15-queue.md docs/fleet/outbox/w15-queue.md
    # exactly these 3 paths
wc -l docs/fleet/INTEGRATION_QUEUE.md                  # → 1005
tail -n 699 docs/fleet/INTEGRATION_QUEUE.md | git hash-object --stdin
    # → 34c830c33c4b6bb4e6e17c9c5b0688b90c31d928 (wave-12 refresh verbatim)
tail -n 343 docs/fleet/INTEGRATION_QUEUE.md | git hash-object --stdin
    # → 91c8e17e70660155ffd7a41db06b3182c27102dd (wave-11 appendix verbatim)
grep -c '^### Batch A' docs/fleet/INTEGRATION_QUEUE.md # → 2 (refresh §3 + preserved wave-12 appendix)
grep -c '^- \*\*A[0-9]' docs/fleet/INTEGRATION_QUEUE.md # → 20 candidate groups
```

## Honest limitations

- I ran no package builds/tests. Every PASS in the queue is OWNER-REPORT,
  ROOT-RERUN or CORROBORATED with its source; my own measurements are the
  SHA-256 quiescence checks, repo_guard, and the grep/hash commands above.
- Quiescence proves byte-stability vs the owners' final manifests, not
  correctness or root acceptance.
- `metadata/boot/single-player-create.txt`, `docs/reversing/DRLG_HARNESS.md`
  and the wave-11-only packages re-listed from the predecessor queue (P1 docs,
  P2, P6, P11, apple-shell base, media-maintenance files) were not all
  re-hashed file-by-file; they are carried from the predecessor's verified
  refresh or the owner manifests named in §3, each labeled with its class.
- The queue is a ~19:20 CEST snapshot of a moving tree (201 paths at 19:08,
  nine w15 build dirs already active); root must re-check `git status` per
  file at staging time.
- The wave-12 refresh below the marker is intentionally contradictory where
  superseded; the banner in §7 says this refresh wins.

## NEXT

Root: commit A1–A20 in dependency order (each package's own verify commands
before staging), decide §6 items (winsock_test.c staging, game_session
ownership, residual orphans), and wait for w15-build's fresh aggregate
snapshot before any gate claim. w15-world owns the LNG loader and any actual
boot after acceptance. I stop here; no waiting on peers.
