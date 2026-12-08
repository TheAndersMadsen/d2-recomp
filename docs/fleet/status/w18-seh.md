# w18-seh — terminal handoff (2026-10-07)

STATUS: done for bounded descriptor-stability hardening; full guest SEH/native
resume remains unsupported and integration is partial. No active compiler.
Read FLEET.md, fleet/README.md, FLEET_WAVE18.md, w13-seh and w16-seh-review
status/outbox, independent review, w12 ownership objections, SEH notes and
original lifter proposal. Preserved inherited dirt. No git writes, delegation,
installations, canonical build, boot or unowned writes.

## FILES / READY TO COMMIT — exact list

- runtime/src/seh.c
- runtime/include/d2r/seh.h
- runtime/src/seh_test.c
- docs/fleet/status/w18-seh.md
- docs/fleet/outbox/w18-seh.md

These runtime files include inherited w12/w13 work and were already untracked.
The wave18 delta is retained against exact pre-edit copies in the private run.
No prior-owner documentation is included in this READY list.

## Change and demonstrated regression

Dispatch now snapshots the chain descriptor and compares all five fields after
a successful handler return, before reusing its head address or flags. Any edit
returns STATE_CHANGED, suppressing further handlers and resume; edits remain
visible. Callback failure retains priority. Field comparisons avoid C padding.

The authored regression clears NONCONTINUABLE in the adapter and requests
ContinueExecution. The inherited implementation fails the new STATE_CHANGED
assertion under both compilers. Additional cases cover each descriptor field,
ContinueSearch/ContinueExecution, unchanged guest head and failure precedence,
on flat memory and a reserved arena. The inaccessible replacement head checks
that descriptor validation precedes guest-memory rereads.

This extends defensive validation beyond the old contract, which explicitly
required a stable descriptor. It is not a claim that w16 missed a defect under
its documented preconditions. Unordered registration chains remain supported:
the existing documentation explicitly permits them. No stricter order check
was published. Scope-index ordering is also unchanged.

## VERIFY — executed commands and real outputs

```sh
nice -n 10 python3 build/w18-seh/verify.py
python3 tools/repo_guard.py tree
git diff --check -- runtime/src/seh.c runtime/include/d2r/seh.h runtime/src/seh_test.c
```

Retained evidence: `build/w18-seh/run-jewmw9n3/verification.json` records all
compiler/run commands, exact source SHA256 manifests, return codes and logs.
Before/snapshot trees preserve frozen dependencies and pre-fix sources. Each
compiler ran sequentially at inherited nice10 with C11, -O1 -Wall -Wextra
-Werror. Sanitizers add -fsanitize=address,undefined,
-fno-sanitize-recover=all and -fno-omit-frame-pointer. Draft C passed both
compilers before promotion into runtime. No broad make gate was duplicated.

Real pre-fix output (expected assertion termination; core dumps disabled):

```text
gcc-before-build: PASS
gcc-before-regression: gcc-before: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w18-seh/run-jewmw9n3/snapshot/runtime/src/seh_test.c:275: chain_suite: Assertion `dispatch(&f) == D2R_SEH_STATE_CHANGED' failed.
clang-before-build: PASS
clang-before-regression: clang-before: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w18-seh/run-jewmw9n3/snapshot/runtime/src/seh_test.c:275: void chain_suite(d2r_memory *): Assertion `dispatch(&f) == D2R_SEH_STATE_CHANGED' failed.
```

Each of GCC/Clang normal/sanitized produced these exact suite outputs (eight
successful executions total; every compile passed without warnings):

```text
runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; chain search, disposition/resume gates, malformed chain, mutation, descriptor stability; flat + arena)
seh contract: PASS (flat + arena; opaque context/owner rejection seam; nonreturning callback; mutation gates; cleanup retirement)
live input drift since start: []
evidence: build/w18-seh/run-jewmw9n3
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The diff whitespace command exited zero with no output (owned runtime files
are untracked, so snapshot comparisons and the explicit file check matter).
Publication checked original owned files against the frozen pre-edit copies
before copying, then every live input against the tested snapshot:

```text
published: runtime/src/seh.c, runtime/include/d2r/seh.h, runtime/src/seh_test.c
live snapshot drift: []
```

`publication.json` retains this equality result. Current source drift at
publication is empty for all six frozen inputs, including address_space.c/.h
and the independent contract test. This says nothing about unrelated live-tree
changes. The private verifier now creates a fresh recheck directory on each
rerun and checks live files against the retained tested snapshot; the same
command above is the focused rerun command. Aggregate checks belong to
w18-build/root. There is no new test target: cases extend existing seh_test.c.

## PROPOSALS / NEXT / limitations

See own outbox for documentation clarification and remaining integration work.
No production context identity, CPU/FS/register restoration, live landing pad,
interior target validation or abandoned-host-bookkeeping implementation was
added. Descriptor lifetime and serialized access remain caller obligations;
transient edits restored before callback return are not detected. Opaque
context checks in the independent suite remain test adapter logic only.
Resume-return still produces RESUME_RETURNED, never success. Nested/collided
handling and unsupported flags retain explicit errors. No Windows ABI,
fault/RaiseException wiring, real guest exception, Apple-device, gameplay or
full integration claim. This is not evidence of fixing the current D2.LNG
resource-loading boot failure.

NEXT: CPU/lifter/adapter owner implements exact saved-context destination
identity and live transfer, tested for child/recursive owners, foreign CPUs,
stale/missing pads, missing interior targets, restoration and abandoned-call
nonexecution. Root should integrate the bounded helper delta separately.
