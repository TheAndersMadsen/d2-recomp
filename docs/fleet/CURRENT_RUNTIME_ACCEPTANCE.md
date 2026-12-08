# Current runtime acceptance — wave29

2026-10-07, w29-current-runtime. Four selected portable fixture link sets passed
independently against one frozen package on Linux aarch64. This accepts the
bounded memory recovery, optional Bink lifecycle, optional audio binding and
SDL coordinate fix regressions below. It does **not** accept a combined running
game/session, active metadata query, whole repository, or production activation.

No applicable AGENTS.md was present. Read [fleet rules](../FLEET.md),
[coordination](README.md), and [wave28](../FLEET_WAVE28.md)/
[wave29](../FLEET_WAVE29.md) ownership before work. Runtime and shared build
files stayed read-only; no git writes, installs, nested agents, schedules,
canonical, boot, or aggregate execution. Explicit task scope supersedes the
fleet's generic full-build instruction. Sole boot/canonical owner remains
w26-registry-reload; Apple CMake remains w28-identity-repair; cine.h/ffmpeg
remain w28-cine-metadata-query. Concurrent wave29 composition/window fixtures
are not included or pre-accepted.

## Frozen package and selection

Private evidence: `build/w29-current-runtime/run-l6hre1gh/`. `frozen/` contains
70 files: 68 current copied project inputs plus two explicitly excluded old
decoder files. Runtime headers were copied as a directory closure; this manifest
records copied inputs, not a claim that every header was compiled. Four source
link sets are enumerated exactly in the manifest below. System headers, Clang,
SDL and their shared libraries are external and not vendored/hash-pinned.

`manifest.json` SHA256:
`e753b00dbcaa3c36548e9b0beef0135ca195477acf23e7a43feb231b1e43fe2a`.
Its complete contents are retained below for review without private artifacts.
Hashes establish byte identity, not provenance approval or behavioral coverage.

The decoder header/source were read from the explicitly named reviewed baseline
`build/w26-bink-review/real-ktf4mi97/frozen/`, checked against that run's
`hashes.json`, and copied byte-for-byte. They are **not linked, included by these
fixtures, or executed**. No live decoder metadata implementation enters the
package. The optional lifecycle contract uses `cine_binding.h`, independently
of `cine.h`; the Bink fixture supplies explicit authored backend metadata.
Neither old decoder behavior nor new metadata queries are re-verified here.

The selected recipes come from [memory review](MEMORY_ADMISSION_REVIEW.md),
[Bink review](BINK_BINDING_REVIEW.md) and its retained lifecycle runner,
[audio binding](GAME_AUDIO_BINDING.md), and [input fix](GAME_INPUT_PATH.md).
Their published source sets were reused in a private sequential runner; only
one Clang ASan/UBSan configuration per component was selected. No historical
GCC/plain/helper/core-only suites, negative controls, real media or aggregate
were repeated. This avoids duplicating existing owner matrices while exercising
shared memory, callback cleanup, registry state and the full fixed input path.

## Exact execution and results

Executed from repository root:

```sh
nice -n 10 python3 build/w29-current-runtime/verify.py
```

Actual output (blank lines removed):

```text
RUN build/w29-current-runtime/run-l6hre1gh
memory {'compile_exit': 0, 'run_exit': 0} memory admission integration: flat PASS (5 call scenarios; both setters reject same/changed pair)
memory admission integration: arena PASS (5 call scenarios; both setters reject same/changed pair)
parent returned once; abandoned child epilogues skipped; retired children stale; CPU hooks bypassed
legacy negative retains two owners until explicit teardown; no production tracking or guest resume
bink {'compile_exit': 0, 'run_exit': 0} bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
audio {'compile_exit': 0, 'run_exit': 0} game audio binding: PASS merge, explicit cached import precedence, SDL failure/retry, PCM, close/reopen, two arena cycles (196 checks)
input {'compile_exit': 0, 'run_exit': 0} game_input_path_test: 2091 checks, 0 failures (all contracts)
drift: ['platform/host/cine.h', 'platform/host/cine_ffmpeg.c']
```

