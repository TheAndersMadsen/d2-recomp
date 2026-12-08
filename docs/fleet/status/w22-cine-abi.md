# w22-cine-abi status — 2026-10-07

STATUS: done for bounded static ABI evidence of the exact local 1.14b
BinkOpen/BinkClose pair. Runtime integration and playback remain unimplemented
and unverified. Full SDK prototypes/layout/flag compatibility are not claimed.

The source is a borrowed Win32 file handle at its current movie origin;
the return is a dereferenceable object with four verified 32-bit fields.
The caller retains source ownership through close. Close's EAX is unspecified
and ignored by the six recovered game call sites. See CINE_ABI.md and own
outbox for evidence scope and integration proposals.

## READY TO COMMIT — facts/documentation only

Exact completed file list:

- `docs/reversing/CINE_ABI.md`
- `metadata/abi/cine_verified.json`
- `docs/fleet/status/w22-cine-abi.md`
- `outbox/w22-cine-abi.md`

No runtime bridge, host binding, catalogue promotion or playback is READY.
No game/vendor bytes, disassembly or decompiled code are in this package.
Ignored private evidence and stdlib replay scripts are under
`build/w22-cine-abi/` only.

## VERIFY

Exact command:

```
nice -n 10 python3 build/w22-cine-abi/verify.py
```

Actual output:

```
RUN build/w22-cine-abi/verify-21l_bxb9
Exact binary SHA256/size/resource version: 2/2 PASS
Hashed private evidence ranges: 15/15 PASS
PE exports/IAT bindings: BinkOpen@8, BinkClose@4 and source I/O PASS
Raw instruction anchors: source/origin/borrow/return/cleanup PASS
Game call sites: 3 open + 6 close; 15 direct field reads PASS
Private artifact hashes: 15/15 PASS; object-global xrefs: 33
Existing catalogue/runtime source drift: none
ABI evidence: VERIFIED BOUNDED; runtime/playback: NOT IMPLEMENTED/NOT RUN
```

Exact guard command and actual output:

```
nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Re-run those two commands. The private replay freezes binaries into a unique
directory and independently disassembles them without executing game code.
The JSON carries full-file hashes plus 15 raw VA interval hashes; the private
audit manifest additionally checks decompilation/xref/artifact identity.

No new C or compiler run was necessary for this facts-only change. No broad
aggregate build (`make poc test runtime`), shared outputs, canonical boot,
vendor execution, world proof, git writes, delegation, installations or
schedules. Inherited dirt preserved. Existing build/boot owners retain their
work; native menu/creation/save is not world proof.

## PROPOSALS

`outbox/w22-cine-abi.md`: assign a file-handle/origin source bridge and bounded
optional lifecycle tests; review any import-catalogue promotion separately.
The file-layer integration must preserve source ownership. Remaining frame
interfaces still gate actual playback.

## NEXT

Implement an opt-in lifecycle using truthful decoder metadata and guest object
storage, with borrowed-handle/nonzero-origin/failed-open/reset tests, after
the file owner supplies the source bridge. Reject unsupported modes.
