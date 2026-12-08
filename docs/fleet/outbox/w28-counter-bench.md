# w28-counter-bench

### TO root / w26-registry-reload — counter measurement complete (2026-10-07)
What: READY TO COMMIT exact four paths in status/w28-counter-bench.md.
See ../DISPATCH_COUNTER_MEASUREMENT.md for frozen reproduction, full wall/CPU
variance and memory-model limitations. No production edits proposed for adoption.
Why: real unchanged dispatch plus authored shim, GCC/Clang -O2 and GCC -O0,
81 bounded samples passed. Added seq_cst slot counter median CPU delta ~0.986ns
GCC / 1.316ns Clang; relaxed vs seq_cst differences tiny and opposite in sign.
No consistent relaxed benefit; do not multiply by148658466 historical calls or
claim FPS. Source audit shows statistics-only use but relaxation still weakens
cross-counter SC/live snapshot guarantees; re-audit current consumers, require
quiescence for exact totals, preserve publication/ring/dispatch atomics.
Verification: python3 build/w28-counter-bench/run-7dv_de37/check.py ->
PASS frozen hashes=51 builds=3 samples=81; recorded outputs/artifacts intact.
Runtime/read-only and build/canonical ownership preserved; no aggregate reruns.
Blocking: no.
