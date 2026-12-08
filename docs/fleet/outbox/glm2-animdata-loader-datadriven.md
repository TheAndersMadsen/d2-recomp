# glm2-animdata-loader-datadriven — final report (wave 44, bench #44)

## FILES

- tests/glm_wave2/animdata_loader_datadriven_test.py (NEW; 18 stdlib
  unittests in four tiers: layout/builder mirrors + doc pins never skip;
  lane artifacts SKIP-not-fail when build/glm2-animdata-loader-
  datadriven/ is absent; the oracle-extraction tier re-executes the test
  on build/venv/bin/python (Unicorn) and reconstructs the built header
  from the oracle's write log; the real tier links runtime/src/animdata.c
  READ-ONLY under gcc AND clang -std=c11 -O2 -Wall -Wextra -Werror).
  `--emit-fixtures <dir>` regenerates the fixtures (single implementation,
  drift-checked by the artifacts tier); `--extract <dir>` re-runs the
  oracle loader + lookup on the EMITTED case bytes so extraction state ==
  run state by construction. Standalone lane-test convention, not under
  make test/runtime.
- docs/fleet/ANIMDATA_LOADER_DATADRIVEN.md (NEW; <=70 lines; the pinned
  loader/lookup addresses appear exactly once — enforced by test).
- docs/fleet/status/glm2-animdata-loader-datadriven.md (NEW).
- docs/fleet/outbox/glm2-animdata-loader-datadriven.md (this file).
- build/glm2-animdata-loader-datadriven/ (gitignored): sandbox Game.exe
  reflink (sha256 631066c1649c… verified == priv), AnimData.d2 reflink
  (sha 61aa9cd0… verified), datadriven/ fixtures (ld_cases.json,
  lookup_cases.json, built_header.bin, manifest.json with stub pins +
  cases shas + predictions), extract/ (oracle loader.json + lookup.json),
  six run.py runs ld-66a770{,-rerun1,-rerun2} + ld-66a8f0-built{,-rerun1,
  -rerun2} with logs, ld_runs.sh. Prepared inputs (filtered Ghidra export
  + meta, sha-pinned) reused READ-ONLY from
  build/glm2-animdata-consumer-difftest/animdata/. No shared/runtime/
  Makefile files touched; no git writes; priv/ read-only.

## VERIFY

    $ python3 tests/glm_wave2/animdata_loader_datadriven_test.py
    Ran 18 tests in 0.478s  OK
    (LayoutAndBuilder 6, LaneArtifacts 5, ExtractionTier 4, RealTier 3 —
     all green, zero skips: lane tree + staged AnimData.d2 + venv present)

    $ make poc test runtime ; echo exit=$?     # exit=0
    $ python3 tools/repo_guard.py tree         # clean (0 violations)

    Loader  build/glm2-animdata-loader-datadriven/ld-66a770{,-rerun1,
      -rerun2}/report.json: 1 fn (0x66a770), seeds 4, verdict pass x3,
      coverage 1.0 (100% of the body — the 256-bucket loop ran), stub
      hits per run {0x40b430: 4, 0x517079: 4}; reruns identical.
    Lookup build/glm2-animdata-loader-datadriven/ld-66a8f0-built{,-rerun1,
      -rerun2}/report.json: 1 fn (0x66a8f0), seeds 4, pass x3, coverage
      0.857, stub hits {0x611d20: 4, 0x6c9a38: 38}; reruns identical.
    Oracle extract/loader.json: status ok, calls exactly [0x40b430,
      0x681ef0, 0xfe001110, 0x517079, 0x681a48], 259 header-page write
      events (= 1 raw + 256 bucket ptrs + 2 defaults), built header
      byte-identical to the builder (sha 28976ce0…).
    Oracle extract/lookup.json (the lookup ON the loader-built table):
      EAX 0xc45bec8 = dup VMA1HTH first-match (frames 17, speed 256),
      0xc400004 = unique L1OPHTH and its lowercase twin (uppercased in
      place), 0 = miss ZZZZZZZ — each equal to the manifest prediction.

## STATUS

