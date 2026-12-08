# w28-cine-metadata-query

STATUS: done. Separate validated Bink query implemented; unchanged binding
successfully publishes query-derived real guest prefix 640/240/184/1 from
borrowed origin 7. Production activation and gameplay playback remain gated.

## READY TO COMMIT

- platform/host/cine.h
- platform/host/cine_ffmpeg.c
- tests/astra_wave28/cine_metadata_query_test.c
- docs/fleet/CINE_METADATA_QUERY.md
- docs/fleet/status/w28-cine-metadata-query.md
- docs/fleet/outbox/w28-cine-metadata-query.md

## VERIFY

```sh
nice -n 10 python3 build/w28-cine-metadata-query/verify.py
nice -n 10 python3 tests/astra_wave27/test_cine_metadata_evidence.py --private build/w27-bink-metadata/evidence-trz8lach
nice -n 10 python3 tools/repo_guard.py tree
```

Final frozen run: build/w28-cine-metadata-query/verify-hhdv14yw.
GCC / Clang / Clang ASan+UBSan with leak detection all passed structural/query
and unchanged lifecycle regression. Each produced:

```text
real decode: advertised=184 video=184 audio=353 EOF=true errors=0 PASS
real guest: prefix=640/240/184/1 origin=7 borrowed ownership, immutable copy, single cleanup PASS
```

GCC and Clang separately linked general decoder: `cine_test: 6743 checks,
0 failures`. Source drift: none. Prior evidence replay: 15 tests OK, no skips.
Repo guard: clean, 0 violations. Exact command JSON, frozen hashes and logs
retained privately. See CINE_METADATA_QUERY.md for portable compile recipe,
acceptance limits and evidence interpretation.

No source changes outside owned decoder pair and authored test. Existing
binding/audio/Winshim/frame-copy read only. No git writes, installs, nested
agents, schedules, production registration, boot/canonical or aggregate run.
One nice-10 compiler at a time; outputs unique and frozen.

NEXT: owner review and focused build registration proposal; remaining playback
imports stay gated. Aggregate acceptance remains with its owner.
