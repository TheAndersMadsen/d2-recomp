# Cinematic ABI: exact 1.14b Bink open/close evidence

The bounded static ABI gate is resolved for the local 1.14b Bink pair. The
game passes a **borrowed Win32 file handle**, with its current position at the
movie origin, and receives a **dereferenceable guest object**. A filename,
guest memory pointer, or opaque integer token would be wrong for these callers.
Runtime integration and playback remain unverified and unimplemented.

Machine-readable facts: [cine_verified.json](../../metadata/abi/cine_verified.json).
This supplements [the wave 21 gate](CINE_ADAPTER.md); it does not modify the
existing import catalogue or runtime. Scope is the three statically recovered
open functions and their frame helpers, not the complete vendor SDK ABI.

## Exact inputs and method

- `priv/game/1.14b/PC/Game.exe`: 3,590,120 bytes; PE resource file version
  `1.14.1.68`; SHA256
  `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
- `priv/game/1.14b/PC/binkw32.dll`: 200,704 bytes; PE resource file version
  `3.0.0.0`; SHA256
  `3cd2c70b7245d5d358a5d7d36c8ec68195818a3197cf02d72debeb6f7cd4f273`.

The DLL has 68 named exports. Open is ordinal 34, RVA `0x7b50`; close is
ordinal 16, RVA `0x9940`. Its preferred image base is `0x10000000`; the game's
is `0x00400000`. Use the hashes as identity: the generic DLL resource version
does not identify a particular Bink SDK release. The available 1.14d DLL has
a different hash; no compatibility claim is made for it.

Read-only Ghidra 12.1.4 analysis of `/Game.exe-11e940` was already fully
analyzed/indexed, and its executable SHA256 matches the file above. Decompiled
types were treated as hypotheses. Independent LLVM disassembly and a stdlib
PE reader checked actual operand widths, imports, exports, resource versions,
source branches and cleanup. No shared Ghidra project mutation or vendor import
was needed. No third-party replacement header, implementation, or web source
was used as ABI authority.

Private inputs, disassembly, decompilation and cross-references are under
`build/w22-cine-abi/audit-3vqlwhmd/`, with `evidence-sha256.json`. The facts JSON
also hashes 15 exact raw-binary VA intervals, with exclusive end addresses.
Only factual metadata and authored prose belong in the commit package.

## Arguments, source and lifetime

`_BinkOpen@8` consumes two 32-bit stack arguments, source at entry ESP+4 and
flags at ESP+8, and performs stdcall cleanup of 8 bytes. Its EAX result is zero
on examined failure exits and an allocated object address on success. This is
a machine contract; original SDK typedef spelling, constness and C signedness
are not recovered here.

All three game callers use flags `0x00800000`, `0x30800000`, `0x10800000`, or
`0x40800000` (respectively caller mode other than 1/2/3, mode 1, mode 2, mode 3).
The common `0x00800000` bit selects a borrowed file handle in vendor helper
`0x10001150`, provided memory mode `0x04000000` is absent. The helper saves
the handle and current file position. Reader `0x10001210` adds that saved origin
to movie-relative seeks and reads through the same handle. Its imports resolve
to Win32 SetFilePointer and ReadFile, not Storm or custom memory callbacks.

Game source helper `0x00414aa0` receives mode 4 or 5 on these paths. Its mode-4
bit returns a raw CreateFileA handle, rather than a Storm object. The archive
branch opens the archive and positions that handle at the member offset; the
loose-file branch returns the opened file handle. Thus origin zero cannot be
assumed. This does not prove that arbitrary compressed/encrypted MPQ members
can be streamed this way, or that every asset resolves successfully.

The caller retains ownership of the file handle. Vendor I/O close helper
`0x10001660` skips CloseHandle when its borrowed marker is set. The game's
normal cleanup calls BinkClose and then CloseHandle; its failed-open path
also closes the source handle. Source reads may continue after open returns.
Keep the source valid until close completes; do not transfer its ownership
merely because open succeeded. Open/streaming can advance the source cursor;
this review establishes no cursor-restoration promise.

Two other source branches were confirmed, but are not used by these callers:
`0x04000000` selects movie memory and takes priority over the handle bit;
interior pointers are retained and close does not free the borrowed movie
memory. With both source bits clear, CreateFileA receives the filename and
the vendor owns the resulting file handle. This is not approval to enable
either mode in a new adapter without dedicated validation.

## Return object and close

The game IAT entries are `0x006cd52c` (open) and `0x006cd518` (close).
Recovered paths are:

- Open function `0x0050df40`, frame helper `0x0050de50`, object global
  `0x00878d4c`; open call `0x0050dfd7`.
- Open function `0x00511950`, frame helper `0x00511860`, object global
  `0x00879800`; open call `0x005119ef`.
- Open function `0x006bd3d0`, frame helper `0x006bd2d0`, object global
  `0x00981c50`; open call `0x006bd46f`.

The recovered direct reads require these little-endian 32-bit fields:

- `+0x00`: effective output width, used for horizontal centering.
- `+0x04`: effective output height, used for vertical centering and buffer copy.
- `+0x08`: total frame count, compared with current frame for completion.
- `+0x0c`: current frame number, one-based; initialized to 1 before successful
  open returns. Vendor frame selection/advance confirms this interpretation.

There are 15 direct field-read sites and 33 Ghidra references to the three
object globals. All identified referring functions were inspected. These
four fields establish a minimum 16-byte readable prefix, **not** the complete
object size, an opaque-handle ABI, or a whole-program alias proof. The exact
read sites are listed in the JSON. Do not copy a modern HBINK structure.

Dimensions are not always the encoded dimensions. For observed override bits,
`0x10000000` doubles height, `0x30000000` doubles width, and `0x40000000` doubles
both in the returned object. With override bits zero, the vendor inherits the
header's mode bits. Pixel copying/scaling behavior beyond these dimension
effects has not been audited; a bounded adapter must reject unsupported modes.

`_BinkClose@4` consumes one 32-bit object address and cleans 4 stack bytes.
Zero performs no object access. A live object is stopped, its service activity
waited for, and its internal resources and object storage released. The
object is invalid after close; duplicate nonzero close is not a supported
lifecycle. All six recovered game close calls ignore the return register.
The vendor null path leaves incoming EAX unchanged and other paths have
incidental callee values. There is **no verified success-code return contract**.
The original C return declaration remains unknown; it is not necessary to
invent one to describe the observed no-result machine operation.

## Implementation handoff and limits

The evidence permits designing a bounded optional open/close lifecycle for
this exact pair. Resolve the guest Win32 handle and its current origin through
the file-owner layer. A host memory decoder may receive a retained copy or
view of the movie bytes, but that is an internal adaptation of the verified
file-handle input. Do not reinterpret the guest argument as a filename or
memory address. Release host decoder state and retained bytes in the correct
order while leaving the caller's source-handle ownership intact.

A successful backend open must supply truthful guest fields and a real guest
allocation; arbitrary tokens or guessed fields remain invalid. Remaining frame,
copy, wait and sound imports still block real playback. Registration, reset,
stale-handle policy, unsupported modes and callback cleanup need authored tests
before any runtime activation. No changes to those components are included.

## Verification

Run from the repository root:

```
nice -n 10 python3 build/w22-cine-abi/verify.py
nice -n 10 python3 tools/repo_guard.py tree
```

Observed replay: `build/w22-cine-abi/verify-21l_bxb9/result.txt`. Binary identity,
15 range hashes, PE import/export bindings, raw instruction anchors, three
open/six close sites, 15 field reads and 15 private-artifact hashes passed.
The original catalogue and audio-stub source matched their frozen copies.
The repository guard reported zero violations. The ignored replay script is
available in this shared workspace; it is not part of the commit package.

This is static evidence, not a vendor execution or integration test. No new C,
compiler run, aggregate build, shared build output, boot, or playback run was
performed. The current native menu/creation/save state does not establish a
world frame; missing-branch recovery remains with its existing owner.
