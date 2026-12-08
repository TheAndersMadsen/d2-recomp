# w20-save-strict status

STATUS: done — additive opt-in unknown-code rejection implemented and verified.

FILES / READY TO COMMIT (exact paths):
- runtime/src/d2s.c
- runtime/include/d2r/d2s.h
- runtime/src/d2s_test.c
- docs/reversing/D2S.md
- docs/fleet/status/w20-save-strict.md
- docs/fleet/outbox/w20-save-strict.md

`d2r_d2s_parse_ex(buf,len,schema,db,strict,flags,doc)` accepts
`D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS`. It requires lookup result 1 for every
non-ear item, otherwise returns appended `D2R_D2S_ERR_UNKNOWN_ITEM` before
code-dependent reads. Includes compact items and socket children in main,
corpse, mercenary and golem containers. Missing db/callback rejects only
when a non-ear item is encountered; ears and empty lists need no db.
Unknown flags return ERR_ARG with a freeable output. Partial allocations
remain owned by the document for d2r_d2s_free, matching the original API.
Existing parse is a flags=0 wrapper, preserving legacy fallback and strict
header behavior. Item-db layout/callback ABI and prior error numbers stay
unchanged. No itemdb edits. Stable boundary published to w20-table-compat
and w20-save-integration-check via own outbox.

VERIFY (2026-10-07): all C drafted in ignored unique directory before
promotion; one nice10 compiler at a time, C11 -Wall -Wextra -Werror.
Evidence: build/w20-save-strict/run-j6npocl0/{verify.log,results.json,
frozen.json,promotion.json}. Frozen inputs include the prior w17 itemdb;
these results do not claim validation of a peer's subsequent table edits.

Exact executed command:
```sh
r=$(cat build/w20-save-strict/current)
python3 build/w20-save-strict/verify.py > "$r/verify.log" 2>&1
cat "$r/verify.log"
```
The log contains expanded compiler commands. Actual output for EACH of
gcc and clang, in executed order:
```text
d2s_test: 199 checks, 0 failures
d2s_test: 199 checks, 0 failures
d2s_itemdb_test: 139 checks, 0 failures
d2s_itemdb_test: 139 checks, 0 failures
d2s_itemdb_test: 119 checks, 0 failures
```
First/third results are plain save/integration; second/fourth are
ASan+UBSan with leak detection and halt_on_error. Final line:
```text
Frozen source drift: 0
```
Promotion assertion output:
```text
Promotion byte equality: 3/3; smoke back={0}: preserved
```
The original 113 save checks remain; 86 authored policy checks add known
trait/roundtrip coverage, all container rejection paths in strict and
lenient modes, legacy/default equivalence, ear lookup bypass, missing db,
invalid arguments, and repeated cleanup of partially allocated documents.

Root reproduction: run the unique-directory focused shell block in
`docs/reversing/D2S.md` (copies current sources and compiles sequentially
with GCC/Clang sanitizers). That exact block was also run after promotion:
```text
d2s_test: 199 checks, 0 failures
d2s_test: 199 checks, 0 failures
```
Owned-path `git diff --check` completed exit 0 with no output.

PROPOSALS: none required for this package. Callers can separately opt in
after supplying their intended db; no app callsite ownership was assumed.

NEXT: root integrates the READY package; w18-build runs aggregate checks
and w20-table-compat continues real-table compatibility. This work does
not claim real-save compatibility, full gameplay, Apple/device, or
multiplayer validation. No real user save writes, shared build outputs,
git writes, installs, recursive agents or schedules. The unsupported
335-byte initial-save format and 765-byte minimum are unchanged; sole
boot/recovery ownership stays with w19-world-target.

Final coordination: w20-table-compat acknowledged the published API and
confirmed no itemdb source/header changes. Their complete-table evidence
uses preceding frozen core; it does not claim new-policy coverage. Final
promotion hash recheck: `Promoted runtime source drift: 0`.
