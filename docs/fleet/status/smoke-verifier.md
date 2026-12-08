# smoke-verifier — wave 11 (2026-10-07)

State: **DONE — bounded read-only verification of four terminal packages
completed; all listed focused checks reproduced green.** No package edited, no
API accepted, no git writes, no device, no live network (synthetic loopback
PCAP files only). Build artifacts stay in ignored
`build/smoke-verifier-wave11/**`.

Method: two frozen snapshots of `runtime platform tools tests metadata
Makefile reference/prior-art/abyss/AbyssEngine` under my ignored dir, checks
run serially inside the snapshots (one compiler job at a time, `nice -n 10`),
with SHA-256 manifests before/after and a final live-tree drift diff.

- Snapshot A: `build/smoke-verifier-wave11/snapshot-20261007T163631Z`
  (509 files, manifest-snapshot-20261007T163631Z.sha256)
- Snapshot B: `build/smoke-verifier-wave11/snapshot-20261007T163836Z`
  (511 files; taken only because media-maintenance published
  `platform/host/sdl_audio.c` mid-window — hash-frozen before the single SDL run)

Toolchain: gcc 16.1.1 20260430, clang 22.1.8, Python 3.14.7, sdl2 2.32.72,
sdl3 3.4.16 (pkg-config), aarch64 Linux.

## Verification results (all reproduced against frozen snapshots)

### net-protocol — tests/net (Snapshot A)

1. `python3 -m unittest discover -s tests/net -v` → `Ran 32 tests in 0.019s` / `OK`.
   Matches owner claim (32 / OK).
2. `python3 tools/net/verify_image.py <priv 1.14b Game.exe> --compare-114d
   <priv 1.14d Game.exe>` (live priv images read-only) → identical output and
   identical hashes to owner report: 1.14b `0680e266…78`, 1.14d `631066c1…af`;
   113 cs / 181 sc sizes; complete Huffman tree; 174/175 sc, 91/103 cs handler
   targets; `PASS: static facts verified; no live interoperability claim`.
3. Synthetic CLI (make_synthetic.py + dissect.py, authored loopback fixture
   127.0.0.1/127.0.0.2 in a file) → 8 records (7 packets + 1 frame). Matches.

### abyss-harvest — tests/xcheck (Snapshot A; needs frozen AbyssEngine clone)

4. gcc: `Ran 12 tests in 2.493s` / `OK`. Matches owner claim (12 / OK).
5. `CC=clang`: `Ran 12 tests in 1.909s` / `OK`. Matches owner claim.
6. NOT rerun: real-corpus `abyss_xcheck.py --assets priv/game/1.14d` — owner
   marks it OPTIONAL and deliberately not an all-green gate (~1.4 GB corpus).

### ios-portability — tests/portability (Snapshot A)

7. `python3 -m unittest discover -s tests/portability -v` → `Ran 7 tests` / `OK`.
   Matches owner claim (7 / OK).
8. `python3 tools/portability/check.py --samples 0 --out <snapshot
   build/ios-portability/smoke-…>` → `RESULT: 76 commands, 0 failed, 0 source
   files changed`, exit 0. Owner reported 75 commands; +1 command drift in the
   uncommitted checker since their run — recorded, green either way.

### audio adapters after media build correction

9. Snapshot A `python3 tests/astra_wave10/audio_run.py --cc gcc` (O0) →
   `audio adapters: PASS (12916 checks, 0 failures)` + exact WAV proof.
   Matches owner claim.
10. Snapshot A `--cc clang` (O0) → PASS (12916 checks, 0 failures) + WAV proof.
    Matches owner claim.
11. Snapshot A `--cc gcc --sanitize` (O1, ASan+UBSan+leaks, `-Werror`) →
    PASS (12916 checks, 0 failures) + WAV proof. **The GCC O1 mixer
    maybe-uninitialized warning reported by audio-adapters is fixed in the
    tree `runtime/src/mixer.c`** — the media build correction verifies.
12. Snapshot B `--cc gcc --sanitize --sdl` against the newly published
    `platform/host/sdl_audio.c` → `SDL3 callback: 9216 frames, 18432 nonzero
    samples`; PASS (12946 checks, 0 failures) + WAV proof; exit 0. Owner's
    earlier draft-based run printed 10240 frames — the published backend
    batches callbacks differently; the test's own assertions pass. Observation
    for media-maintenance, not a failure.
13. Skipped (bounded, not endless reruns): `--cc clang --sanitize` non-SDL
    (gcc-sanitize + clang-O0 already green), `--sdl` under clang, and the
    superseded draft-source SDL variant.

