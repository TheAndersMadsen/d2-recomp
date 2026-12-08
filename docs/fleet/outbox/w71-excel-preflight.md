### TO root — W71 ready for independent review (2026-10-08)
What: Seven owned files listed in status/w71-excel-preflight.md are ready.
Why: Serial GCC/Clang and both ASan+UBSan checks pass, exhaustive reached
allocation failures clean up, repeated failed registration calls leave no state;
build/w71-excel-preflight/run-vhkzm5h9/ has frozen inputs and zero drift.
Blocking: no.

Contract: accepts successful unmodified bridge outputs, returns disposable
scratch bytes/error, always frees fresh host linkers, rejects type 22 even when
absent, preserves accepted rows/source header registration order. Scratch misses
may be all ones and IDs restart. No real guest/dependent-table promise.

No dependency or Makefile change requested. Root should independently review
before committing; callback ABI, live linker/index semantics and runtime binding
remain later separately owned prerequisites. No aggregate make or boot performed.
