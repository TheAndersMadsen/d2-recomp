# w19-fisttp-decoded — decoded template verification (2026-10-07)

STATUS: done for bounded decoded FISTTP acceptance. No emitter mismatch found;
no pcodelift.py edits. Read entire w18-fp80-lifter status/outbox and fleet
instructions. Preserved inherited dirt, CRT opt-in routes, root standalone
main fix and runtime. No installations, git writes, delegation, shared outputs,
canonical builds, game execution or aggregate gates.

## FILES / READY TO COMMIT

Exact READY list (includes inherited test/doc content):

- tools/recomp/test_pcodelift_fp80.py
- docs/reversing/LIFTER.md
- docs/fleet/status/w19-fisttp-decoded.md
- docs/fleet/outbox/w19-fisttp-decoded.md

Ignored evidence only: build/w19-fisttp-decoded/. pcodelift.py retains all its
inherited modifications and is not part of this agent's new change list.

## VERIFY

Used ghidra-analysis skill. Installed Ghidra 12.1.4, x86:LE:32:default, decoded
locally authored instruction bytes in an in-memory ProgramDB; no persistent
project or game imports. No concurrent headless process. Exact command:

```sh
JAVA_HOME="$HOME/.local/share/ghidra-agent/jdk" GHIDRA_INSTALL_DIR="$HOME/.local/share/ghidra-agent/ghidra_12.1.4_PUBLIC" nice -n 10 "$HOME/.local/share/ghidra-agent/venv/bin/python" build/w19-fisttp-decoded/decode.py > build/w19-fisttp-decoded/decode.log 2>&1
```

Exit 0. Output directory: build/w19-fisttp-decoded/decode-wq3yats6/.
Seven FISTTP templates emitted: three EAX widths, 66 prefix, 67 prefix,
SIB+displacement and absolute RAM. Full raw P-code retained in decoded.json;
provenance.json hashes export, decoder script, application.properties, x86.sla
and ia.sinc. All bytes authored, no private game content used.

```sh
PYTHONDONTWRITEBYTECODE=1 python3 build/w19-fisttp-decoded/verify.py
```

Freezes exactly nine source/header inputs in a new unique private directory;
runs GCC then Clang, one compiler at a time at nice10. Retained run:
build/w19-fisttp-decoded/proof-x80s586n/{inputs.json,result.json,gcc.log,clang.log}.
Each compiler's log:

```text
decoder provenance: PASS (7 raw templates exactly match export)
static contracts: PASS (FIST/FISTTP rejection; evidence gates; FSIN traps; defaults; main harness)
decoder provenance: PASS (7 raw templates exactly match export)
SUMMARY supported=463 failed=0 approximation_probes=0 observed_gaps=0 unexpected_traps=0
SUMMARY supported=463 failed=0 approximation_probes=0 observed_gaps=0 unexpected_traps=0
source snapshot: stable (9 SHA-256 hashes)
```

Both compiler exits 0. Wrapper final output: `live_dependency_drift: []`.
C11 -Wall -Wextra -Werror, O0 and O1/UBSan. Every compile/run command and
stdout/stderr retained under snapshot/build/. The wrapper now also accepts a
fresh decoder JSON path as its first argument and records the copied export's
hash. Decoder script prints each new export's unique directory.

463 = inherited223 + 240 new cases across six supported raw decoded templates.
New expectations check FIP, actual effective addressing, exact integer bytes,
adjacent sentinel bytes, all seven ST rotations, TOP7->0, C1 clearing, sticky
exceptions, unchanged CW, all four RC values and PC24/53/64. Inherited
fraction/zero/range/overflow/QNaN/SNaN/infinity/unnormal expectations retained.
Absolute RAM TRUNC passes without a separate STORE. No emitter fix needed.

```sh
PYTHONDONTWRITEBYTECODE=1 python3 build/w19-fisttp-decoded/negative_control.py
python3 tools/repo_guard.py tree
git diff --check -- tools/recomp/pcodelift.py tools/recomp/test_pcodelift_fp80.py docs/reversing/LIFTER.md docs/fleet/status/w19-fisttp-decoded.md docs/fleet/outbox/w19-fisttp-decoded.md
```

```text
decoder provenance negative control: PASS (changed ST0 rejected)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Diff check exit 0, no output. No exact419/default411+8 rerun claimed; those
remain predecessor results. CRT integration regression is owned separately;
this suite retains its existing default and standalone-main static checks.

## Limits / proposals / next

67 address-size form uses segmentation CALLOTHER id0. Static regression
confirms its existing unsupported userop hook (not a supported dynamic case);
the FISTTP conversion itself passes the exact source/width gate. No hook
silencing, flat-address substitution or segmentation implementation added.

PROPOSALS: none required for this bounded delivery. Segmented address support
would require separately scoped evidence and tests; this result does not
justify broadening the instruction gate or runtime changes.

NEXT: root may integrate the four READY files; only w17-world owns canonical
integration. These decoded authored instructions establish decoder layout
compatibility, not actual game use, hardware equivalence, stack/tag or unmasked
faults, SSE3 feature gating, memory-fault instruction ordering or complete
state save/restore. Current boot still reaches initial save then D2.LNG
failure; no world, Apple launch or multiplayer proof is claimed.