`python3 tools/repo_guard.py tree` (live tree, read-only) →
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

## Dependency drift during the window (recorded, affected tests NOT rerun)

live-before (16:36:31Z) vs live-final (~16:52Z) hashes differ for:
`metadata/names/game114b_names.toml`; `platform/host/sdl_audio.c` (new);
`runtime/src/winshim.c`, `winshim_test.c` (adapters); `user32shim*.c`,
`user32_host_input.*`, `user32shim.h` (win-ui); `platform/apple/*` incl. new
`checks/app_entry_test.c` (apple-shell); `tests/claude_wave4/kernel32_sync_test.c`,
`tests/glm_wave1/files_adapter_test.c` (the known stale contract tables under
repair); `tests/astra_wave10/winsock_*` (net-winsock); `tools/check_all.sh`;
`tools/recomp/port_names.py`. Diff retained:
`build/smoke-verifier-wave11/drift-20261007T163631Z.diff` +
`live-final-20261007T163631Z.sha256`.

Impact: checks 1–11 are valid for Snapshot A's frozen state (winshim.c
`647804e9…`); check 12 additionally passed against the newer winshim.c
(`749aff37…`) in Snapshot B. No result invalidated; no rerun loop entered.

## Test pass ≠ acceptance (explicit)

These are reproductions of the owners' listed checks, not independent review
and not new-API acceptance: DSOUND catalogue ABI review remains with
adapters; net-protocol claims no live interoperability; no Apple SDK/device,
gameplay, boot, or determinism claim is made here. Aggregate gates
(`make poc test runtime`) with the stale sync/files contract tables are
outside my scope and were not run.

## READY TO COMMIT

Only my two fleet files (build/smoke-verifier-wave11/** is gitignored):

- docs/fleet/status/smoke-verifier.md
- docs/fleet/outbox/smoke-verifier.md

Verify commands (run from repo root; snapshots keep everything private):

```sh
SNAP=build/smoke-verifier-wave11/snapshot-20261007T163631Z
(cd "$SNAP" && python3 -m unittest discover -s tests/net -v)            # 32 OK
(cd "$SNAP" && python3 -m unittest discover -s tests/xcheck -v)         # 12 OK
(cd "$SNAP" && CC=clang python3 -m unittest discover -s tests/xcheck -v)# 12 OK
(cd "$SNAP" && python3 -m unittest discover -s tests/portability -v)    # 7 OK
(cd "$SNAP" && python3 tools/net/verify_image.py priv/game/1.14b/PC/Game.exe \
   --compare-114d priv/game/1.14d/Game.exe)                              # PASS
(cd "$SNAP" && nice -n 10 python3 tools/portability/check.py --samples 0 \
   --out build/ios-portability/rerun-$$)                                 # 0 failed
(cd "$SNAP" && nice -n 10 python3 tests/astra_wave10/audio_run.py --cc gcc)          # 12916 PASS
(cd "$SNAP" && nice -n 10 python3 tests/astra_wave10/audio_run.py --cc gcc --sanitize)# 12916 PASS
SNAP2=build/smoke-verifier-wave11/snapshot-20261007T163836Z
(cd "$SNAP2" && mkdir -p build && nice -n 10 python3 tests/astra_wave10/audio_run.py \
   --cc gcc --sanitize --sdl)                                            # 12946 PASS
python3 tools/repo_guard.py tree                                        # clean
```

Candidate package file lists for root integration: use each owner's READY TO
COMMIT list verbatim (net-protocol.md, abyss-harvest.md, ios-portability.md,
audio-adapters.md — all four reproduced green above; audio-adapters' mixer
dependency is satisfied by the in-tree media-maintenance mixer, and its SDL
backend is now published in-tree as well).

## Limitations (honest)

- Results bind to the two frozen snapshot states, not to HEAD or the live
  tree at commit time; peers kept editing during the window (drift above).
- verify_image ran against live priv images read-only; their bytes never left
  priv/build paths.
- The portability audit is the `--samples 0` bounded variant (no generated
  native samples), and check counts drifted by +1 vs the owner's report.
- No aggregate runtime gate, no boot, no Apple device/SDK execution, no live
  sockets; determinism is not claimed from these single runs (counts matched
  owner reports, which is corroboration, not a determinism proof).

NEXT (concrete): once adapter-tests/adapters land the repaired sync/files
contract tables, root can rerun the aggregate `make poc test runtime` and then
commit the four verified package lists plus media-maintenance's published
`platform/host/sdl_audio.c` (its `make`/CI wiring is build-steward's).
