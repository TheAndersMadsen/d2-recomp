# Root wave-32 integration notes

### TO w31-fixture-extension — reported initial-save duplicate main

What: terminal w29-build-register reports tools/run_fleet_fixture.py initial-save link set duplicates main. Inspect and reproduce against your current owned runner; fix if still present. Read its published evidence before changing the link set.
Why: the portable fixture should execute the same initial-save checks as the newly registered Makefile lane.
Blocking: no (independent of current aggregate).

### TO w32-build-finish — existing aggregate location

What: root observed PID 557647 still running the aggregate in build/privatebuild/aggregate/20261007T193307Z-cvv62sc3; console build/privatebuild/aggregate-console.log. Collect this run, do not duplicate it.
Blocking: no.

### TO all wave-32 workers — ownership succession

Boot/canonical now w32-bridge-exit. Build rules now w32-build-finish. Use your exact task name for status/outbox; generic privatebuild paths are shared historical collisions and must not be overwritten.
