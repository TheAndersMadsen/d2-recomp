# W79 independent review of the W77 Excel guest callback bridge

Verdict: **ACCEPT**, hash-bound to the inputs below, for the documented standalone,
UNINSTALLED bounded API. No concrete blocker or required production fix found.
This is source/contract review plus authored-fixture verification; it does not
claim actual game ABI correctness, live-image validation, dynamic equivalence,
record/index equivalence, or readiness to install the bridge in the runtime.

Read `docs/FLEET.md` and `docs/fleet/README.md`. Reviewed W77 header/source,
report, both authored test files, and the relevant CPU/session, dispatch,
address-space and Excel compiler source/header contracts. Sessions are defined
in cpu.c/cpu.h, not a separate guest_session module. No nested agents, git writes,
production edits, real game execution, PE input, binary analysis, new exports,
worker lifecycle or terminal-arena work. Narrow serial checks supersede fleet
aggregate builds. Only W79-owned documentation and private evidence were written.

## Frozen identity

Evidence directory: `build/w79-excel-callback-review/`.
`inputs.json` freezes 20 files: the 17-file W77 test/recipe/production closure,
plus W77's report and both fleet instruction files. `frozen/` holds their bytes.
The complete dependency hash list is in that manifest.

- Inputs manifest SHA256: `83fc0dd4556296fac82e730c4e0ea008cf28a486f3dd95b5a1e8d8d6da0fc101`
- Evidence manifest SHA256: `c38585dc1a3a4676fba1b6b23c9109a0f30b8d8dc1560ccf18b2343b04f8dce6`
- `runtime/include/d2r/excel_guest_callbacks.h`: `04ed86520445d313a5477e91f3714a63ccfbce54bddfd97e228d40465991fab5`
- `runtime/src/excel_guest_callbacks.c`: `2fd6ac0654604193483ba969af650c910758d27c5f8c5c9d4a84df14742f205d`
- `tests/astra_wave77/excel_guest_callbacks_test.c`: `819bea014b107dbcc9e8638276e2472e83bc8d381fe1a94133f7f4eea6814d35`
- `tests/astra_wave77/excel_guest_callbacks_recipe.py`: `6060d6b12d3de1a74ef2ca383389a090f5980caf8560c258fb9281a963bced9d`
- `docs/fleet/W77_EXCEL_GUEST_CALLBACKS.md`: `5d2b6c51c61e097fb0139f61745d783fca3c2af960ddb34b2914d4560c9aa00d`

Acceptance does not transfer automatically to changed inputs. Live/frozen drift
was zero after the tests and again during final verification.

## Contract findings

1. The descriptor gates admit exactly register type10/offset0/packed-slot,
   register type17/offset0/string-slot, and resolve type13/offset2/packed-slot,
   with zero auxiliary. Type10 verifies the compiler's padded/truncated LE code
   and keeps that value. Its stack arguments are object/code; type13 uses
   object/code/1. Type17 sets ECX to the object and EDX to guest scratch with no
   stack arguments. Dispatch pushes the return sentinel. The intended cleanups
   are RET8, RET, RET12 respectively. Registration row and name are deliberately
   not provenance checks; this is not full-schema validation.
2. The selected slot is checked/read on every invocation, after validating
   descriptor, target, frame and relevant permissions. No object pointer is
   cached across calls. The object check covers a nonzero 16-byte RW header
   and its overlaps with both slots, borrowed scratch and the entire declared
   stack. It cannot establish object family, allocation extent, initialization,
   backing-tree validity or liveness. Those are explicitly upstream obligations.
3. Creation copies configuration, checks slot/scratch accessibility and fixed
   overlaps, and allocates only host context. Integer overlap arithmetic widens
   to 64 bits; memory predicates enforce range/permission boundaries. Per-call
   ESP tests avoid unsigned underflow before checking the full sentinel/argument
   frame. Equality with stack_high is valid for a downward-growing empty frame;
   the pushed bytes lie below the exclusive high endpoint. Whole-closure stack
   capacity remains caller-certified. Scratch size includes NUL; overlong type17
   strings fail before writes. Scratch is not restored/erased. All guest scratch
   and slot values passed to guest code are uint32_t guest addresses: there is
   no conversion of a host cell/context/value pointer into guest registers or
   stack arguments. Full backing-store disjointness and synchronous consumption
   are required because header overlap checks cannot prove either.
4. Every dispatched ordinary outcome restores all D2R_REG_FILE_SIZE (8192)
   register bytes, not merely general registers. Dispatch restores current-CPU
   nesting and ESP; session stop state lies outside the register file. The
   bridge preserves that stop and does not infer it from EAX. Same-current-CPU
   nesting is supported; a different current CPU is rejected before dispatch.
   CPU memory/session identity and dispatcher memory identity are rechecked.
5. Failures latch; rejected calls do not publish value or dispatch again.
   entered becomes true before attempting dispatch and remains conservative
   even for lookup. Same-context reentry rejects the inner call and poisons the
   outer publication; a dispatched STOPPED outcome dominates reentry status.
   Guest mutations are intentionally retained. A fresh context does not grant
   permission to replay against partially mutated objects. No reset or rollback
   is promised. A previously latched failure is returned immediately; later
   stop state remains independently available from the shared session.
