# EncodePointer / FLS: evidence-corrected design handoff
Owner: astra-encodepointer-fls; 2026-10-08. **Design only; no runtime edits or boot.**
Verdict: neither proposed mechanism explains the cited report. Its probes are
finite initialization, its absent-export fallback is identity, and its actual
blocker is a lifted SEH shared-tail transfer. Do not implement an XOR “fix”.

## Evidence and CRT generation

`build/claude-wave4/boot_runner/report.json`, `runs[1]`, boots **1.14b**, not 1.14d:
58 imports; nine TlsGetValue calls; last import seq57 InitializeCriticalSection;
`first_blocker`: cpu-trap at **0x0068c9c9 → 0x0068c9fa**, unresolved non-entry target.
Seq19–46 contains seven encode requests; seq47–50 is **DecodePointer**;
seq51–52 probes InitializeCriticalSectionAndSpinCount; seq53–56 encodes its fallback.
Thus “19–22 repeat forever through 57” in FLS_FAMILY is false for its own fixture.
`build/w41-targeted-gameplay/run-3-h8x8pmez/{command.txt,runner.log}` instead records
1.14b entry, frame_loop, 2612 presents and guest-exit; its saved XP rises 33→66.
Neither fixture establishes a current 1.14d boot spin. Other rings remain unaudited.

Read-only Ghidra projects `/Game.exe-11e940` (b), `/Game.exe-af0ea9` (d), analysis
and both indexes complete: `__mtinit` and `__security_init_cookie` match **VS2005
Release (VC8)** in both. This is static libcmt behavior, not imported VC6 msvcrt;
the exact compiler patch level is unproven. See also `docs/reversing/BOOT.md` §1.
Primary binary fact sites (addresses/names only; no derived code reproduced):

| Role | 1.14b VA | 1.14d VA |
|---|---|---|
| encode / decode wrapper | 0x68b126 / 0x68b19d | 0x688b46 / 0x688bbd |
| compatibility predicate / PTD initialization | 0x68b0ba / 0x68b2b7 | 0x688ada / 0x688cd7 |
| mtinit / security-cookie initialization | 0x68b59b / 0x68e662 | 0x688fbb / 0x68c8a5 |
| security cookie / complement (.data) | 0x745738 / 0x74573c | 0x749de0 / 0x749de4 |
| CRT data index / getter-cache TLS index | 0x7457f0 / 0x7457f4 | 0x749e90 / 0x749e94 |
| global FLS alloc/get/set/free pointer words | 0x965a34..0x965a40 | 0x96d9f4..0x96da00 |

## Three separate states, not one “cookie”

The /GS cookie starts at 0xbb40e64e (complement 0x44bf19b1) in guest image .data.
Startup combines FILETIME, process/thread IDs, ticks and QPC, adjusts default/low
high-word cases, and stores its complement. Re-entry retains an already suitable
cookie. Seq0–4 is this initialization; it is not a pointer-encoding retry check.
It belongs to the loaded CRT instance, survives thread creation, and resets with
a fresh image. /GS and exception machinery use it; the wrappers above do not.
[Microsoft documents the initialization/check lifecycle](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/security-init-cookie?view=msvc-170).