All four compile logs are empty and all run logs contain no sanitizer diagnostic.
Environment: Clang 22.1.8, SDL3 3.4.16, Linux aarch64. Compiler argv for each
lane is stored in `<lane>.command.json`; stdout/stderr in `<lane>.compile.log`
and `<lane>.run.log`; exit codes in `results.json`. Each compiler and executable
ran sequentially under `nice -n 10`; compile timeout 300 seconds, run timeout
30 seconds. Leak detection and fail-fast ASan/UBSan were enabled.

Exact common compiler flags, from cwd `<run>/frozen`:

```text
nice -n 10 clang -D_DEFAULT_SOURCE -std=c11 -O1 -g -Wall -Wextra -Werror
-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
-Iruntime/include -Iplatform/host
```

Append the manifest's ordered `lanes[NAME]` source list and `-pthread -lm`.
Audio additionally uses `-fno-strict-aliasing`,
`-Wl,--wrap=SDL_PutAudioStreamData` and
`-Wl,--wrap=SDL_ResumeAudioStreamDevice`. Audio/input append the existing
`pkg-config --cflags --libs sdl3` output. End with `-o <unique-output>/NAME`.
Run with `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1`. This describes the exact portable focused
recipes, not a full aggregate. A fresh checkout lacking excluded baseline bytes
cannot reconstruct those two files from hashes; it can still run the four
listed source sets after separately approving current byte identities.

## Drift and earlier acceptance comparison

All 68 current-freeze inputs still matched at completion. The only differences
against the working tree were the intentionally frozen `cine.h` and
`cine_ffmpeg.c`: live header adds `d2r_cine_bink_metadata`, validity bits and
`d2r_cine_get_bink_metadata`; live decoder contains active query implementation.
These differences are exclusions, not accepted upgrades or test failures.
`drift.json` retains the exact list. Missing inputs and accepted source drift
fail the manifest checker; excluded drift is reported separately only in its
explicit current-tree mode.

Every selected C source matched its prior published frozen package. Common
copied input comparisons also matched: memory 8 files against
`build/w26-memory-review/integration-b9xp7cpw/snapshot/`; Bink 53 against
`build/w26-bink-review/verify-9tz0vu3t/frozen/`; audio 56 against
`build/w26-audio-wiring/run-m88nam8_/source/`; input 51 against
`build/w28-input-fix/run-y3x3ncv0/frozen/`. Counts describe each baseline's
intersection with this package, not missing-file approvals. Detailed baseline
paths/counts/results are in `baseline-comparison.json`.

## Header, API ownership and cleanup review

- `address_space.h` owns opt-in admission. Constructors retain default behavior;
  an active scope prevents memory destruction. After escape, the surviving
  catch must successfully recover/RETIRE before CPU-owner reuse. Failed
  retirement stays locked. This does not unwind native resource owners or make
  arbitrary longjmp safe. The memory fixture composes real activation scopes
  and real load faults on flat and arena memory; audio/Bink tests run with
  default memory behavior, not active admission.
- `cine_binding.h` owns the optional explicit backend contract and dedicated
  guest page range; `audio_stub_adapters.h` owns installed lifecycle callbacks.
  Backend callbacks must return normally and must not reenter. Reset does not
  recycle guest object addresses. Uninstall callbacks before destroy; failed
  unmap returns ownership for retry. Arena-owner release closes the decoder
  before freeing retained bytes and nulls the memory pointer, but does not
  free the host binding or clear installed callbacks. Registry reset alone
  does not discharge that owner. The fixture verifies reset and arena cleanup,
  but does not inject an unmap failure.
- `game_audio_binding.h` owns the process-global DirectSound adapter binding.
  Stop/join the guest first, then close/join its unique output owner before
  adapter shutdown and arena release. The direct binding does this output
  order; an Apple session output owner requires its own ordered join.
  Close does not reset imports/targets, and void adapter shutdown cannot report
  an unmap failure. No general admission-safe cleanup guarantee follows.
- Audio registration explicitly replaces cached dsound names/ordinals; Bink
  shares the larger audio-stub import lane. Later competing registration can
  overwrite earlier entries. Do not remove the entire stub lane to install
  DirectSound. Approval flags do not themselves establish vendor ABI facts.
  This run does not expand production ordinal/name acceptance.
