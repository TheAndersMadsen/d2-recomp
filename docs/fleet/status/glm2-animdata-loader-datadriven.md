# status — glm2-animdata-loader-datadriven (wave 44, bench #44)

Lane: widen the data-driven tier from the mirrored AnimData table to the
REAL 1.14d loader 0x66a770 — build the table through the loader body under
the differential harness with its allocator stubs pinned, verify the built
table field-level against the landed parser model, then re-run the lookup
0x66a8f0 against the LOADER-BUILT table.

## Deliverables

- tests/glm_wave2/animdata_loader_datadriven_test.py — 18 stdlib tests in
  four tiers (layout/builder mirrors + doc pins never skip; lane artifacts
  SKIP-not-fail; oracle extraction tier re-executes itself on
  build/venv/bin/python where Unicorn lives; real tier links
  runtime/src/animdata.c READ-ONLY under gcc AND clang). `--emit-fixtures`
  regenerates the fixtures (single implementation, drift-checked);
  `--extract` re-runs the oracle loader + lookup on the EMITTED case bytes
  and reconstructs the built header from the write log.
- docs/fleet/ANIMDATA_LOADER_DATADRIVEN.md — exactly ≤70 lines: the real
  loader's shape, the REAL layout find, the result table, honesty.
- build/glm2-animdata-loader-datadriven/ (gitignored): sandbox Game.exe
  reflink (sha 631066c1649c… verified), fixtures (ld_cases.json,
  lookup_cases.json, built_header.bin, manifest.json), oracle extraction
  (extract/loader.json, extract/lookup.json), six run.py runs
  (ld-66a770 x3, ld-66a8f0-built x3) + logs, ld_runs.sh. Prepared inputs
  reused READ-ONLY from the predecessor lane (sha-pinned in the test);
  no git writes; priv/ read-only.

## Result

- REAL FIND: the loader copies NO records — bucket pointers index the raw
  file image, areas PACKED (off_b = 4b + 160*sum(counts) == 4b mod 16, so
  exactly 64/256 areas are 16-aligned; the predecessor's mirrored builder
  aligned all 256 — record content identical, record VAs differ).
- ld-66a770: 223-op loader body, 4 seeds, x3 runs — all pass, coverage
  1.0 (100% of the body incl. the 256-bucket loop), reruns identical;
  stub hits per run: allocator 4, load helper 4.
- Oracle extraction (seed 0): call log exactly [alloc, memset,
  sprintf-sentinel, 0x517079, securchk]; 259 header write events = 1 raw
  + 256 bucket ptrs + 2 defaults (write-set exact); built header
  byte-identical to the builder model (sha 28976ce0…).
- Parser triple agreement (C gcc+clang / Python reader / builder):
  2,563 records, per-block counts, packed offsets, first-match picks.
- ld-66a8f0-built (lookup ON the loader-built table, 4 names, x3): all
  pass, reruns identical; oracle EAX == predictions: dup VMA1HTH
  first-match 0xc45bec8 (frames 17, speed 256), unique/lowercase L1OPHTH
  0xc400004, miss ZZZZZZZ 0.
- Fixture subtlety surfaced by the EAX pinning: the query name overlay
  must be NUL-terminated (the in-body hash walks to the first zero byte);
  the predecessor's fixture wrote 7 bytes — only its seed 3 could reach
  the predicted bucket; pass verdicts unaffected (oracle==lifted holds
  for any bucket).

## Gates (2026-10-08)

- python3 tests/glm_wave2/animdata_loader_datadriven_test.py: OK (18,
  zero skips)
- make poc test runtime: exit 0
- python3 tools/repo_guard.py tree: clean (0 violations)

## Honesty

- Isolated bodies under the harness stub policy: the loader's allocator
  (0x40b430) and file-load helper (0x517079) are pinned EAX-only stubs;
  memset is a no-op stub modeled by the pre-zeroed header overlay; the
  /GS tail call ends the run (noreturn-side agreement). The built table's
  non-loader bytes are the modeled zeros, not run-written bytes. Not
  boot/gameplay evidence; no boot was run.
- Prepared inputs (filtered Ghidra export, meta) belong to the
  predecessor lane's build tree, reused read-only; if that tree is
  pruned, the artifacts/real tiers SKIP until re-prepared.