Native [EncodePointer](https://learn.microsoft.com/en-us/previous-versions/bb432254(v=vs.85)) uses a process-specific secret and exists on **XP SP2**;
FLS availability is independent. The OS does not promise XOR, a PEB cookie offset,
or equality with the CRT /GS cookie. XP kept part of its encoding state in kernel
mode ([Microsoft history](https://devblogs.microsoft.com/oldnewthing/20201113-00/?p=104447)). No numeric native encoding follows from a thunk address.

Actual guest wrappers: when a PTD exists they use its cached API pointers at
**+0x1f8/+0x1fc**; otherwise they query kernel32 after a compatibility predicate.
That predicate inspects the main PE for `.mixcrt` on pre-Vista versions, explaining
GetModuleHandleA(NULL); neither supplied image has that section. Missing API means
**return input unchanged**, including NULL. No XOR, rotation, cookie comparison,
LastError branch or retry loop occurs in these wrappers (also checked in d disassembly).
Thus fallback encode(TlsGetValue) is **0xfff008e0 (b)** / **0xfff00aa0 (d)**;
decode reverses it by identity. Do not label unverified helpers `_encode_cookie` /
`_decode_cookie`; the observed helpers are pointer wrappers and `__encoded_null`.
Repeated lookups occur on separate requests before PTD creation, not re-keying.

## Slot contract and emulation design

`__mtinit` falls back to TLS if any FLS binding is missing, allocates a getter-cache
TLS index, and stores the **raw callable getter** there before encoding globals.
Index 0 is merely this run's first allocation; both index globals start at -1.
After pointer and lock initialization it separately allocates the CRT data index
(normally 1 here), allocates a 0x214-byte PTD, and installs that PTD in that slot.
A getter-cache read retrieves a function; invoking it with the data index retrieves
the PTD. Thread initialization can fill an empty getter cache from the decoded
global getter (b: 0x68b22f). Neither slot is a pointer-encoding secret.

[Real FLS](https://learn.microsoft.com/en-us/windows/win32/api/fibersapi/nf-fibersapi-flsalloc) is fiber-local, with opaque process-allocated indexes;
failure is FLS_OUT_OF_INDEXES, not zero. Its API assigns no getter-pointer meaning
to index 0; internal reservations are not an application contract to reproduce.
[Callbacks](https://learn.microsoft.com/en-us/windows/win32/api/winnt/nc-winnt-pfls_callback_function) receive stored fiber data; [FlsFree](https://learn.microsoft.com/en-us/windows/win32/api/fibersapi/nf-fibersapi-flsfree) invokes them for non-NULL slots.
Zero static imports does not prohibit dynamic Fls calls; current GPA deny policy does.

Keep current winshim TLS bitmap process-wide and values in each installed TEB's
`tls_slots[index]` (FS:0xe10 + 4*index). Preserve all 32 pointer bits, including the
high-bit thunk region; dispatch the retrieved guest address with stdcall(index),
never call it as a host pointer. Keep successful TlsGetValue clearing LastError.
Allocate no encoding state in TEB/PEB/winshim, rewrite no slot0, and retain paired
EncodePointer/DecodePointer absence throughout this process. Future API exposure
would require paired guest-callable adapters and stable process-lifetime encoding,
independent of /GS and TEB; adding only a winshim XOR function cannot expose it.

## PROPOSAL P1 — exact winshim.c comment correction only, NOT applied

```diff
--- a/runtime/src/winshim.c
+++ b/runtime/src/winshim.c
@@
-     * CRT discriminators spin without it — see docs/fleet/TLS_FIDELITY.md.
+     * callers may use it to distinguish NULL success from failure; the
+     * canonical boot report does not establish a TLS-driven spin.
```

## Falsifiable boot-lane handoff

P1 predicts **no ring change**; no behavioral shim patch is justified. Boot owner
applies P1 if desired and reruns the canonical 1.14b entry with sealed inputs/current
accepted lift, then separately 1.14d with its own addresses. Record image/library
hashes, blocker, PC/ESP, wrapper input/output and both index/TEB values read-only.
Prediction: every absent-export wrapper returns its input; slot0 remains the raw
getter; before locks finish the data index remains -1. Seven early encode requests
are finite; subsequent PTD setup enables cached NULL API pointers without re-probing.
If the old lift is used, expect the SEH-tail trap; investigate lift/dispatch ownership.
A changing wrapper result, mutated cookie/slot, repeated same caller+ESP without
progress, or wrong indirect-call cleanup falsifies the corresponding prediction.
Do not infer convergence from TlsGetValue disappearing; require progress past mtinit.
Verification and reproducible evidence commands: `outbox/astra-encodepointer-fls.md`.
