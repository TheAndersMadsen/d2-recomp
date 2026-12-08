# w18-network-check status

TASK: Independent rerun of terminal w16-network-memory protected-buffer /
non-consuming-receive regressions and normal localhost loopback under
GCC/Clang and ASan+UBSan in private outputs; closed the pre-fix dynamic proof
gap that handoff recorded as missing. No Winsock runtime edits; no game
Host/Join claims.

DONE (all verified, see docs/fleet/NETWORK_MEMORY_VERIFICATION.md):

- Owned runner `tests/astra_wave18/network_memory_verify.py`: freezes 52
  inputs into unique private snapshots under build/w18-network-check, builds
  the three focused socket suites (w16 composition, no aggregate gates), and
  re-checks live drift.
- Fixed path 4/4 green: gcc 16.1.1 and clang 22.1.8, normal + ASan+UBSan,
  3/3 suites each, source hash drift: none in all four runs.
- Pre-fix dynamic proof delivered (was missing in w16 handoff): predecessor
  adapter hash-verified 2f6809bd… against w15-network's published value.
  proofA (predecessor closure + current regressions) and proofB (current
  closure + predecessor adapter) both abort after loopback passed with
  "TRAP store to read-only page addr=0x30001000" on the first protected-buffer
  receive; controlA (untouched predecessor closure, own test) passes,
  replicating w15's green result.
- No files outside OWNED touched; inherited dirt preserved; repo_guard tree
  clean; py_compile clean.

LAST VERIFIED COMMANDS + KEY OUTPUT:

```sh
nice -n 10 python3 tests/astra_wave18/network_memory_verify.py --cc gcc        # exit 0
nice -n 10 python3 tests/astra_wave18/network_memory_verify.py --cc gcc --sanitize   # exit 0
nice -n 10 python3 tests/astra_wave18/network_memory_verify.py --cc clang      # exit 0
nice -n 10 python3 tests/astra_wave18/network_memory_verify.py --cc clang --sanitize # exit 0
```

```text
winsock_test: all checks passed (two processes, 30 ordinals, exact guest stdcall frames)
socket_stub_test: all checks passed (24 ordinals, 7 dual-proof)
socket_adapter_test: all checks passed (24 ordinals: 7 dual-proof, 17 catalogue-proof, all registered)
network_memory_verify: source hash drift: none
network_memory_verify: proofA-predecessor-closure-current-regressions: detected — loopback passed, then guarded-store abort writing a write-protected guest page
network_memory_verify: proofB-current-closure-predecessor-adapter: detected — loopback passed, then guarded-store abort writing a write-protected guest page
network_memory_verify: controlA-predecessor-closure-own-test: pass
```

Run dirs: build/w18-network-check/{gcc-z9und05t, gcc-san-a4pff6lc,
clang-bjiy1ssk, clang-san-o9q9u4xb} (inputs.json/drift.json/summary.json,
per-suite and per-proof logs; drift.json empty in all four).

READY TO COMMIT (exact files, all complete and green):

- tests/astra_wave18/network_memory_verify.py
- docs/fleet/NETWORK_MEMORY_VERIFICATION.md
- docs/fleet/status/w18-network-check.md
- docs/fleet/outbox/w18-network-check.md

build/w18-network-check/ is ignored private output and is not part of the
commit. Orchestrator re-verify: the four commands above (each exits 0; the
proofs are deterministic aborts on frozen inputs).

LIMITS: localhost authored loopback only; no actual game Host/Join; no
sanitized pre-fix reproduction claimed (proofs are non-sanitized behavioural
aborts); results certify the frozen inputs, not later peer edits; w18-build
owns any aggregate. Retained w15-network registration/teardown requirements
remain uncertified here.

NEXT: none required for this lane. If root integrates a newer memory
predicate or adapter, rerun the same four commands against a fresh frozen
closure; the proof snapshot default (build/w15-network/snapshot-wxm0tgc1)
must keep its published adapter hash.
