# W74 composed Excel corpus consumer

Status: accepted for the bounded host consumer test. Production sources and
contracts are unchanged. This exercises the accepted parsed-input and
schema-input bridges followed by the compiler with one caller-owned host linker
collection spanning monmode registration and monseq. It is not runtime loader
equivalence, original parser execution, or permission to activate a loader.

## Input identity and construction

The external fixture location is `build/w50-excel-real/run-cqiyc_13/`.
The recipe pins its manifest SHA256
`2be1ed01aa0dc32e9c1c271db2a008ab0fddec281e5d92c741c2d29194fcf8bf`
and validates the nine selected retained files against that manifest before
building. Those files are W50 inputs/oracle/comparison metadata, both oracle
bins, schema JSON, both frozen TXT files, and the frozen monseq reference bin.
It neither reads nor copies the original PE, disassembly, or oracle executor.
The eight production source/header hashes are pinned to W72's accepted closure.
Missing inputs return 77 with `SKIP (not acceptance)` and exact missing paths;
hash mismatch returns 1. No download or extraction fallback exists.

Tracked Python contains only authored code, schema facts, paths and hashes.
All corpus bytes and derived arenas/results stay in ignored private build trees.
Every run freezes 19 inputs, builds only from its frozen source tree, records
compiler versions and exact argv/status/stdout/stderr, and checks live and frozen
SHA256 drift. Each compile and execution is serial, nice 10, bounded to 60
seconds. GCC and Clang use C11, -O1, -g, -Wall, -Wextra, -Werror and a standalone
four-source shared library. This ctypes lane does not claim sanitizer acceptance.

The authored encoder accepts the retained strict rectangular TSV, normalizes
CRLF to LF, preserves header order, empty cells and rows, and removes only the
terminal line delimiter. It rejects quotes, NUL, bare CR, ragged records and any
exact first-cell Expansion row rather than asserting original parser behavior.
These retained fixtures have no Expansion rows. It writes a four-u32 parsed
object and contiguous NUL-cell/LF header and row buffers at authored arena
addresses. It writes five-u32 schema descriptors, copied names and the documented
`end/0/0/0/0` terminator into a separate arena. Slot identities remain opaque.
Both actual bridge functions decode those arenas; the test checks canonical TSV,
row/column counts, every descriptor operand and stride before compilation.

Monmode uses the one-field type-10 registration schema with stride 4, not the
separate full monmode loader schema. Monseq's five-field stride-6 schema is
checked against retained schema facts. One host collection remains alive across
both compiler calls; only its public host register/resolve callbacks are supplied.
The test compares entire framed bins, including record count and all bytes,
against W50 and compares monseq against the retained reference bin as well.
Slot counts are checked after each table, including the initially unused slot.
Arenas and bridge-produced inputs are checked unchanged after all calls, and
all published outputs, bridge allocations and host collection are released.

Scratch preflight runs before and after each shared compilation. Each preflight
call owns a fresh collection, so neither a previous preflight nor the shared
consumer seeds its IDs. Both monseq preflights must differ from W50 at exactly
all 1,010 mode-byte positions, each 255, with every other byte unchanged.
Successful scratch compilability therefore does not certify dependent-table IDs.

## Verification

Executed from repository root:

```sh
nice -n 10 python3 tests/astra_wave74/excel_composed_corpus_test.py
nice -n 10 python3 build/w74-excel-composed-corpus/gate_checks.py
nice -n 10 python3 tools/repo_guard.py tree
```

Consumer exit 0; compiler version output omitted below:

```text
EXACT gcc: monmode rows=16 bytes=68 differing_bytes=0 slots=[16, 0]
EXACT gcc: monseq rows=1010 bytes=6064 differing_bytes=0 slots=[16, 60]
PREFLIGHT gcc: independent fresh calls; monmode exact; monseq 1010 mode bytes=255; all other bytes exact
EXACT clang: monmode rows=16 bytes=68 differing_bytes=0 slots=[16, 0]
EXACT clang: monseq rows=1010 bytes=6064 differing_bytes=0 slots=[16, 60]
PREFLIGHT clang: independent fresh calls; monmode exact; monseq 1010 mode bytes=255; all other bytes exact
PASS: GCC/Clang composed corpus; retained W50 bytes/counts; separate fresh preflight
FROZEN: 19 inputs; live drift 0; frozen drift 0
EVIDENCE: build/w74-excel-composed-corpus/run-sxoef_aa
```

Independent private gate checks copy the recipe and selected inputs into isolated
private trees and remove/corrupt only their copies. They never alter live inputs:

```text
PASS gate: missing-manifest exit=77; no acceptance
PASS gate: missing-input exit=77; no acceptance
PASS gate: bad-manifest exit=1; no acceptance
PASS gate: bad-input exit=1; no acceptance
GATE_EVIDENCE: build/w74-excel-composed-corpus/gates-uvlp6oue
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No original engine execution, binary analysis, new exports, guest callbacks,
activation, boots, nested agents, git writes or aggregate builds occurred.
Focused acceptance superseded aggregate verification. W50 expected engine bytes
are inherited evidence; this test adds concrete composed host consumption only.
Guest callback ABI, dependency initialization in the actual loader, destination
copy/index building, repeated passes, cleanup and runtime binding remain W55
integration work. No production changes are proposed.
