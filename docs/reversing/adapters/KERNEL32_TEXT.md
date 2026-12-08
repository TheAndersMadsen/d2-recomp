# KERNEL32 text / NLS / environment adapters

Status: implemented and synthetic-tested on Linux, 2026-10-07 (wave 4).
This document reports synthetic adapter tests; it does not establish real-game
CRT reachability, WinMain/menu progress, or Apple acceptance. No Blizzard bytes are involved; all tables and expectations were
authored independently (code-page tables cross-generated once with Python's
`cp437`/`cp1252` codecs; everything else from public NLS conventions).

Owned files: `runtime/include/d2r/kernel32_text_adapters.h`,
`runtime/src/kernel32_text_adapters.c`, `tests/claude_wave4/kernel32_text_test.c`,
this document. One extra test helper in the same directory:
`tests/claude_wave4/kernel32_text_contract_check.py`. Additional authored
regressions: `tests/astra_wave2/text_semantics_test.c`.

## Registration

`d2r_register_kernel32_text()` calls `d2r_register_shim("KERNEL32.dll", name,
fn, nargs, D2R_CONV_STDCALL)` for the 28 imports below. Call it with guest
threads quiescent, after `d2r_dispatch_init`, before guest execution
(`dispatch.h` contract step 3). It is idempotent; later registrations of the
same import replace earlier ones, so another lane registering the same name
silently wins or loses by call order — the adapters avoid overlap on purpose.
It returns -1 if the registry rejects one (earlier ones stay registered).

`stack_bytes` equals `metadata/win32-import-contracts.json` for every row;
`kernel32_text_contract_check.py` verifies it mechanically (28/28).

| Import | stack bytes | Import | stack bytes |
|---|---|---|---|
| GetCommandLineA | 0 | LCMapStringA / W | 24 |
| GetEnvironmentStrings (A) | 0 | GetStringTypeA | 20 |
| GetEnvironmentStringsW | 0 | GetStringTypeW | 16 |
| FreeEnvironmentStringsA / W | 4 | CompareStringA / W | 24 |
| GetACP, GetOEMCP | 0 | lstrlenA | 4 |
| IsValidCodePage | 4 | GetUserDefaultLangID / LCID | 0 |
| GetCPInfo | 8 | GetSystemDefaultLangID / LCID | 0 |
| MultiByteToWideChar | 24 | GetLocaleInfoA / W | 16 |
| WideCharToMultiByte | 32 | IsValidLocale | 8 |
| GetLastError | 0 | EnumSystemLocalesA | 8 |
| SetLastError | 4 | | |

1.14b `Game.exe` imports 168 named KERNEL32 symbols; all 28 of these are among
them. Adjacent imports **not** registered here (other lanes): GetEnvironmentVariableA,
SetEnvironmentVariableA, GetVersion, GetVersionExA, GetStdHandle, SetStdHandle,
OutputDebugStringA, GetPrivateProfileStringA, GetProfileStringA,
GetLogicalDriveStringsA, GetModuleFileNameA, GetModuleHandleA. USER32
LoadStringA/CharNextA/CharLowerBuffA belong to the USER32 lane. Declaring a
header function or having a body elsewhere is not registered ABI coverage.

## Pointer discipline

Every pointer parameter of the `d2r_k32t_*` functions is a **guest32** linear
address; shims receive the raw stack dwords. Inputs are range-validated
(`d2r_mem_host_ptr`) and copied to a host buffer before any conversion; no host
pointer is derived from a guest value unchecked. Outputs go through the guarded
store API. Returned pointers (command line, environment blocks) are
arena-resident guest32 addresses on the process heap. (This differs from
`winshim.h`, whose `const char *` inputs are thunk-marshaled host copies.)

Fault policy: unreadable input range -> arena trap (loud) + `ERROR_NOACCESS`
(998), return 0. Unwritable output -> arena trap, store skipped, call returns
its normal count. `lstrlenA` mirrors Win32: bad pointer -> 0, no trap. NULL
where Win32 forbids it -> `ERROR_INVALID_PARAMETER` (87).

## Behavior supported

* **GetCommandLineA** — `d2r_GetCommandLineA` (winshim); stable arena pointer.
* **Environment** — A block is winshim's `NAME=VALUE\0...\0\0`. W block is the
  same environment widened through CP1252 into a fresh process-heap block
  tracked privately; `FreeEnvironmentStringsW` frees only blocks it handed out
  (unknown/double free -> 0 + 87). Requesting W while the guest still holds an
  A block (obtained through these shims) does not free it. Mixing families
  (W block into the A free, or the reverse) fails. A raw host call to
  `d2r_GetEnvironmentStringsA` bypasses the bookkeeping.
* **Code pages** — installed pages: 437 (OEM), 1252 (ANSI), 28591, 65001.
  CP_ACP(0)/CP_THREAD_ACP(3) = 1252, CP_OEMCP(1) = 437; CP_MACCP(2) and any
  other page -> 87. `IsValidCodePage` is true only for the four real pages
  (0/1/2/3 are false, as in Win32). `GetACP` 1252, `GetOEMCP` 437. `GetCPInfo`
  writes all 20 CPINFO bytes (MaxCharSize 1, or 4 for UTF-8; DefaultChar `?`;
  no lead bytes).