6. Type17/13 publish EAX only following successful ordinary return and an
   unpoisoned bridge status, including UINT32_MAX as a valid result. Host output
   must meet the documented nonaliasing precondition. The compiler zeroes output
   on entry, frees its private partial bin on callback failure, and transfers
   malloc ownership only on success. Its callback side effects are not rolled
   back. Bridge table/context lifetime is borrowed until quiescent destruction;
   destruction frees no guest object, stack, scratch, CPU, session or arena.

## Explicit judgment of limitations

- **Final callee ESP hidden by dispatch: accepted limitation.**
  d2r_call_guest_ex restores ESP before checking the sentinel and returns no
  final-ESP diagnostic. A wrong cleanup that nevertheless reaches the sentinel
  cannot be detected here. W77 explicitly says so; authored entry-layout/RET
  fixtures do not validate an actual image's ABI. No dispatcher change is
  required to accept this API under its upstream ABI-validation requirement.
- **Fatal traps and ordinary unwind only: accepted limitation.** Target
  admission and bad sentinel paths can trap. Returning trap hooks could let the
  underlying dispatcher appear to return successfully; nonlocal escape could
  bypass bridge register restoration/active clearing. Both are explicitly
  excluded, as are cancellation and pthread_exit through the bridge. The bridge
  claims no recovery and installs no trap hook. This review does not test or
  certify recovery after those excluded paths.
- **External single-thread serialization: accepted precondition.** The context
  is not thread-safe, permission checks do not pin mappings, and identity checks
  cannot detect destroy/reallocate ABA. Resource lifetimes, frozen dispatch
  closure, immutable bindings while active, and exclusion of other contexts'
  nested compilation on the same resources are required. No concurrent safety
  or worker-lifecycle extension is needed for this bounded acceptance.
- **Image/full-schema/origin/lifetime validation upstream: accepted division.**
  Targets/certificates are capability declarations, not image evidence. Header
  accessibility is not object validation; valid individual descriptors do not
  establish a valid whole driver/schema. A later malformed field could fail
  after earlier mutations. The owner must preflight before registration and
  clean up after failure. W77 describes these obligations without promising
  automatic validation or transactional rollback.
- **No installed runtime: accepted scope.** Inspection found no bridge callers
  outside its source/header and W77 tests, and no build-system registration.
  Configuration has no image-address defaults. Acceptance authorizes no image
  activation, runtime wiring or engine-equivalence claim. Compiling PE/winshim
  dependency sources for linkage does not execute a PE or test worker behavior.

No contradiction was found between those documented restrictions and the
implementation's behavior within them. No required minimal fix is proposed.

## Independent verification

The author reports its four-config matrix passing; root is independently running
that matrix. W79 did not rerun or rely solely on the author's main. Private
`edges.c` includes the frozen authored fixture with its main renamed, reusing
arena/CPU setup and guest bodies while running only newly written W79 cases.
This is supplemental boundary coverage, not an independently implemented engine
or ABI oracle. Production CPU/dispatch/memory/compiler code is linked unchanged.

Command, run from repository root:

```sh
nice -n 10 python3 build/w79-excel-callback-review/run_edges.py
```

Exit 0. Serial GCC and Clang builds each passed ordinary and ASan+UBSan variants,
C11 `-O1 -g -Wall -Wextra -Werror`; no skips. Every child command uses nice 10;
compile bounds are 90 seconds, execution bounds 20 seconds, version queries
10 seconds. Exact argv, compiler versions, exit statuses and stdout/stderr are
in `commands.json`. No sanitizer diagnostics occurred. Each configuration
printed the following exact lines:

```text
PASS W79: all three exact minimum frames, one-byte shortages without writes, exclusive stack-high ESP
PASS W79: scratch sizes 1 and 65536, full high-bit byte copy and NUL, oversized refusal before overwrite
PASS W79: one-byte partial header overlaps rejected, exact disjoint adjacency accepted
PASS W79: foreign current CPU preserved and rejected, changed memory identity, sticky failure after binding repair
PASS W79: copied config, NULL descriptor/output, live null slot then repair cannot replay
PASS W79: independent bounded callback review edges (authored fixtures only)
```

Final runner line:

```text
FROZEN: 20 inputs; live drift 0 ; frozen drift 0
```

An initial GCC run passed the frame cases, then failed the private fixture's
attempt to map beyond the legacy 64 KiB arena limit. Evidence is retained in
`initial-fixture-failure.json` (`FAIL 38: !d2r_mem_map(...)`). The fixture was
corrected to create a 128 KiB arena for the maximum-scratch case. Production and
frozen inputs were unchanged; the complete four-config run above then passed.

Final evidence verification command:

```sh
nice -n 10 python3 build/w79-excel-callback-review/verify.py
```

Exit 0; exact output:

```text
PASS W79: 20 live/frozen inputs unchanged; evidence hashes intact; 4 independent edge configurations passed
INPUTS_SHA256=83fc0dd4556296fac82e730c4e0ea008cf28a486f3dd95b5a1e8d8d6da0fc101
EVIDENCE_SHA256=c38585dc1a3a4676fba1b6b23c9109a0f30b8d8dc1560ccf18b2343b04f8dce6
```

Repository guard command:

```sh
nice -n 10 python3 tools/repo_guard.py tree
```

Exit 0; exact output:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Next: root can combine this hash-bound review with its independent W77 matrix
and decide standalone acceptance. Installation/integration remains separate.