- Audio's merged COM target table is caller-owned and must outlive dispatch
  and gfx. Source review of `d2gfx_driver.c` confirms install merges the passed
  base and uninstall restores that borrowed base. Passing the original game
  table at gfx install loses audio targets; freeing the union before uninstall
  risks a stale pointer. That file was read, not part of this compiled package.
  Actual combined audio+Bink+gfx execution remains the separate wave29 owner.
- `host_input.h` owns pointer conversion; `user32_host_input.h` owns the bridge.
  The full input test uses the real mapper, bridge, USER32 queue and arena.
  Original half-open window bounds are checked before scaled division, while
  matched releases and focus cancellation survive. Uninstall input only after
  guest quiescence. This is authored event delivery, not a real SDL window pump,
  OS capture, physical input, or guest WndProc execution acceptance.

Concrete remaining integration risk: a host cannot treat successful memory
recovery or arena destruction as a universal teardown operation. Recovery must
finish before memory retirement, audio callbacks must be joined while memory
is valid, Bink callback/context lifetime must remain valid through explicit
cleanup, and borrowed input/dispatch/gfx references must be retired before
their owners are freed. An escape through an active decoder callback would
violate its normal-return contract. None of the four passing executables
proves that combined failure path. A future composed test should exercise
explicit host cleanup after a recoverable guest memory escape without escaping
through decoder/output callbacks, and verify registry/table lifetime ordering.

## Manifest fixture verification

The owned [manifest test](../../tests/astra_wave29/test_runtime_acceptance_manifest.py)
checks exact lane selection, required headers, digest syntax, path traversal,
missing/tampered files and separation of excluded metadata drift. Default tests
use authored temporary bytes and validate this report's manifest schema; they
never require private binaries, execute runtime code or implicitly accept the
live tree. Explicit audit modes read files only.

```sh
nice -n 10 python3 tests/astra_wave29/test_runtime_acceptance_manifest.py
python3 tests/astra_wave29/test_runtime_acceptance_manifest.py --verify-root build/w29-current-runtime/run-l6hre1gh/frozen
python3 tests/astra_wave29/test_runtime_acceptance_manifest.py --check-current .
python3 tools/repo_guard.py tree
```

Actual manifest-check outputs:

