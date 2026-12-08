# astra-encodepointer-fls — research handoff

FILES: created only `docs/fleet/ENCODEPOINTER_FLS_DESIGN.md`,
`docs/fleet/status/astra-encodepointer-fls.md`, and this outbox.

STATUS: done, design-only. **The alleged canonical spin is finite CRT startup
followed by an explicit unresolved SEH-tail transfer. Neither XOR state nor
slot-zero semantics explains that failure.** No fresh boot or behavioral fix
was performed. Other historical runs have not all been reclassified.

PROPOSALS: P1 in the design is an exact comment-only winshim.c diff removing an
unsupported spin claim. No runtime cookie or special slot0 behavior is owed by
the observed path. Root should correct the predecessor interpretations, retaining
their independently valid thunk census, TLS fidelity and GPA error-code results.
In particular: absence of static imports does not prohibit dynamic API use;
XP SP2 exports EncodePointer; FLS allocation failure is not zero; the CRT is
VC8-era, and the actual absent-export fallback here is identity.

NEXT: boot owner applies P1 if desired, reruns the canonical 1.14b entry with
accepted lift and sealed provenance, and separately measures 1.14d. Follow the
actual blocker and wrapper/index invariants in the design. On the old lift the
expected blocker is 0x0068c9c9 → 0x0068c9fa, not a retry in EncodePointer.

## Verification — real output

Executed in the assigned worktree (Bash); pipeline exit 0 with pipefail:

```sh
set -o pipefail
make poc test runtime 2>&1 | tail -n 18
```

```text
  unitcomp paths: exact
  unitcomp compose order flip: exact
  unitcomp compose details: exact
runtime unitcomp: PASS
PASS runtime/unitcomp
d2r-user32: CreateWindowExA: unknown class 0x01000280
[d2r-user32] MessageBox (Error): boom
[d2r-user32] StretchBlt without a 32bpp dst DIB draws nothing (8bpp DIB -> window DC publishes present info)
[d2r-user32] StretchBlt without a 32bpp dst DIB draws nothing (8bpp DIB -> window DC publishes present info)
[d2r-user32] MessageBox (Message): 
[d2r-user32] StretchBlt without a 32bpp dst DIB draws nothing (8bpp DIB -> window DC publishes present info)
user32shim_test: all checks passed
PASS runtime/user32shim
wavfile_test: 59 checks, 0 failures
PASS runtime/wavfile
d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
PASS runtime/winshim
```

`python3 tools/repo_guard.py tree` exited 0:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Read-only fixture check, exit 0; does not run or mutate any boot evidence:

```sh
python3 -B - <<'PY'
import json
from collections import Counter
from pathlib import Path
p=json.loads(Path('build/claude-wave4/boot_runner/report.json').read_text())
r=p['runs'][1]; rows=r['parsed']['last']; c=Counter(x['import'] for x in rows)
assert len(rows)==58 and rows[-1]['import']=='KERNEL32!InitializeCriticalSection'
assert c['KERNEL32!TlsGetValue']==9
assert r['parsed']['blocker']['pc']=='0068c9c9'
assert '0x0068c9fa' in r['parsed']['blocker']['line']
assert [x['seq'] for x in rows if 'ret=0068b180' in x['line']]==[22,26,30,34,38,42,46,56]
assert '1.14b/PC/Game.exe' in ' '.join(r['cmd'])
print('canonical: PASS image=1.14b imports=58 TlsGetValue=9 EncodePointer=8 last=InitializeCriticalSection')
print('blocker: PASS cpu-trap 0068c9c9 -> 0068c9fa; finite startup, not a demonstrated TLS spin')
w=Path('build/w41-targeted-gameplay/run-3-h8x8pmez/runner.log').read_text()
assert 'entry 0x006854f2: guest-exit (rc=0)' in w and 'stage frame_loop (#30)' in w
print('w41: PASS historical runner reached frame_loop and guest-exit; not a current-tree reboot')
PY
```

```text
canonical: PASS image=1.14b imports=58 TlsGetValue=9 EncodePointer=8 last=InitializeCriticalSection
blocker: PASS cpu-trap 0068c9c9 -> 0068c9fa; finite startup, not a demonstrated TLS spin
w41: PASS historical runner reached frame_loop and guest-exit; not a current-tree reboot
```

## Binary inspection provenance and reproduction

Used the ghidra-analysis skill and read-only MCP calls; no import, rename, comment,
save, project edit or binary-derived file was made. `list_project_binaries({})`
returned the two Game images with analysis_complete/code_indexed/strings_indexed
all true. No Ghidra analysis edits were needed. Function-ID is generation evidence,
not proof of the exact toolchain patch version.

Read-only `list_xrefs` calls on b `006f3ebc` / d `006f290c` identified their encode
wrappers and PTD initialization. `decompile_function` batches inspected the fact
sites listed in the design, plus b `__init_pointers`,
`___crtInitCritSecAndSpinCount`, `FUN_0068b22f`. Follow-up xrefs to b `007457f0`,
`007457f4`, `0068b126` confirmed callers/state. The first attempted b address
`0068b599` was not a function; the named `__mtinit` resolved at `0068b59b`.

Reproduce the crucial read using the MCP tool arguments:

```json
{"binary_name":"/Game.exe-af0ea9","name_or_address":["00688b46","00688bbd","00688ada","00688cd7","__mtinit","___security_init_cookie"],"include_callees":true}
```

`disassemble` with `{"binary_name":"/Game.exe-af0ea9","address":"00688b46","count":35}`
independently confirmed the absent-procedure branch returns the original input.
Derived instruction/decompiler text is intentionally absent from tracked docs.
The `_encode_cookie`/`_decode_cookie` names were not established for this image;
the design does not conflate hypothetical helpers with the actual wrappers.

Local PE facts were independently read with `PEImage.from_file`, `read(VA-base,4)`
and `struct.unpack('<I', ...)`: cookie/complement defaults and both -1 indexes
match the design; both section lists are `.text,.rdata,.data,.rsrc,.reloc`.
Image SHA256 values from that same read:

- 1.14b: `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`
- 1.14d: `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`

Source/API links are adjacent to claims in the design. Native Windows pointer
encoding remains deliberately unspecified: neither a fixed XOR formula nor a
PEB offset is established by Microsoft's public contract. This does not prevent
proving the guest's own identity fallback from both binaries.

Read current winshim TLS/TEB/time/reset implementation and headers, plus actual
TLS adapters (stdcall; pointer bits preserved) and misc GPA deny policy. The TLS
adapter also clears LastError itself. No spin causality follows from the earlier
direct-shim LastError mismatch. The supplied `build/glm2-getprocaddress-fidelity/`
path does not exist; the handoff's actual evidence path is `build/glm2-getprocaddress/`.
Existing `docs/reversing/BOOT_RUNNER.md` already correctly describes the SEH-tail
blocker, while `docs/reversing/BOOT.md` establishes VC8 static CRT generation.