* **MultiByteToWideChar** — flags: single-byte pages accept
  MB_PRECOMPOSED/USEGLYPHCHARS/ERR_INVALID_CHARS (no-ops: tables are total),
  MB_COMPOSITE -> 120 (no decomposition tables), PRECOMPOSED|COMPOSITE or
  unknown bits -> 1004; UTF-8 accepts only 0/MB_ERR_INVALID_CHARS.
  UTF-8 uses Unicode well-formedness (no overlongs, no encoded surrogates,
  <= U+10FFFF); ill-formed input yields one U+FFFD per maximal valid subpart,
  or fails 1113 with MB_ERR_INVALID_CHARS. 4-byte forms produce a surrogate
  pair. `cb == -1` includes the terminator; `cch == 0` counts; other negatives
  and `cb == 0` -> 87; too small -> 122 with **no partial output** (Windows may
  write partially; unspecified here).
* **WideCharToMultiByte** — accepted flags on single-byte pages:
  NO_BEST_FIT_CHARS; DISCARDNS/SEPCHARS/DEFAULTCHAR without COMPOSITECHECK
  retain the existing exact-table/substitution behavior. COMPOSITECHECK,
  including its modifier combinations and sizing requests, returns 0/120
  (ERROR_CALL_NOT_IMPLEMENTED), leaving destination and UsedDefaultChar
  untouched. This is an **adapter compatibility gap**, not Windows behavior:
  composition has not been implemented. Other single-byte conversion uses
  exact round-trip tables only; unmappable input uses the default char and
  sets UsedDefaultChar = 1. UTF-8: only 0 / WC_ERR_INVALID_CHARS; a lone
  surrogate becomes EF BF BD, or fails 1113 with the flag; supplementary pairs
  encode to 4 bytes; DefaultChar/UsedDefaultChar must be NULL (else 87). In a
  single-byte page a whole surrogate pair is **one** default char. UsedDefaultChar
  is a 4-byte BOOL, also written on successful count passes. Both conversion
  APIs reject identical input/output addresses with 0/87, including sizing
  calls. Unequal overlapping ranges were not assessed.
* **Locale** — one fixed locale, en-US. LCIDs accepted: 0x0000, 0x0009,
  0x007F, 0x0400, 0x0800, 0x0409; others -> 87. LangID/LCID getters return
  0x0409. `GetLocaleInfoA/W` serves about 100 LCTYPEs (names, number/currency/date
  formats, day/month names, code pages, ISO names); unknown LCTYPE or the
  genitive modifier -> 1004. LOCALE_RETURN_NUMBER accepts only supported LOCALE_I* fields
  (`ILANGUAGE`/`IDEFAULTLANGUAGE` parse as hex): A needs 4 units, W 2.
  String-only fields, including digit-only SNATIVEDIGITS, fail with 0/1004
  (ERROR_INVALID_FLAGS), also on sizing calls.
  `IsValidLocale(0x0409, LCID_INSTALLED|LCID_SUPPORTED)` is true, other flags
  1004. `EnumSystemLocalesA` calls the guest `LOCALE_ENUMPROCA` (stdcall, via
  `d2r_call_guest`) once with `"00000409"`; the callback result is ignored
  because only one locale exists; LCID_ALTERNATE_SORTS alone enumerates none;
  flags 0 or > 7 -> 1004.
* **LCMapStringA/W** — LCMAP_LOWERCASE/UPPERCASE (+ LINGUISTIC_CASING and NORM_*
  bits, which only affect sort keys, accepted); LOWER|UPPER -> 1004;
  SORTKEY/BYTEREV/kana/width/Chinese variants -> 120; no map flag = copy.
  Case tables cover ASCII, Latin-1, Latin Extended-A, Greek (basic), Cyrillic
  (basic + 0x460-0x481); I-dot/dotless-i left unchanged. The A form runs through
  CP1252 and keeps the original byte when the mapped character is not in the
  page (e.g. micro sign upper). Source may equal destination.
* **GetStringTypeA/W** — CT_CTYPE1 only. ASCII and Latin-1 fully classified;
  Latin Extended-A/Greek/Cyrillic classify as letters through the case tables;
  other code units give 0. NUL is C1_CNTRL. CT_CTYPE2/3 -> 120; other
  `dwInfoType` -> 1004. A form decodes through CP1252.
* **CompareStringA/W** — simplified three-level collation: primary =
  (symbol < digit < letter, case/accent-folded base letter, Latin-1 accents
  folded to their base), then accent, then case (lower before upper).
  NORM_IGNORECASE and LINGUISTIC_IGNORECASE drop the case level,
  NORM_IGNORENONSPACE and LINGUISTIC_IGNOREDIACRITIC drop the accent level
  for the existing Latin-1 model; NORM_IGNORESYMBOLS skips symbol units.
  This does not implement general Unicode diacritics or normalization.
  Always "string sort" (Windows' word-sort hyphen/apostrophe rule is **not**
  modeled). Counted lengths compare embedded NULs as characters; any negative
  comparison count scans to NUL and excludes the terminator. Conversion
  APIs still only accept `-1` as a negative count. Result 1/2/3, 0 on failure. This reproduces common Windows
  orderings ("a" < "B", "a" < "A") but is not a copy of NLS sort tables.
