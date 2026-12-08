# w25-audio-check — DONE bounded regression, 2026-10-07

Task: trace DirectSound guest COM -> mixer -> host output using authored PCM.
Runtime stayed read-only. Read fleet protocol, wave24/25 rosters, w15 app-audio
and w12 mixer reports. No applicable AGENTS.md. Inherited dirty work preserved;
no git writes, canonical builds, installations, agents, schedules or aggregates.

## READY TO COMMIT

- tests/astra_wave25/audio_integration_test.c
- docs/fleet/AUDIO_INTEGRATION_GAPS.md
- docs/fleet/status/w25-audio-check.md
- docs/fleet/outbox/w25-audio-check.md

New test uses actual guest COM dispatch, wrapped streaming PCM updates,
Unlock publication, loop/chunk boundaries, stop/resume, pause, one-shot end,
duplicate storage and release. A deterministic host callback checks every
sample. Real Apple audio wrappers and SDL dummy backend are linked; a linker
wrapper checks exact stereo float PCM at SDL_PutAudioStreamData and forwards
to real SDL. No audio_stub/Winshim runtime edits or proprietary bytes.

## VERIFY

Exact executed commands:

```sh
python3 build/w25-audio-check/run-l7zyusio/verify.py > build/w25-audio-check/run-l7zyusio/verify.log 2>&1
python3 build/w25-audio-check/run-l7zyusio/negative.py > build/w25-audio-check/run-l7zyusio/negative.log 2>&1
```

Both exit 0. Frozen compile commands are recorded in
`build/w25-audio-check/run-l7zyusio/verify-5jg3dhs4/*-compile.txt` and
`negative-sz46clil/*-compile.txt`. One nice10 compiler at a time; GCC 16.1.1,
Clang 22.1.8, SDL 3.4.16 on Linux aarch64. C11 O1 Wall/Wextra/Werror; Clang
ASan/UBSan with leak detection and no recovery. Fifteen-second run bounds.

GCC, Clang and Clang ASan/UBSan each printed (exit 0, no diagnostics):

```text
audio integration: PASS guest refill/Unlock isolation, wrap/chunks, stop/resume, pause, one-shot, duplicate/release
audio integration: PASS SDL dummy exact stereo submissions (2 blocks), 4376 checks
```

Negative driver:

```text
wrapped-unlock: exit 1
FAIL line 102: isfinite(out[2*i+ch]) && fabsf(out[2*i+ch]-want)<0.000001f
stop-ignored: exit 1
FAIL line 147: position(b)==4 && status(b)==0
sdl-zeroed: exit 1
FAIL line 179: atomic_load(&bad_samples)==0 && atomic_load(&failed_puts)==0
negative controls: PASS (3/3 deliberately broken implementations rejected)
```

The intentional SDL-corruption run first prints the deterministic phase PASS.
These mutations are only under this agent's private build directory.

To reproduce elsewhere, use the self-contained frozen-copy matrix recipe in
AUDIO_INTEGRATION_GAPS.md. Locally the two commands above recreate unique
outputs from the tested snapshot; they do not validate subsequently edited
peer sources. The published test matches the tested source byte-for-byte.

## Limitations / next

No native runtime bug reproduced; no runtime fix proposed. Not a registered
Makefile/CI lane yet. Linux linker --wrap required; no Apple SDK/hardware,
acoustic output, real game, PE import selection, Bink, codec or stress claim.
Three-second SDL callback liveness deadline can fail on an overloaded host.
One broad-snapshot header drifted: platform/host/cine_binding.h (not included
by the compiled audio closure). Current peer changes are not accepted by these
frozen results. Runtime input hashes: run-l7zyusio/inputs.json; read-only boot
and app audit hashes: audit-sha256.json.

NEXT: w24-world-play establishes live real-adapter registration/COM target
merge and PCM submission, coordinating stub precedence with active Bink owner.
Build owner may register this exact standalone link set; no aggregates needed
for accepting the bounded test package.

Final package checks (exit 0):

```sh
python3 tools/repo_guard.py tree
git diff --check -- tests/astra_wave25/audio_integration_test.c docs/fleet/AUDIO_INTEGRATION_GAPS.md docs/fleet/status/w25-audio-check.md docs/fleet/outbox/w25-audio-check.md
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Owned whitespace check also inspected untracked contents directly, and the
fresh-checkout recipe passed `bash -n`. Final drift is still only the unused
cine_binding.h header. Publication hashes: run-l7zyusio/published-sha256.json.
