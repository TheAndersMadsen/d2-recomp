# w15-mapview status

Current task: DONE — inherited mapview utility recovered, CLI/input-path
error contract fixed, two inherited decoder-oracle bugs found and fixed,
cross-checked against the existing town DS1/DT1 set read-only.

## What happened

- `tools/mapview.py` arrived as an untracked complete draft (wave-10
  asset-finisher lineage, no prior mapview status/outbox exists; w12/13
  map-assets waves built the C decoders, not this tool). Preserved its
  design; changed only error paths and two verified defects. No C
  files, Makefile, or other-owner files touched. No git writes.
- Error contract now: bad inputs exit 1 with one-line `tool: path:
  reason` on stderr (never a traceback); usage errors exit 2. Newly
  covered: missing files, directory inputs, short pal/pl2, truncated
  DT1 (header/body/block-data/RLE), truncated DS1 (layer stream,
  unterminated filename, object/substitution/NPC-path tables — these
  leaked raw struct.error/ValueError before), `--scale < 1`, `-o`
  without `--pal`, out-of-range `--tile`, unwritable output.
- Defect 1 (cross-check hash): `ds1_layer_hash` concatenated walls then
  orients; the C `ds1_test` FILE-mode oracle interleaves (wall, orient)
  grid pairs. Agreed only when walls==1, so single-wall fixtures hid
  it. townN1: Python a1919a65 vs C 63df7e45 before; 63df7e45 after.
- Defect 2 (iso decode): iso blocks wrote the row's first byte to every
  pixel of the row (idx advanced once per row, not per pixel). Fixed to
  enc[idx+k]. Verified per-tile against the frozen C binary below.
- No gameplay semantics / render order / C-decoder changes.

## Verified results (commands + key output)

    nice -n 10 python3 tests/test_mapview.py   -> Ran 25 tests — OK
    # synthetic only, no game assets; outputs under build/w15-mapview/

    python3 tools/mapview.py ds1 build/assets/map/townN1.ds1 --hash
    -> version 18, 57x41 act=0 subst=0 streams=6 nonzero=3120
       layerhash=63df7e45   == w13 C decoder value (cross-check PASS)

    C (build/w13-map-assets/dt1_test_gcc, frozen) vs Python per-tile
    hash columns, sha256 of each column:
      floor.dt1   399a09aacfe93d22 == 399a09aacfe93d22 (144 tiles)
      fence.dt1   7088a2e8067373df == 7088a2e8067373df (31 tiles)
      trees.dt1   ef688c4a32ab3d7b == ef688c4a32ab3d7b (110 decodable;
                  header says 117, 7 bad-dims skipped identically)
      objects.dt1 1222788e97848fdb == 1222788e97848fdb (91 tiles)
    -> 376/376 tile hashes match C on real DT1s (read-only)

    render townN1.ds1 + 4 DT1s + pal + pl2 -> 7840x3928 PNG,
    byte-identical rerun (cmp), sha256
    516f1937fad77b9176496f4c9102708e4f84533f867a3f74bb6845bc44985a43
    -> partial preview: walls/fences/trees compose correctly; 215 tile
       keys warned missing (.tg1 groups not among the 4 DT1s) so most
       floors are absent. Honest warning printed by the tool.

    python3 tools/repo_guard.py tree -> clean (0 violations)

Preview + evidence live in gitignored build/w15-mapview/ (no game
assets tracked; tests are fully synthetic).

## READY TO COMMIT

Files (all complete and green; tools/mapview.py and tests/test_mapview.py
are currently UNTRACKED and need `git add` to enter git at all):

- tools/mapview.py
- tests/test_mapview.py
- docs/reversing/MAPVIEW.md
- docs/fleet/status/w15-mapview.md
- docs/fleet/outbox/w15-mapview.md

Verify commands for the orchestrator (re-run):

    nice -n 10 python3 tests/test_mapview.py        # expect: OK (25 tests)
    python3 tools/repo_guard.py tree                # expect: clean

    # optional real-asset cross-check (needs private build/assets/map/):
    python3 tools/mapview.py ds1 build/assets/map/townN1.ds1 --hash
    # expect: layerhash=63df7e45

Limitations: no gameplay/boot/render-oracle claims — previews only
(deterministic prop%n pick, not the game's seeded random); 4 DT1s + 1
DS1 sampled, not a corpus sweep. Makefile runs only tools/test_mpq.py +
tools/test_intake.py, so no build integration change is needed or made.
