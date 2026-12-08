# ANIMDATA_LOADER_DATADRIVEN — the table built THROUGH the real 1.14d loader

Lane glm2-animdata-loader-datadriven (wave 44 bench #44), successor to
ANIMDATA_CONSUMER_DIFFTEST's data-driven tier: that tier overlaid a
MIRRORED table (records rebuilt into 16-byte-aligned bucket areas); this
lane builds the table with the REAL loader body under the differential
harness and closes the last mirror-vs-real gap in the consumer chain.

## The real loader (read off the sandbox disassembly)

0x66a770 (185 B, thiscall): alloc(0x4a4) via 0x40b430 (fastcall
edx=size; pinned to TABLE_VA 0xc000000); memset(table,0,0x4a4) via CRT
0x681ef0 (a no-op stub — the stub policy cannot write memory — modeled by
pre-zeroing the header page in the case); sprintf(buf,"%s\AnimData.d2",
"DATA\GLOBAL") through import sentinel 0xfe001110; then 0x517079 pinned
to FILEBUF_VA 0xc400000 holding the REAL data\global\AnimData.d2 bytes
(the helper loads the file VERBATIM and returns the buffer; sha256
61aa9cd015e470b8…, 411,104 bytes, 2,563 records). The body then writes
table->raw = buffer and walks the buffer: bucket[b] = buffer + file
offset of block b (area_{b+1} = area_b + 4 + 160*count_b — PACKED, no
alignment), then the default record 0x800/0x100 at +0x40c/+0x410 and the
/GS tail call 0x681a48. No record bytes are ever copied: the bucket
pointers index the file image directly.

## REAL FIND — the mirrored builder's layout is not the loader's

off_b = 4b + 160*sum(counts) == 4b (mod 16), so exactly 64/256 bucket
areas are 16-aligned in the loader-built table; the predecessor's
mirrored builder 16-aligned all 256. Record CONTENT is identical (the
records ARE the file bytes), but every record VA in blocks b != 0
(mod 4) differs between the two models. The predecessor's consumer
verdicts are unaffected — their stub pins carried the mirrored VAs they
exercised, and lookup semantics are VA-independent.

## Result — built table verified, then the lookup re-run ON it

| check | result |
|---|---|
| ld-66a770 difftest, 4 seeds x 3 runs | all pass, reruns identical |
| oracle loader call log | alloc, memset, sprintf-sentinel, 0x517079, securchk — exact order |
| header write events | 259 = 1 raw + 256 bucket ptrs + 2 defaults (write-set exact) |
| built header vs builder model | byte-exact (sha 28976ce0…) |
| 256 bucket pointers vs parser model | 256/256 == FILEBUF_VA + packed offset |
| parser triple: C (gcc AND clang) / Python / builder | counts, offsets, total 2563, first-match picks agree |
| ld-66a8f0-built (0x66a8f0 ON the built table, 4 names x 3) | all pass, reruns identical |
| oracle lookup EAX vs predictions | dup first-match 0xc45bec8 (speed 256), unique 0xc400004, lowercase same VA, miss 0 |

Fixture subtlety found BY the EAX pinning: the query name overlay must be
NUL-terminated — the in-body hash/strlen walks to the first zero byte, so
an unterminated name hashes seeded page noise into the wrong bucket (the
predecessor's fixture wrote 7 bytes; with page byte 7 = 8d/20/ff/00 on
seeds 0-3 only seed 3 could reach the predicted bucket; their pass
verdicts are unaffected — oracle==lifted holds for any bucket walked).

Honest scope: isolated bodies under the harness stub policy — allocator
and file-load callees are pinned EAX-only stubs, memset is modeled by the
case overlay, the security-check tail call ends the run (noreturn-side
agreement); not boot/gameplay evidence. Reproduce:
build/glm2-animdata-loader-datadriven/ — sandbox reflink sha
631066c1649c4ea9…, six run.py runs via ld_runs.sh, fixtures via
tests/glm_wave2/animdata_loader_datadriven_test.py --emit-fixtures, the
oracle extraction via --extract (build/venv/bin/python), prepared inputs
reused READ-ONLY from the predecessor lane (sha-pinned in the test).
Suite/gates green at landing.
