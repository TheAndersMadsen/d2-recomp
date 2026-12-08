# DSOUND ordinal export evidence

2026-10-07 — w32-audio-export-evidence.

**The local 1.14b installation media contains two distinct x86 DSOUND DLLs.
Both directly export ordinal 1 as DirectSoundCreate and ordinal 2 as
DirectSoundEnumerateA.** This closes the absence of a hash-identified local
export artifact. It does not enable production imports or prove which DLL a
particular Windows installation loaded.

The earlier [audio ABI report](GAME_AUDIO_IMPORT_ABI.md) correctly separates
guest-side identity from export identity, but its statement that the checked
package supplies no such DLL is incomplete: the files are compressed inside
both bundled DirectX distributions. Its machine-readable export flags remain
false and the production catalogue remains unknown; neither was edited here.

## Exact local provenance

Source package root:

```text
/data/d2-recomp-priv/pack/
```

Under that root, both `Diablo.II.v1.14b/DirectX/` and
`Diablo.II.Lord.Of.Destruction.v1.14b/DirectX/` contain the following archives.
The corresponding archives and extracted DLLs match byte-for-byte across the
two distributions; those copies are not independent vendor implementations.

- `DirectX.cab`, SHA-256
  `0e8c0ea0a9bc50012fd9286d8941736f8a99d43af10413f9062db7773199efc2`.
  Member `dsound.dll`: 509440 bytes, SHA-256
  `5e45294c85e5787c77418c72153aa32171e5a6a8ecf68c36231c44473ffcc224`.
  PE32/i386; COFF timestamp `0x40ee6b7f`. RT_VERSION fixed file and product
  versions are **4.9.0.904** in all 17 version-resource language entries.
  Export #1 is `DirectSoundCreate`, RVA `0x2c7df`; export #2 is
  `DirectSoundEnumerateA`, RVA `0x2d554`. Neither is a forwarder.
- `dxnt.cab`, SHA-256
  `1cd52d218757a6108108ed7daa1f96aff4ebcc738888979f74126b983834d579`.
  Member `dsound.dll`: 381952 bytes, SHA-256
  `11fdb7fae1b407a081003308bdaaac6bbb5f50ba9b0f852de8322a1b1c7ce8a5`.
  PE32/i386; COFF timestamp `0x40ee6b7c`. RT_VERSION fixed file and product
  versions are **5.3.1.904** in all 16 version-resource language entries.
  Export #1 is `DirectSoundCreate`, RVA `0x224cc`; export #2 is
  `DirectSoundEnumerateA`, RVA `0x22fd9`. Neither is a forwarder.

These are exact identities of the locally supplied artifacts, not an
Authenticode validation or independently authenticated distribution chain.
The COFF timestamps and embedded versions are recorded fields, not proof of
release dates. No binaries were downloaded, installed or executed.

## Search, extraction and checks

The bounded search listed every CAB below the supplied package root: 12 CABs,
all successfully listed with `bsdtar -tf`. Four contained `dsound.dll` (the two
archives above, each duplicated across base/expansion media). The other eight
CABs had no DSOUND filename match. Because matching packaged DLLs were found,
no whole-machine search or unrelated Windows/Wine DLL substitution was needed.

Private artifacts live exclusively under ignored
`build/w32-audio-export-evidence/`: `cab-search.json`, CAB member lists,
`<distribution>/<cab>/dsound.dll`, adjacent `llvm-readobj.txt`,
`export-facts.json`, `verify.py`, `inputs.json`, `frozen/`, and
`prior-abi-drift.json`. Tracked documentation contains facts, not binary dumps.
The seven frozen task inputs include the sealed guest image, ABI JSON,
production catalogue and four audio documents.

Actual extraction/inspection argv, applied separately to each matching CAB:

```sh
bsdtar -tf "$cab"
bsdtar -xOf "$cab" dsound.dll > "$private_dll"
llvm-readobj --file-headers --coff-exports --coff-resources "$private_dll"
```

Here `$cab` is one of the four paths specified above and `$private_dll` is its
corresponding task-private path. Tools were existing bsdtar/libarchive 3.8.9
and LLVM 22.1.8. An initial `objdump -p` attempt returned exit 1 on the first
DLL; it supplied no acceptance evidence. LLVM inspection succeeded for all
four. The private Python stdlib verifier independently reads PE export name,
ordinal-index and address tables, checks non-forwarded nonzero entries, and
walks RT_VERSION to VS_FIXEDFILEINFO. Version identity is not inferred from a
filename or a signature found by scanning arbitrary bytes.

Executed from the repository root:

