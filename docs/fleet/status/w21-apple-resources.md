# w21-apple-resources — bounded delivery

STATUS: done for optional reusable asset/PE preparation and ownership teardown.
CMake registration and Apple startup integration remain proposals; launch stays
disabled. Read docs/FLEET.md, fleet README/WAVE21, Apple README/app_main gate,
and full w19-apple-completion/w17-world status/outboxes plus current APIs.

FILES: exact READY list below. Drafted all new C under ignored private build
until GCC/Clang warning-clean. No existing Apple/session/PE/runtime edits, git
writes, delegation, installations, schedules or shared build outputs. Inherited
dirt preserved. Outbox uses the explicit user-owned top-level path, rather than
creating an unowned docs/fleet/outbox counterpart.

Implementation scans existing asset policy, reads 1..64 MiB regular Game.exe,
requires an exact-byte identity verifier, reserves the production arena, and
maps with existing d2r_pe_load at preferred base. Explicit EMPTY, PREPARED and
CLEANUP_REQUIRED states prevent replacing live/retained ownership. Whole-arena
destruction releases attached PE records without double unload. Failed destroy
preserves retry handles; repeated empty destroy succeeds. No global thunk reset.
MPQs are validated and closed, not mounted. No duplicate PE parser/arena API.

VERIFY (repository root; unique outputs per invocation):

```sh
sh build/w21-apple-resources/run-u_6rtbdo/verify.sh
sh build/w21-apple-resources/run-u_6rtbdo/headers.sh
python3 build/w21-apple-resources/run-u_6rtbdo/check_hashes.py
python3 platform/apple/checks/validate.py
python3 tools/repo_guard.py tree
git diff --check -- platform/apple/apple_resources.c platform/apple/apple_resources.h platform/apple/checks/resources_test.c docs/reversing/APPLE_RESOURCES.md docs/fleet/status/w21-apple-resources.md outbox/w21-apple-resources.md
```

Actual verification output:

```text
MODE: gcc
apple resources: PASS (injected reserve/release failure, retained ownership/retry)
apple resources: PASS (authored assets/PE, identity/size/invalid inputs, mapping, repeated prepare/destroy)
MODE: clang
apple resources: PASS (injected reserve/release failure, retained ownership/retry)
apple resources: PASS (authored assets/PE, identity/size/invalid inputs, mapping, repeated prepare/destroy)
MODE: plain
apple resources: PASS (authored assets/PE, identity/size/invalid inputs, mapping, repeated prepare/destroy)
MODE: sanitize
apple resources: PASS (injected reserve/release failure, retained ownership/retry)
apple resources: PASS (authored assets/PE, identity/size/invalid inputs, mapping, repeated prepare/destroy)
gcc: standalone resource header PASS
clang: standalone resource header PASS
g++: standalone resource header PASS
clang++: standalone resource header PASS
Published implementation matches tested snapshot: 3/3
Frozen dependency hashes: PASS
Live dependency drift: none
apple source validation: PASS (58 CMake paths, 3 plists + 2 iOS entitlement modes, MIT notice, asset guard)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Whitespace command exits 0 without output. Compiler modes run sequentially at
nice10, C11 -O1 -g -Wall -Wextra -Werror. Sanitizer uses Clang ASan/UBSan with
leak detection and halt-on-error, no diagnostics. Linux linker wrappers inject
one-shot reserve/destruction failures; normal successful paths use real APIs.
Plain mode is GCC without wrappers. Test files are unique under the supplied
ignored directory and removed after successful runs. Synthetic PE, tiny authored
empty-listfile MPQ, missing/invalid/symlink/oversize input, verifier rejection,
malformed section/import failure before/after allocation, three successful
prepare/destroy cycles and failed-cleanup retry all pass. Exact wrapper counts:
8 reserve calls, 12 destroy calls. Fixtures contain no game bytes.

Private evidence: build/w21-apple-resources/run-u_6rtbdo/{verify.log,headers.log,
source-hashes.json,published-hashes.json,frozen/}. Frozen headers, address_space,
pe_image, mpq, apple_assets and authored fixture generator are hash-bound; no
compiled dependency drift was observed at handoff. System toolchain/compression
libraries are local installed dependencies, not vendored snapshots. Header
checks compile standalone C11/C++17; they do not change apple_assets linkage.

Scoped limitations: no Apple SDK/device/signing/Metal/game launch/world frame or
multiplayer proof. No boot or private game input read. Current reported boot has
menu/hero/initial save, D2.LNG fixed, first missing branch fixed; the next
00464e42 -> 00464e58 remains w20-world's work. No full save compatibility claim.
PE mapping does not initialize TLS, runtime adapters, stack, heap, dispatcher,
USER32, MPQ mounts or guest safe points. Caller must freeze root during prepare,
serialize global PE operations, and clear/unbind/join all borrowed guest state
before destroy. No concurrent mutation guarantee, exhaustive allocation/IO fault
injection or automatic thunk reclamation. CMake snippet is a proposal, not a
verified integrated target. Aggregate make poc/test/runtime not run here because
they write shared outputs; current-tree combined acceptance stays with buildowner.

PROPOSALS: see outbox/w21-apple-resources.md for exact default-OFF CMake module
and test registration, header availability and future boot resource handoff.
NEXT: buildowner register the optional target and verify combined current inputs;
bootowner supplies remaining supported startup before any Apple launch work.

## READY TO COMMIT — exact list

- platform/apple/apple_resources.c
- platform/apple/apple_resources.h
- platform/apple/checks/resources_test.c
- docs/reversing/APPLE_RESOURCES.md
- docs/fleet/status/w21-apple-resources.md
- outbox/w21-apple-resources.md

Rerun VERIFY commands above. Only this bounded optional module is READY; no
unowned integration or launch enablement is included.
