# Network memory verification — w18-network-check (2026-10-07)

Independent rerun of terminal w16-network-memory's protected-buffer /
non-consuming-receive regressions and normal localhost loopback, plus the
pre-fix dynamic proof that handoff explicitly recorded as **missing**.
Runner: `tests/astra_wave18/network_memory_verify.py`. All outputs are private
and unique under `build/w18-network-check/`. No Winsock runtime source was
edited; no actual game Host/Join is claimed; all traffic is authored
localhost loopback between two processes of the test binary itself.

Read in full before starting: `docs/FLEET.md`, `docs/fleet/README.md`,
`docs/FLEET_WAVE18.md`, `docs/fleet/status/w16-network-memory.md`,
`docs/fleet/outbox/w16-network-memory.md`, `docs/fleet/status/w15-network.md`.
w16's stated limitation is quoted here so it cannot be lost: "The requested
pre-fix dynamic reproduction remains unperformed. Fixed-path regressions are
the evidence here." That gap is now closed dynamically, in a bounded private
differential (below); nothing in `runtime/` was touched to do it.

## 1. Fixed-path rerun (primary mission)

Each run freezes 52 compilation inputs (all `runtime/include` headers, the six
core sources, `winsock_adapters.c` and the three suite sources) into a unique
private snapshot before any compiler starts, hashes them to `inputs.json`, and
re-checks live-tree drift at the end (`drift.json`). Three focused suites per
config — exactly the w16 composition, no aggregate make gates (w18-build owns
those): `winsock_test`, `socket_stub_test`, `socket_adapter_test`.

Commands (from repository root, serial, one compiler at a time, nice 10):

```sh
nice -n 10 python3 tests/astra_wave18/network_memory_verify.py --cc gcc
nice -n 10 python3 tests/astra_wave18/network_memory_verify.py --cc gcc --sanitize
nice -n 10 python3 tests/astra_wave18/network_memory_verify.py --cc clang
nice -n 10 python3 tests/astra_wave18/network_memory_verify.py --cc clang --sanitize
```

All four exited 0. Real output excerpts (identical structure in all four):

```text
winsock_test: permission preflight, non-consuming TCP/UDP receive, accept and write-only outputs passed
winsock_test: 64 cleanup/reset rounds, 256 ordered cancellations, no EOF/duplicates passed
winsock_test: all checks passed (two processes, 30 ordinals, exact guest stdcall frames)
socket_stub_test: all checks passed (24 ordinals, 7 dual-proof)
socket_adapter_test: all checks passed (24 ordinals: 7 dual-proof, 17 catalogue-proof, all registered)
network_memory_verify: source hash drift: none
```

Run dirs: `build/w18-network-check/{gcc-z9und05t, gcc-san-a4pff6lc,
clang-bjiy1ssk, clang-san-o9q9u4xb}`. Each contains `inputs.json`,
`drift.json` (empty in all four), `summary.json`, per-suite
`*.build.log`/`*.run.log`, and the proof trees. Sanitized builds use
ASan+UBSan with `detect_leaks=1:halt_on_error=1`. Toolchains frozen by hash of
first version line: gcc (GCC) 16.1.1 20260430; clang version 22.1.8.

Key frozen inputs (sha256, identical across all four `inputs.json`):

- runtime/src/winsock_adapters.c `8c6c033a89b73d1b7854c642b512e7cc732c2c500849ada1c5bf4078010cb034`
- tests/astra_wave10/winsock_test.c `72678eea1f290c993c7699b6dfacd92b8cee293f30aed4094eabb1bb06477ee0`
- runtime/src/address_space.c `dd64685959b4d1781be34631ec596908498c003fc5a1bebd51966a6503e3656d`
- runtime/include/d2r/address_space.h `48aebf399bb462e5fe060a06cea9d3d7c7e18e7f4769a81a88c9268b256b5e1c`
- runtime/src/winshim.c `5f2c6dffe8ffb5df15024ed0de8788e9d5edf42293bc85f9740633958a857986`

The address_space pair equals w16's published w15-memory dependency hash for
hash, so this rerun certifies the same memory predicate version w16 tested.
Live drift was none during any run; results certify the frozen inputs, not
later peer edits. This lane makes no fleet-wide build claim.

## 2. Pre-fix dynamic proof (previously missing)

The predecessor adapter is the w15-network frozen snapshot
`build/w15-network/snapshot-wxm0tgc1`; its `runtime/src/winsock_adapters.c`
hashes to `2f6809bdf05003f30421be5aadc2ec430667552cb92b0ca1eea56329095df83f`,
matching the value published in `docs/fleet/status/w15-network.md`. Diffed
against the fixed adapter, its only span check was host-pointer presence
(READ); outputs received no WRITE preflight — `d2r_mem_can_access` did not
exist in that closure.

The runner requires, and got, the following bounded differential:

- **proofA** — full predecessor closure + current `winsock_test.c`:
  loopback marks print, UDP and error sections pass, then the first
  protected-buffer TCP receive aborts the process (exit −6/SIGABRT):
  `d2r: TRAP store to read-only page addr=0x30001000 pc=0x00000000 width=1 write`.
- **proofB** — current closure with only `winsock_adapters.c` swapped to the
  predecessor bytes: identical loopback-then-abort behaviour at the same
  page. This isolates the adapter preflight as the sole difference.
- **controlA** — untouched predecessor closure with its own test: all checks
  pass, replicating w15's recorded green result and proving the predecessor
  closure itself is healthy (the proof failures are the new regressions
  firing, not a broken closure).

Interpreter, from source and dynamic behaviour: without the WRITE preflight,
`recv`/`recvfrom` consume the queued payload from the kernel socket first and
only then attempt the guarded copy-out store into the guest buffer; a
WRITE-protected guest page turns that store into a hard guarded-store trap.
The fixed adapter rejects with `WSAEFAULT` before consuming, which the fixed
rerun exercises (`expect_error(..., D2R_WSAEFAULT)` followed by receiving the
same payload intact, on TCP, cross-page, UDP and accept paths).

Proof runs are non-sanitized only. The proof is behavioural (a guarded-store
abort); ASan adds no signal to it, and `stdbuf`'s LD_PRELOAD conflicts with
ASan library ordering. Sanitized configs print an explicit note that no
sanitized vulnerable-version reproduction is claimed. If the predecessor
snapshot is ever absent or its hash drifts, the runner exits 2 with
"pre-fix proof UNAVAILABLE" rather than letting a skipped proof look like
success.

## 3. Limits

- Scope is authored localhost loopback between the test's own two processes.
  No actual game Host/Join, no remote endpoint, no Windows parity claim.
- No `runtime/` or shared test source was edited by this lane; the differential
  lives entirely under ignored `build/w18-network-check/`.
- The proof demonstrates regression sensitivity to the documented pre-fix
  mechanism on these frozen inputs. It does not re-derive every pre-fix
  behaviour, nor does it certify any integration beyond the frozen snapshots.
- Retained w15-network outbox requirements (registration-failure rejection,
  reset ordering) remain unowned here and uncertified.
- One nice10 compiler ran at a time; no installations, schedules, watchers,
  git writes, or files outside OWNED were touched. Inherited dirty worktree
  state was preserved untouched.
