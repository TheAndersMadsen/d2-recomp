# W78 Excel compiler routing candidate

Status: source-generation candidate complete and default-off; production
compile/archive, proof and cooperative admission remain blocked. No real game
invocation or installed wrapper. No dependency on W77's unfinished callback API.

## Binding and scope

Grounded in committed `60335ed:docs/fleet/W76_EXCEL_IMAGE_BINDING.md` and W55's
loader plan. The only supported identity is 1.14b Game.exe SHA256
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`, compiler
`0x006BEE20`. W55's 1.14d addresses must not be substituted. No new binary,
decompilation, retained export, or real game input was inspected or executed.

`tools/recomp/build_game.py` adds `--excel-wrapper-source PATH`, usable only
with `--lift-only`, the matching image, and a fresh ignored output
directory. The normal CLI has no image-pin override. It checks the image before
loading P-code and checks it again at the generation boundary. Opt-in requires
a unique lifted compiler body, no alternate entries into it, no CRT overrides,
and no compiler lift traps or outgoing fallout edges. Duplicate generated/native
entry rejection remains unchanged. Supplement-manifest composition is rejected
for this candidate; its snapshot/fresh-directory contract is not integrated.

No installation command for the real game is supplied or was run. Reproduce
only the authored regressions below. A future production wrapper is not provided.

## Explicit external wrapper and link contract

All three symbols take `d2r_cpu *` and return C `void`:

- `f_006bee20` remains the single public generated compiler entry. Existing
  lifted direct calls and the address `0x006BEE20` in `g_d2r_targets` keep this
  symbol. Its generated trampoline checks guest stop, rejects any non-null
  cooperative session, and calls `d2r_excel_game_compile`.
- The external source must define exactly one `d2r_excel_game_compile` and
  include generated `game_protos.h`. It must not define the public entry,
  original symbol, target table, or certificates. It owns the handled/fallback
  decision; there is no predicate ABI, weak symbol, runtime registration,
  generic override map or automatic link fallback.
- `d2r_excel_original_006bee20` is the unchanged lifted compiler body under a
  separate name. The generator changes only its definition, never call sites.
  It has a prototype but no second target-table entry. The wrapper calls this
  symbol directly on fallback, never the public entry or address dispatcher.
  Actual calls emitted inside the original body retain their normal routing.

The source is copied byte-for-byte to `src/excel_wrapper.c`. Generation returns
that source and `src/excel_routing.c` in the normal source list. A manual fixture
link includes those, the normal generated shards/table/contracts, and the
existing runtime CPU/address-space implementations. Omission of the wrapper
implementation leaves a normal unresolved external symbol; it does not silently
select the original body. Only authored fixture links were performed here.
External wrapper includes/dependencies remain the external owner's responsibility;
the candidate manifest is source identity, not a transitive dependency audit.

W76's compiler guest ABI has parsed/schema/destination/count/stride at entry
ESP +4/+8/+12/+16/+20. The selected branch must perform the guest return exactly
once (RET20: ESP advances 24 including the return address); EAX is not a specified
compiler result. Preserve the guest callee-saved registers. Fallback must receive
the original CPU/stack/memory state before native side effects. The trampoline
performs no return cleanup. The authored fixture simulates these stack effects;
it is not proof of the original compiler's semantics.

The future wrapper must implement W55's verified driver-origin and exact-schema
restrictions, including W76 return addresses `0x006116AA` / `0x006117F3`, allowed
stride-4 monmode registration and stride-6 monseq descriptors, guest slot
lifetimes, preflight and destination requirements. Other direct callers and the
stride-52 monmode schema retain original fallback. After callbacks have mutated
guest objects, errors must stop/propagate to the owner, never retry through the
original and duplicate registration. This lane does not implement those runtime
requirements. W77's standalone callback bridge supplies neither this wrapper nor
its ownership/admission contract.

## Certificate/proof blocker and fail-closed behavior

Current native audit declarations cover build-owned thunk bodies. The cooperative
catalogue maps an entry to a single function pointer; it does not express the
external wrapper's complete callback/dependency closure together with the renamed
original compiler body and its admission obligations. Source renaming under an
existing certificate would misrepresent that capability.

Consequently opt-in rejects cooperative certificates, native audit declarations,
legacy proof, proof-only, oracle-run, and normal compilation/archive requests.
No replacement certificate is emitted. Public trampoline rejection of a non-null
session is also tested, even with a fixture-created public-entry certificate.
Default builds/proof cannot reuse a directory marked `excel_routing.json`;
`run_proof` itself invalidates an old result and rejects such a directory before
any subprocess. No existing hash, audit, certificate collector or closure gate
was relaxed.

An owner-reviewed wrapper/fallback certificate closure and proof contract is the
exact prerequisite to enable compilation/admission. It must cover wrapper code,
transitive callees/callbacks, preserved original body, guest stop propagation,
state restoration and runtime ownership. End-to-end destination/index equivalence,
repeat passes and teardown remain separate W55 acceptance work. Do not remove
these rejections merely because W77's callback bridge becomes available.

## Identity and verification

`excel_routing.json` records the fixed image/address/symbol contract and SHA256
of every generated C source plus `game_protos.h`, including the external wrapper
snapshot. It has no timestamps or absolute paths, so repeated authored generation
is byte-identical. Wrapper byte changes change the manifest. The normal build
report binds this manifest into existing provenance. Default generated sources
and cooperative certificates match builder revision `60335ed` byte-for-byte;
build-report tool hashes naturally change with this implementation.

Commands, strictly serial, all compiler children inherit nice 10:

```sh
nice -n 10 python3 -B tests/astra_wave78/test_excel_routing.py
nice -n 10 python3 -B tests/astra_wave78/run_generator_regressions.py
python3 -B tools/repo_guard.py tree
git diff --check -- tools/recomp/build_game.py
```

The first command uses private authored P-code/image identity fixtures. It
substitutes the pinned hash only inside the Python test process; the unmodified
production pin is independently asserted and rejects the authored image. It
covers CLI candidate generation without compiling, wrong image/configuration,
duplicate targets, unsupported body shapes, deterministic identity, unchanged
default sources/certificates, and guarded proof reuse. GCC and Clang each compile
with C11, `-O1 -Wall -Wextra -Werror`, then execute authored direct CALL, CALLIND
and explicit `d2r_dispatch` paths. Both handled and fallback branches visit the
wrapper once; fallback CPU state matches a separately invoked original body,
including ESP and preserved registers. No recursion or double return cleanup.

The second command freezes relevant existing generator/runtime test inputs under
`build/w78-excel-routing/existing-*/` with a hash manifest. It runs existing
`test_build_game.py`, wave41 certificate assembly and wave42 certificate review
with GCC and Clang, serially. Their own nested artifacts stay inside that private
snapshot; no shared `build/game` or other lane output is written. Full logs are
retained there. Top-level logs: `build/w78-excel-routing/routing.log` and
`build/w78-excel-routing/generator.log`.

No aggregate builds, game exports/rebuilds, engine run/boot, guest-world changes,
production runtime/CPU/dispatch/winshim/Makefile/CMake changes, git writes or nested
agents. This explicit narrow task supersedes fleet aggregate verification.

Actual verification output (full routing detail is in the retained log):

```text
Ran 6 tests in 1.012s
OK
gcc: PASS authored direct + CALLIND + dispatch: handled/fallback, CPU/ESP parity, no recursion, session rejected
clang: PASS authored direct + CALLIND + dispatch: handled/fallback, CPU/ESP parity, no recursion, session rejected
Evidence: build/w78-excel-routing/existing-j4zmb4l2
gcc tools/recomp/test_build_game.py: rc=0; Ran 26 tests in 2.902s; OK
gcc tests/astra_wave41/test_cooperative_certificates.py: rc=0; Ran 5 tests in 1.688s; OK
gcc tests/astra_wave42/test_certificate_review.py: rc=0; Ran 4 tests in 2.749s; OK
clang tools/recomp/test_build_game.py: rc=0; Ran 26 tests in 2.713s; OK
clang tests/astra_wave41/test_cooperative_certificates.py: rc=0; Ran 5 tests in 1.731s; OK
clang tests/astra_wave42/test_certificate_review.py: rc=0; Ran 4 tests in 2.863s; OK
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check -- tools/recomp/build_game.py` returned 0 with no output.