```sh
nice -n 10 python3 build/w32-audio-export-evidence/verify.py
python3 tools/repo_guard.py tree
git check-ignore build/w32-audio-export-evidence/verify.py
```

Output:

```text
Diablo.II.Lord.Of.Destruction.v1.14b/DirectX.cab 4.9.0.904 PASS #1 DirectSoundCreate; #2 DirectSoundEnumerateA
Diablo.II.Lord.Of.Destruction.v1.14b/dxnt.cab 5.3.1.904 PASS #1 DirectSoundCreate; #2 DirectSoundEnumerateA
Diablo.II.v1.14b/DirectX.cab 4.9.0.904 PASS #1 DirectSoundCreate; #2 DirectSoundEnumerateA
Diablo.II.v1.14b/dxnt.cab 5.3.1.904 PASS #1 DirectSoundCreate; #2 DirectSoundEnumerateA
PASS sealed Game.exe hash; existing evidence flags unchanged; production ordinals unknown
Task input drift: []
PASS 4 CAB members; 2 distinct DLL hashes; independent PE exports/version resources
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
build/w32-audio-export-evidence/verify.py
```

The verifier rehashes all 12 original CABs, re-extracts four members in memory,
and compares them with the retained DLLs. At inspection, all extant inputs in
the previous ABI JSON's `source_sha256` also matched (`Prior ABI live drift:
[]`). No compiler, aggregate suite, canonical archive or boot run was used.
The verifier requires the private local package and frozen evidence; it is not
a fresh-checkout public test.

## Relationship to sealed guest evidence

The live `priv/game/1.14b/PC/Game.exe` matches the sealed SHA-256
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
The existing [ABI facts](../../metadata/abi/game_audio_imports_verified.json)
record only `DSOUND.dll` ordinal imports: #1 at IAT `0x006cd05c` and #2 at
`0x006cd060`. Their guest callsite contracts remain stdcall/3 arguments/12
bytes and stdcall/2 arguments/8 bytes, respectively. The ANSI enumeration
callback is stdcall/4 arguments/16 bytes. Export tables corroborate identity;
the existing guest/SDK evidence supplies the signatures and cleanup contracts.
No new disassembly or guest execution was performed here.

A PE import DLL name and ordinal do not pin a Windows system DLL version.
The evidence therefore supports the two exact bundled versions above; it does
not assert that either was loaded in an unobserved reference run. If the
catalogue policy requires that stronger claim, the precise missing artifact is
the reference run's loaded x86 DSOUND.dll, with SHA-256, version and module-load
provenance tying it to that same Game.exe. That claim cannot be manufactured
from the game's import table.

## Concrete activation prerequisites and owner handoff

1. The catalogue/ABI owner must review this artifact scope and add its hashes,
   archive/member provenance and ordinal facts to the existing evidence record.
   Correct the older no-DLL statement and distinguish bundled export proof
   from a reference-run DLL match. Do not silently flip flags without linking
   the evidence. No evidence-policy exception is requested by this task.
2. Only the authorized catalogue owner may change the exact `dsound.dll` #1/#2
   records in `metadata/win32-import-contracts.json` and regenerate the
   production contract table. Retain stdcall/3/12 and stdcall/2/8 with the
   previously verified parameter/return contracts. Named registrations do not
   replace ordinal records. Installed catalogue checking must remain active;
   an unknown convention must still fail closed.
3. Sole boot/canonical owner **w31-town-exit** must deliberately integrate and
   validate the accepted contracts with the complete game/audio target union,
   including supplements, passed to both dispatch and gfx. Keep the union
   alive through gfx uninstall and dispatch retirement. Check collisions and
   all initialization failures.
4. Freeze registration order, preserve broad Bink stubs/callbacks, then use the
   explicit audio replacement policy. Abort on partial registration failure;
   close does not roll back the registry. Choose one MIX output owner and
   retain the adapter/arena until guest producers stop and output callbacks
   join. Follow [binding](../fleet/GAME_AUDIO_BINDING.md),
   [composition](../fleet/AUDIO_COMPOSITION.md), and
   [asynchronous lifecycle](../fleet/AUDIO_ASYNC_LIFECYCLE.md) requirements.
5. The boot owner must verify a frozen sound-enabled guest path without `-ns`,
   with the actual production catalogue and lane order installed, checking
   ordinal calls, stack recovery, COM/gfx retention and orderly shutdown.
   Authored fixture success does not establish this. Physical sound, optional
   3D/EAX behavior and Bink movie audio remain separate acceptance claims.

This task changes no runtime, imports, ABI metadata, generated tables, build
rules, Apple CMake, boot, public headers, portable fixture runner or decoder
bridge. Existing owner assignments in older handoffs are historical; the
current task's ownership list governs integration.
