# status — w45-dt1_full (wave 45)

Lane: finish the bounded exhaustive DT1 pixel comparison (all 262
census-OK v7.6 + 6 shipped v4.1), reusing the wave 44 pixel harness;
freeze input/output hashes, report drift. 2026-10-08, HEAD 1e0de94.

## State: DONE — READY TO COMMIT

- Existing status inspected first: glm2-dt1-full-pixel (w44) reported
  DONE (268/268 x 3 identical runs); baseline reused, not rerun. This
  lane adds the owned regression test + fresh confirmation run.
- Result: **268/268 files PASS**, fleet FNV `00d3ce11` == frozen
  golden, **zero drift** (positional per-row vs the w44 baseline; all
  4 runs row-identical). 262 v7.6 sha256s all match the sweep census;
  3 runtime decoder sources hashed, clean at HEAD.
- Duplicate-name finding (3 names ship from d2data+d2exp with
  different bytes): cliffright + sets decode pixel-identical with
  different subtile flag tables; Spider/lair decodes DIFFERENT
  (fnv_all b3cea9ed vs 3fb6578d). Row keys not unique -> positional
  comparison is authoritative. Correction proposal for the w44 status
  wording is in my outbox.
- Full facts: docs/fleet/W45_DT1_FULL.md.

## Files (complete, green)

- tests/glm_wave45/dt1_full_pixel_test.py (new, owned)
- docs/fleet/W45_DT1_FULL.md (new, owned)
- docs/fleet/status/w45-dt1_full.md, docs/fleet/outbox/w45-dt1_full.md
- Artifacts (gitignored): build/w45-dt1_full/full-20261008-085008-099f56e9/
  (report.json with 268 rows + sha256 input manifest + drift tables,
  harness sources/binaries, per-file .bin/.ppm).

## Verify (re-run these)

```
python3 tests/glm_wave45/dt1_full_pixel_test.py -v
# -> OK; "w45 dt1 full-pixel: 268 files (262 v7.6 + 6 v4.1 frozen),
#    fleet fnv 00d3ce11, drift vs baseline: 3 by path,
#    0 positional (authoritative with duplicate names)"
python3 tools/repo_guard.py tree        # clean
DT1_PIXEL_EVIDENCE=/tmp/opencode/empty python3 tests/glm_wave45/dt1_full_pixel_test.py
# -> OK (skipped=1), rc=0 (SKIP semantics)
```

Notes: runtime decoder untouched (read-only inputs); no Makefile/C
changes, so `make poc test runtime` surface is unchanged (last full
gate rc=0 at 08:16 today per glm2-dt1-full-pixel; repo_guard clean
this session). One nice -n 10 run at a time; no boots; no other
owners' files touched.
