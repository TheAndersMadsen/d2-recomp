# Project-local REA investigation

The project uses [morluto/rea](https://github.com/morluto/rea) through its pinned
`rea-agents@4.1.0` npm CLI. Native instruction inspection and function analysis
have been exercised with real Ghidra 12.1.4 on this Linux AArch64 host. The
installation uses an **experimental local compatibility patch**: stock npm
4.1.0 rejects Linux ARM64. This is verified local compatibility, not an upstream
support claim or proof that the game runs.

## Reproduce the small probes

From the repository root, with the existing package and prerequisites:

```sh
python3 tools/recomp/rea.py prepare
python3 -m unittest discover -s tests/rea -v
python3 tools/recomp/rea.py verify --out build/rea/authored-proof
python3 tools/recomp/rea.py carrier --out build/rea/d2-shr-proof
```

`prepare` only inspects prerequisites and patches the project-local pinned
module. `verify` analyzes an authored nine-byte function in a deterministic
PE32 image. `carrier` reads the exact private Game.exe identified below, copies
one two-byte instruction into an authored register setup/result wrapper, then
analyzes that twelve-byte function. It does not import Game.exe into Ghidra.
Every generated executable, provenance record, error, native result, and log
stays under ignored `build/rea/`. `--out` accepts another directory under this
project's `build/`; symlinks and parent traversal cannot redirect output outside
that boundary. The original module backup has a fixed location under
`build/rea/`, so subsequent runs with a different `--out` remain usable.

The package was installed locally with npm lifecycle scripts disabled. To
recreate that local dependency installation when needed:

```sh
npm install --prefix build/rea/runtime --save-exact --ignore-scripts --no-audit --no-fund rea-agents@4.1.0
```

The wrapper never installs dependencies or modifies global MCP configuration.
The package requires Node `^22.19.0 || ^24.11.0 || >=26.0.0`; this proof used
Node 26.10.0. The source checkout's development Node pin is not the package
consumer requirement. The inspected reference checkout is commit
`c78fe6990bcface6853ac5c11c90df6bc0df562d`; its current source differs from the
published package, so the launcher patches only the known npm distribution.

## Existing prerequisites and patch provenance

The wrapper accepts `GHIDRA_INSTALL_DIR` and `JAVA_HOME`. Its defaults point to
`~/.local/share/ghidra-agent/ghidra_12.1.4_PUBLIC` and
`~/.local/share/ghidra-agent/jdk`. Published REA 4.1.0 checks exact Ghidra
12.1.4 and a 64-bit JDK 21. Both were already installed; the proof used the
existing Temurin 21.0.12.1 JDK.

The local patch adds actual Linux `process.arch === "arm64"` admission only
when an executable little-endian ELF64 AArch64 decompiler is present at
`Ghidra/Features/Decompiler/os/linux_arm_64/decompile` or
`Ghidra/Features/Decompiler/build/os/linux_arm_64/decompile`. It verifies the
ELF class, byte order, executable/shared-object type, and machine number 183.
This host uses the existing `build/os/linux_arm_64/decompile`. It does not
spoof `process.arch`, build native tools, or replace Ghidra binaries. Existing
macOS and x64 admission logic is preserved and covered by modeled host tests;
native probes were executed only on Linux ARM64.

`compatibility.json`, `installation.json`, and `linux-arm64.patch` are retained
in the chosen output directory. The original module is backed up at
`build/rea/GhidraInstallation.js.<original-sha256>.original`. Preparation checks
the package version, original source hash, and any already-patched contents;
an unrecognized package change fails without overwriting the module.

| Artifact | SHA256 |
| --- | --- |
| Original `dist/ghidra/GhidraInstallation.js` | `25299fb45cfbd8cd769fd82f2d84e21f04255f88ea518fa38a5357eec366564c` |
| Patched module | `0165097561a8fcd36e7d7980953033aad98499c8b8eadccc12bc95312ccf25b1` |
| Unified patch | `1b430c58aaac4d4982ba1ba69ad533e50469cbe2990c3d264ce203213a75342a` |

## Verified D2 identity and carrier scope

Stock REA's `inspect-managed-artifact` classified the original
`priv/game/1.14b/PC/Game.exe` as PE32/i386 (`0x014c`), x86, not managed, with
3,590,120 bytes and SHA256
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
That successful evidence is retained in
`build/rea/game114b-pe-classification.json` with evidence ID
`ev_646c8484b0cb6fdc7cd253662093dbfcc1af222a4cfd982a2541ead7cfde3ed3`.
Attempting generic inspection of the containing directory correctly returned
`directory_requires_file`, recorded in `build/rea/game114b-artifact.json`.

The private carrier uses the instruction at original VA `0x42951d`. Independent
PE section mapping gives image base `0x400000`, RVA `0x2951d`, and file offset
`0x2951d`, inside `.text` (section RVA/raw offset `0x1000`). Its two original
bytes appear at carrier VA `0x401007`, file offset `0x407`. Full mapping and
original/carrier hashes are recorded in `carrier-provenance.json`; instruction
bytes and derived native output appear only under ignored `build/`.

The authored fixture SHA256 is
`456605d9d5f8a36a6440584b9e84feb12fa0914515628f111a53c1bed66490ad`;
the D2 carrier SHA256 is
`41e9a5bcf16015681e4046977021f2c96fd84d6cc59db84d5c4607a987853130`.
Real REA decoded the authored ADD and carrier SHR with their exact expected
addresses, bytes, and lengths, and returned function dossiers for the complete
nine-byte/twelve-byte wrappers. Results retain evidence subject hashes,
provider version, limitations, and launcher/probe source hashes.

## Session lifetime and limits

The helper uses the installed SDK's persistent stdio client to run
`rea-agents/scripts/rea.mjs mcp`, explicitly selects the Ghidra provider, and
passes `GHIDRA_INSTALL_DIR`, `JAVA_HOME`, and an isolated ignored `TMPDIR`.
The first native query creates a fresh ephemeral project and auto-analyzes the
target. Native queries on the original Game.exe would consequently trigger
whole-target analysis, even for a single named address. No original-game
native import is included in this proof, and the persistent `agent.gpr` and
canonical recompilation export are not opened or modified.

Ghidra rejects project paths containing the workspace's `.t3` component. On
Linux, the helper holds a directory descriptor and supplies
`/proc/<probe-pid>/fd/<descriptor>` as the temporary directory alias. It verifies
that this alias resolves to its owned directory physically inside `build/`.
Native proof/cleanup verification therefore currently requires Linux `/proc`;
`prepare` can still inspect supported other hosts.

Each probe explicitly calls `close_binary`, awaits SDK transport teardown, and
checks the exact owned process group against REA's recorded run ID, MCP parent
PID, and verified process lineage. A PASS requires those processes to disappear
and the owned temporary directory to become empty. First close errors and
cleanup warnings are retained and prevent PASS; no process-name cleanup is
used. `fixture-report.json` and `fixture-stderr.log` retain failures as well as
successes. The initial `.t3` path failure is preserved under
`build/rea/first-attempt-*`.

REA function dossiers and optimized high P-code do not substitute for the raw
instruction P-code export or the Unicorn differential comparator. The carrier
proof establishes native decoding and function analysis for two copied bytes
in an authored context. It does not establish original-function behavior,
SHR flag correctness, canonical export correctness, or actual game boot.