```text
Ran 11 tests in 0.016s
OK
{"accepted_input_mismatches": [], "excluded_decoder_drift": []}
{"accepted_input_mismatches": [], "excluded_decoder_drift": ["platform/host/cine.h", "platform/host/cine_ffmpeg.c"]}
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Excluded decoder drift observed at review (active files may change again):

- `platform/host/cine.h` live SHA256 `7ad850b762715d61aaf81bf8223b144ac5c2ce4b26fa110c451f525c8f4640d9`; excluded baseline SHA256 `b4de0746b7b289ea01b2b3018775548c1e0102b858983ed44466f6d6151fd1f6`.
- `platform/host/cine_ffmpeg.c` live SHA256 `520baf8bcf26df5241bd808ba41ee57e9d69ee566d665b8d9186f16a8f8cd974`; excluded baseline SHA256 `ff6ecf126fb3a4a665546f41b5d27d3599d452ba2846f4dad2dd23d28e43f612`.

## Explicit package manifest

<!-- runtime-acceptance-manifest -->
```json
{
  "schema": 1,
  "lanes": {
    "memory": [
      "tests/astra_wave26/memory_admission_integration_test.c",
      "runtime/src/address_space.c",
      "runtime/src/cpu.c",
      "runtime/src/seh_activation.c"
    ],
    "bink": [
      "tests/astra_wave23/bink_lifecycle_test.c",
      "platform/host/cine_binding.c",
      "runtime/src/audio_stub_adapters.c",
      "runtime/src/winshim.c",
      "runtime/src/address_space.c"
    ],
    "audio": [
      "tests/astra_wave26/game_audio_binding_test.c",
      "platform/host/game_audio_binding.c",
      "platform/host/sdl_audio.c",
      "runtime/src/dsound_adapters.c",
      "runtime/src/mixer.c",
      "runtime/src/winshim.c",
      "runtime/src/dispatch.c",
      "runtime/src/cpu.c",
      "runtime/src/pe_image.c",
      "runtime/src/address_space.c"
    ],
    "input": [
      "tests/astra_wave26/game_input_path_test.c",
      "platform/host/user32_host_input.c",
      "platform/host/sdl_input.c",
      "runtime/src/user32shim.c",
      "runtime/src/address_space.c"
    ]
  },
  "files": {
    "platform/host/cine.h": {
      "sha256": "b4de0746b7b289ea01b2b3018775548c1e0102b858983ed44466f6d6151fd1f6",
      "origin": "reviewed-baseline"
    },
    "platform/host/cine_binding.c": {
      "sha256": "50789a999c533b6567a194b4ac45d045b322cd01fdeb513d76ac8f32cce5920b",
      "origin": "current-freeze"
    },
    "platform/host/cine_binding.h": {
      "sha256": "343dc8040cf7ff8ebd03794c00aa9c0186d6d7c4d4f86083be63639d86122310",
      "origin": "current-freeze"
    },
    "platform/host/cine_ffmpeg.c": {
      "sha256": "ff6ecf126fb3a4a665546f41b5d27d3599d452ba2846f4dad2dd23d28e43f612",
      "origin": "reviewed-baseline"
    },
    "platform/host/game_audio_binding.c": {
      "sha256": "a28aee9825b2b458f3426fbc88b7370ddc59e640e91b12357547d0ac1ddc35ec",
      "origin": "current-freeze"
    },
    "platform/host/game_audio_binding.h": {
      "sha256": "605ef933844aafd21078cea9700206e8adf0587771ceca2f762f69a89b36a92c",
      "origin": "current-freeze"
    },
    "platform/host/host_input.h": {
      "sha256": "5675bebcfb0c45dea55436695c8fe953681a1e96a32f7d7d28154f222c1b0875",
      "origin": "current-freeze"
    },
    "platform/host/sdl_audio.c": {
      "sha256": "d01fea355fdc52c80b76443ffff1d8e81790b685899c2c3269fee0218b688a4c",
      "origin": "current-freeze"
    },
    "platform/host/sdl_audio.h": {
      "sha256": "df3bb41d8154c69c713010f8278348784d8d923072b177c3bdad2f3190a13953",
      "origin": "current-freeze"
    },
    "platform/host/sdl_input.c": {
      "sha256": "aa4490b51c847a8520d150e8b7fda33937a03df178c51a5393876fa2614a6e87",
      "origin": "current-freeze"
    },
    "platform/host/user32_host_input.c": {
      "sha256": "e4c60dce1bba659863ea31a6b101cd15aadbb8102d75d63de91666fac3bca830",
      "origin": "current-freeze"
    },
    "platform/host/user32_host_input.h": {
      "sha256": "8621ae30f2dd1e3441b959052fb02a2a6e45149df5c7290dd392abf15bb081e3",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/address_space.h": {
      "sha256": "183102d8d86cc73cc12cdb71d03bcd08e764cdfdc9b265ed7fe307400a0a0f1b",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/advapi_adapters.h": {
      "sha256": "361977891f720d64365ec7b10ed21e98f6de00286303e5b97f7d086359f77cb7",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/animdata.h": {
      "sha256": "f925ab0decc83da71839bb933018aba314df0f26ad48fabfbf4ff9a6e26bac25",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/asset_io.h": {
      "sha256": "fe7d752a84626c05f4c352978b08816360d35c11bb76bd26da86afc44e568a22",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/audio_stub_adapters.h": {
      "sha256": "f19799c2462b7e194e55afb454413d5e54230956140b74ab786a8a245caa2286",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/cof.h": {
      "sha256": "1c62a82598809e8e7b6642bace117a7104f3ce639e558f77e20b3fab7c49c0da",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/cpu.h": {
      "sha256": "1d59dba84af344ae7d70e1736766f9b73ce77dac54bd89afd69e2e797402c16f",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/crt_native.h": {
      "sha256": "471a4eb25b883cf8db8d47911a3b211615366b2a93c01ccba03e86ecbd9cbe25",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/d2gfx_driver.h": {
      "sha256": "44f8314727811a1cf960381eacd982370ade23e8410167f398b59acdd0cc8ead",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/d2pal.h": {
      "sha256": "63f74d0a7a1656514ffae3af83eb67a0002bb9ca461049812456af893f0d95e5",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/d2s.h": {
      "sha256": "d194ab8a0a6f9260429a120b7ea92d80c691d208577bdc473703ed308f26ebf2",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/d2s_initial.h": {
      "sha256": "35228e3f2aba51d0c9fae8499575e6437d9bc53fabcf6b5102ed892cebf22b8c",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/d2s_itemdb.h": {
      "sha256": "7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/dc6.h": {
      "sha256": "49e52fc47dcffd5f6f3dc8ac3058c45fe5ce2a285f82b9a52f6425632238f6eb",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/dcc.h": {
      "sha256": "07cfd6aeafc582ec07302b144436b7e5fc6ec15803b5fa6c51cbaec8e1862dbd",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/dispatch.h": {
      "sha256": "dea1079c2d34e11e83164bf127195d7f0e5d1f6b1401926f8abad840c23052a8",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/ds1.h": {
      "sha256": "ce50511f4ff16c6aabda6dde5f55c20a26f0fdd02b366dd197a5a3f44a3c589a",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/dsound_adapters.h": {
      "sha256": "dccb8de5466018403559c677e16924321052000414165e121e279702022ee021",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/dt1.h": {
      "sha256": "303a7a28b0b72191de9653a12388a6573eb5145754701b962e7fa6b90751de5e",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/fp80.h": {
      "sha256": "3a400dcd57acaed4bec0c59e731df1838e3727d89f421cac3b5b3b5d64898b60",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/gdi32_adapters.h": {
      "sha256": "aae2963c4c49e6ec6e69aef1dd8c0691fa86efb5fb96e06fc091a1d5bbb1e18b",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/import_gap_adapters.h": {
      "sha256": "ce93917f4c7bcd2a322be656de9c4c6aaa2c491ca9e47acab9db7e8d77b66660",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/kernel32_boot_adapters.h": {
      "sha256": "12a7be8fda6222623eee640cb4596a64781fba8174ad397142d7cabb5f719af2",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/kernel32_files_adapters.h": {
      "sha256": "e2a9ff2a5e2d7e789c5c0d3d7cbf1634727eb10788e895053fac284a91dbaf50",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/kernel32_memory_adapters.h": {
      "sha256": "d0b483459a1a384604a4cd4e5266d3b5a86018ae61c24a54a44470a0bfa93b0b",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/kernel32_process_adapters.h": {
      "sha256": "714b26b81b2e2af156b347ef78078ff59a193bd835770862bcf2b9cdc75c8f52",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/kernel32_sync_adapters.h": {
      "sha256": "2ace4bc1e1e4f7118813f6f53337f7e56066ab61ff0d7cc9ff20230dade00a9d",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/kernel32_text_adapters.h": {
      "sha256": "5b8e63037636b207fbf39866d34195048f92367f66ebef820675beea71af526a",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/misc_adapters.h": {
      "sha256": "1851e0f3d7d17a12bfc7be6272cca20fe2bfdb6300987ec2b14ea3df561cb658",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/mixer.h": {
      "sha256": "f3a6c34082b0c5e246c8432c43b7daf26103ec99c53238d8924fa78a7dc2b1b9",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/mpq.h": {
      "sha256": "f7332fea9ea3fb45e33d61777820aef1f3054ee49b8156ee06dbf7c4c5aa593e",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/pe_image.h": {
      "sha256": "acc841fbe5728cb663ce7c949448d895aed5766608b9381f1f49fed26e099422",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/raster.h": {
      "sha256": "56af9842c33b517b02e5c7f149fd3892f3b614b9280fb9b2008837ea2159c857",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/seh.h": {
      "sha256": "6c127de6107c39cee647f2cbbf1fe71ce1fca524a764e8cf9c4c1b5128900770",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/seh_activation.h": {
      "sha256": "1ba92780d090c9c7c4a2f5657597687132bcf41506ef95adaf0701de52ce9ce4",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/socket_stub_adapters.h": {
      "sha256": "3e5208c43c4b505b33f27fda9b22749b447264e54dfb5c6aad0ffbe03ae97394",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/teb.h": {
      "sha256": "cd00b9e2e00035404a47bccb5ff7ae6a3df43eb5f1411b879f4ff65dde2429bd",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/unitcomp.h": {
      "sha256": "19b153b52408f0cfa8b87a5840a6c3237afa238f29e4749a8dcd61e8b979bc4c",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/user32_adapters.h": {
      "sha256": "c97027b66a9395d8b311bcf325c83b9ed03fde8b9d2a2a447c0b25869c7ec79f",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/user32shim.h": {
      "sha256": "94c1c5f252609a73196269580bc7c7bf94052ebe6c663d0c17e65654bfc0791d",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/video_driver.h": {
      "sha256": "07b435dd9a714943b5aebb6d8de872b695e9e19c218214fca579070dd50bd56b",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/wavfile.h": {
      "sha256": "add53fed55221249ae570c10b33dcdcf539f981a459baed607cae881f95438da",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/winshim.h": {
      "sha256": "c3ceaaa447606c96ad0c3a4a41c54ad64061d1eb0cb3a0b1daa3012f393e8d2e",
      "origin": "current-freeze"
    },
    "runtime/include/d2r/winsock_adapters.h": {
      "sha256": "f05a303c2426fb4b9965b4430b4a9a695f4eaf1c875423f54e87d73ec691237f",
      "origin": "current-freeze"
    },
    "runtime/src/address_space.c": {
      "sha256": "839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8",
      "origin": "current-freeze"
    },
    "runtime/src/audio_stub_adapters.c": {
      "sha256": "6ea51100fc9b4262bc79eda03e4834ce99d2955bf946d626f9c2a700d7c3d10a",
      "origin": "current-freeze"
    },
    "runtime/src/cpu.c": {
      "sha256": "8aa09967358bbd92bc8d55dcc82edfb0645bd7ce9f81287db729d89cd6cde13c",
      "origin": "current-freeze"
    },
    "runtime/src/dispatch.c": {
      "sha256": "a6350cd5c56f01a3797e84f5a0f4a8849cc00a334ddd127350aae240b6208d28",
      "origin": "current-freeze"
    },
    "runtime/src/dsound_adapters.c": {
      "sha256": "362209922f1fc759f7475a983d5757804719c92d0f7fd87becaaf00927967270",
      "origin": "current-freeze"
    },
    "runtime/src/mixer.c": {
      "sha256": "9ea5967551aa8080d69a3e4a9628f196fbf546524fd743ee30d180fa474b549c",
      "origin": "current-freeze"
    },
    "runtime/src/pe_image.c": {
      "sha256": "87e2bcf3b7e67dfb10f64ec3e4182e6ea42b4e5e2a503edd4ce53049b9397bc0",
      "origin": "current-freeze"
    },
    "runtime/src/seh_activation.c": {
      "sha256": "07a7cae07d93ac6b10ca817d5660509bc898fe4c6b4e6452c7f05f138c8d9906",
      "origin": "current-freeze"
    },
    "runtime/src/user32shim.c": {
      "sha256": "ff01d11aba51827f45ce317cddf2407af473290045b95136e453e2f649f8b2ab",
      "origin": "current-freeze"
    },
    "runtime/src/winshim.c": {
      "sha256": "6aac1c533f4dda708bdebb6e729c0146d0774c21a2223d7f84e24c9d5364ba4c",
      "origin": "current-freeze"
    },
    "tests/astra_wave23/bink_lifecycle_test.c": {
      "sha256": "3dbb412cd0a72fedafb5a87a55a9edc956400dcaf57fa5262ab020cdac457620",
      "origin": "current-freeze"
    },
    "tests/astra_wave26/game_audio_binding_test.c": {
      "sha256": "fb2b1e42ab84bda13f9659f30c93a5ed5ec42b90d98916b3d958c1ed165f5b80",
      "origin": "current-freeze"
    },
    "tests/astra_wave26/game_input_path_test.c": {
      "sha256": "a55303c3149a98553f29a29bdec651641ff4a4dffd18e97988b1f5dc7ed3a563",
      "origin": "current-freeze"
    },
    "tests/astra_wave26/memory_admission_integration_test.c": {
      "sha256": "c2f8ed66f3c7f1be526464119092024110ee2d9a73827e2c44a9986205f56459",
      "origin": "current-freeze"
    }
  },
  "excluded_from_execution": [
    "platform/host/cine.h",
    "platform/host/cine_ffmpeg.c"
  ],
  "baseline": "build/w26-bink-review/real-ktf4mi97"
}
```
