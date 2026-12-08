# w15-memory — DONE

Implemented additive `d2r_mem_can_access(const d2r_memory *, uint32_t addr,
uint32_t len, int prot)`. Checks exact bounds with 64-bit addition and every
4KiB guest page for all requested protection bits. No trap, allocation, guest
byte access, or permission mutation. Existing APIs retain their implementation
and behavior. NONE checks commitment; unknown bits and null/failed memory fail.
Empty ranges succeed within the exact limit without checking page commitment.
Flat storage supplies RW, never EXEC; arena EXEC is shadow metadata only.
Header documents external serialization through subsequent use: no memory pin
or asynchronous lifetime guarantee. WRITE-only pages need not be readable;
`host_ptr` continues to require READ.

Read complete w12-adapters status/outbox and wave10–13 adapter mission rows;
predecessor writable-preflight objection is addressed by the API, with consumer
adoption left to owners. No consumer edits. Existing self-test in address_space.c
adds failed-backend/nontrapping checks. No separate address_space_test.c exists
or was created; Makefile already builds the in-file self-test.

## READY TO COMMIT — exact files

- runtime/src/address_space.c
- runtime/include/d2r/address_space.h
- tests/astra_wave15/memory_access_test.c
- docs/fleet/status/w15-memory.md
- docs/fleet/outbox/w15-memory.md

## Verification actually run

Frozen source snapshot: `build/w15-memory/access-xmvf6lhh`.
Evidence: `build/w15-memory/access-xmvf6lhh/verify-jyfh_dvp/commands.log`.
Full input hashes: same directory's `sha256.json`; original input hashes:
snapshot `baseline.json`; published hashes: `published-sha256.json`.

Exact frozen rerun command (creates unique output directory):

```sh
python3 build/w15-memory/verify.py
```

Sequential `nice -n 10` GCC and Clang, C11/O1/Wall/Wextra/Werror. GCC additionally
ASan/UBSan with leak detection and halt-on-error. All three configurations ran
public tests, existing self-tests plus new failed-backend check, and existing
fault-injection suite for both 4096 and 16384 host-page settings. Actual output:

```text
memory_access: PASS (214 nontrapping queries)
runtime address_space: arena suite PASS
runtime address_space: boundary suite PASS
runtime address_space: PASS
address_space_failure PASS
address_space_failure PASS
frozen drift: zero
```

Each configuration printed those PASS lines; complete commands/output retained.
This Linux host has native 16384-byte pages; 4096 is explicitly a modeled
mprotect lane, not native 4KiB-kernel evidence. Existing fault cases cover
allocation, transient/persistent mprotect failure and terminal rollback state.
Public tests exhaust 7 committed masks × 8 requested masks on single-page,
cross-boundary and interior-page ranges, plus gaps, remaps, overflow, exact
legacy limits, zero lengths and unchanged host-pointer behavior.

Root can test the live public API with unique outputs:

```sh
O=$(mktemp -d build/w15-memory/root-XXXXXX)
for CC in gcc clang; do
  nice -n 10 "$CC" -std=c11 -O1 -D_DEFAULT_SOURCE=1 -Wall -Wextra -Werror \
    -Iruntime/include runtime/src/address_space.c \
    tests/astra_wave15/memory_access_test.c -o "$O/$CC-access" && "$O/$CC-access" || exit 1
done
python3 tools/repo_guard.py tree
git diff --check -- runtime/src/address_space.c runtime/include/d2r/address_space.h tests/astra_wave15/memory_access_test.c docs/fleet/status/w15-memory.md docs/fleet/outbox/w15-memory.md
```

Guard actually run: `repo_guard: clean — no Blizzard binaries/assets tracked
(0 violations)`. Diff check exit0, no output.

## Hashes / drift / limits

Published SHA256:

- address_space.c: `dd64685959b4d1781be34631ec596908498c003fc5a1bebd51966a6503e3656d`
- address_space.h: `48aebf399bb462e5fe060a06cea9d3d7c7e18e7f4769a81a88c9268b256b5e1c`
- memory_access_test.c: `96334dda59838c51d8b10af7c6839ec2dd89dad1196617c62af180c995df6139`

No inherited source/header or captured peer-test drift before publication;
published bytes equal tested snapshot. Owned source/header were initially clean;
unrelated inherited dirty work preserved. No git writes. No full aggregate
`make poc test runtime`: reserved w15-build/root acceptance. No boot/canonical
build, network I/O, game/Apple execution or determinism claim.

NEXT: network/adapters owners adopt predicate before side effects, with lifetime
serialization; build owner adds focused public test to aggregate coverage.