done — the data-driven tier now covers the ONE chain function whose input
transform was still only mirrored:

1. **The table is built THROUGH the real loader.** 0x66a770 runs in the
   differential harness with its allocator 0x40b430 pinned to TABLE_VA
   and its file-load helper 0x517079 pinned to FILEBUF_VA holding the
   real 2,563-record AnimData.d2 bytes; oracle vs lifted agree on every
   written byte (pass x4 seeds x3 runs, 100% body coverage, reruns
   identical). The oracle write log reconstructs the built table:
   write-set exact (259 events = 1 raw + 256 bucket pointers + 2 default
   dwords, nothing else), header byte-identical to the builder model,
   and 256/256 bucket pointers == FILEBUF_VA + the packed file offset
   the landed parser's model predicts.

2. **REAL FIND (named divergence of the mirrored model).** The loader
   copies NO record bytes: bucket pointers index the raw file image and
   the areas are PACKED — off_b = 4b + 160*sum(counts) == 4b (mod 16),
   so exactly 64/256 bucket areas are 16-aligned. The predecessor's
   mirrored builder 16-aligned all 256: record CONTENT is identical
   (records are the file bytes verbatim) but record VAs differ for every
   block b != 0 (mod 4). The predecessor's verdicts stand (their pins
   carried their own VAs; lookup semantics are VA-independent).

3. **Triple agreement, then the lookup re-run ON the built table.** The
   shipped parser (runtime/src/animdata.c, gcc AND clang), the
   independent Python reader and the builder agree on counts, packed
   offsets, the 2,563 total and first-match picks; the oracle lookup
   0x66a8f0 against the LOADER-BUILT table returns exactly the predicted
   record VAs (dup first-match 0xc45bec8 speed 256; unique + lowercase
   0xc400004; miss 0) and the lifted side passes on the same states x3.

Bonus find: the EAX pinning exposed a fixture subtlety the mirror tier
could not see — the query name overlay must be NUL-terminated (the
in-body hash walks to the first zero byte; an unterminated name hashes
seeded page noise into the wrong bucket). The predecessor's fixture
wrote 7-byte names: only their seed 3 (page byte 7 = 00) could reach the
predicted bucket; their pass verdicts are unaffected because
oracle==lifted holds for any bucket walked.

Honest limitations: isolated bodies under the harness stub policy — the
allocator and file-load callees are pinned EAX-only stubs, memset is a
no-op stub modeled by the pre-zeroed header overlay (the built table's
non-loader bytes are modeled zeros, not run-written bytes), and the /GS
security-check tail call ends the run on both sides. Not boot/gameplay
evidence; no boot was run. Denominator: 2 loader-chain functions, not a
module claim.

## PROPOSALS

1. docs/fleet/FLEET_WAVE44.md bench roster: mark #44 landed (loader
   data-driven tier proven; REAL layout find: 64/256 packed alignment;
   lookup re-run on the loader-built table).
2. tools/recomp/difftest/run.py owner (no edit made): reports record
   verdicts + aggregate stub_hits but not per-seed final EAX or the
   cases sha256 in meta (the predecessor's PROPOSAL 2 stands); my lane
   needed a separate oracle re-run to pin return values — first-class
   per-seed return-value recording would let future data-driven lanes
   assert semantic predictions from report.json alone.
3. runtime/src/animdata.c owner (documentation only): none needed — the
   landed parser's model matches the real loader's build exactly at the
   field level (counts, offsets, record identity); the loader adds no
   transform beyond the packed index+defaults header.

## NEXT

Natural follow-ons: (a) retire the mirrored table entirely — re-run the
remaining consumer set (wrapper 0x66a9b0, query 0x66aa80, gate 0x62a710)
against the LOADER-BUILT table with the real-layout record VAs (the
recipe is this lane's, one fixture change each); (b) the unit-cache chain
0x620f00 caching a real loader-built record pointer (+0x50) with
callee-contract modeling (predecessor PROPOSAL 4); (c) a boot-adjacent
confirmation that DATATBLS init 0x619300 consumes exactly this table —
boot lane sovereign, out of scope here.