* **lstrlenA** — length, NULL or unreadable -> 0 (no trap).
* **Get/SetLastError** — `TEB.LastErrorValue` of the calling thread's arena TEB
  (FS:[0x34] for the lifter); verified per thread.

## Verification

The normal baseline, added semantics and both 28-row ABI checks run with
`make test-kernel32-text` and as part of `make runtime`. Run
`make test-kernel32-text-sanitize` for the combined baseline/semantics suite
with AddressSanitizer, UndefinedBehaviorSanitizer and leak detection.

```sh
O=build/claude-wave4/kernel32_text; mkdir -p $O
SRC="tests/claude_wave4/kernel32_text_test.c runtime/src/kernel32_text_adapters.c \
runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
runtime/src/pe_image.c runtime/src/address_space.c"
cc -std=c11 -O0 -g -Wall -Wextra -Iruntime/include -pthread -o $O/k32t_test $SRC
$O/k32t_test
cc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
   -Wall -Wextra -Iruntime/include -pthread -o $O/k32t_test_san $SRC && $O/k32t_test_san
python3 -I tests/claude_wave4/kernel32_text_contract_check.py $O/k32t_test
```

The test builds a synthetic PE that imports all 28 names; a hand-written lifted
driver pushes stdcall arguments, `CALL`s through the IAT thunk and the real
dispatcher marshals to the registered shim under an independently authored
contract table (so a wrong `nargs`/convention traps at bind time). Every call
checks the callee popped exactly `stack_bytes` and returned to the pushed
address. Covered: ANSI and UTF-16 environment layouts, CPINFO layout, all code
pages, UTF-16 surrogate pairs and lone surrogates, UTF-8 well-formedness,
error codes, byte/BMP round trips, pseudo-random UTF-8, locale data, case
maps, ctype classes, collation, guest callback, fault policy, per-thread
LastError. Mutation spot checks (wrong nargs, UTF-8 bound, case tie-break,
stale A block, surrogate-pair default count) each fail the test.

## Limits (honest scope)

* Windows-observable details not confirmed against a real Windows: exact
  C1_* classes for Latin-1 symbols/superscripts, the en-US string values,
  partial writes on insufficient buffer, invalid-UTF-8 replacement granularity,
  collation of anything beyond Latin-1.
* No best-fit mapping, composite/decomposition, word sort, sort keys, CTYPE2/3,
  non-en-US data, DBCS pages (932/936/949/950) or code pages other than the four.
* These tests do not establish real 1.14b CRT startup behavior
  (`__crtGetEnvironmentStringsA`, `setlocale`, `_setmbcp`) or boot progress.
* Linux host only; Apple/arm64 not exercised.


## Text semantics repair and primary evidence (2026-10-07)

Microsoft's [CompareStringW contract](https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-comparestringw)
permits negative comparison counts, not just -1.
[CompareStringEx](https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-comparestringex)
defines linguistic diacritic suppression and warns about decomposed inputs;
the regression here covers precomposed Latin-1 accents and case controls only.
[MultiByteToWideChar](https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-multibytetowidechar)
and [WideCharToMultiByte](https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-widechartomultibyte)
require identical buffer pointers to fail with ERROR_INVALID_PARAMETER (87).
The latter specifies composition of a base plus nonspacing mark with
WC_COMPOSITECHECK. For example, e plus U+0300 should produce CP1252 0xE8.
Our 0/120 rejection deliberately does not satisfy that Windows behavior.
[System error codes](https://learn.microsoft.com/en-us/windows/win32/debug/system-error-codes--0-499-)
define 120 as ERROR_CALL_NOT_IMPLEMENTED; its use here is project policy,
not a claimed Windows response for a valid composition request.
[LOCALE_RETURN_NUMBER](https://learn.microsoft.com/en-us/windows/win32/intl/locale-return-constants)
is restricted to LOCALE_I* types; a string containing digits is insufficient.
[GetLocaleInfoW](https://learn.microsoft.com/en-us/windows/win32/api/winnls/nf-winnls-getlocaleinfow)
documents DWORD output sizes (4 A units, 2 W units) and invalid-flags errors.
These are documentation-derived expectations, not a Windows differential run.

Build the new regression suite using the verification command above, replacing
`tests/claude_wave4/kernel32_text_test.c` with
`tests/astra_wave2/text_semantics_test.c`. It includes the same real dispatcher
harness, runs all 407 baseline calls, then checks the repaired behavior and
explicit unsupported-composition policy. The baseline's former composition
success assertion now expects rejection; its call sequence is preserved.
The ABI helper additionally requires exactly the 28 names and rejects duplicate
registrations. Never interpret 28 ABI rows or these narrow vectors as full
Unicode/code-page coverage. CP932 remains rejected; invariant-locale fidelity,
non-Latin diacritics and composition remain unproved or unsupported.
