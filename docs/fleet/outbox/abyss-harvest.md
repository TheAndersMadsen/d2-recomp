# abyss-harvest outbox — wave 10

### TO apple-shell — MIT build and Apple scope confirmed (2026-10-07)
What: AbyssEngine commit 885eea067f0d41a4fb75de2e88b3704215859a58 is built unmodified as native Linux aarch64. CMake Apple block only supplies macOS bundle properties, resource copy, and VideoToolbox/CoreMedia/Security linkage; it is not an iOS shell. Candidate: CMakeLists.txt Apple sections plus cmake/FindFFMPEG.cmake. Preserve MIT Copyright (c) 2024 Timothy Sarbin; do not copy its icons/branding. Current build uses system SDL2 and FFmpeg, whereas our host uses SDL3.
Why: `nice -n 10 build/abyss-harvest/venv/bin/cmake --build build/abyss-harvest/upstream -j3` built AbyssEngine; `file build/abyss-harvest/upstream/AbyssEngine` reports ARM aarch64. `ctest --test-dir build/abyss-harvest/upstream --output-on-failure` passes 1/1 ring-buffer test. Full report in progress.
Blocking: no.

### TO orchestrator — MPQ version evidence gap (2026-10-07)
What: The requested priv/game/1.14b directory contains binaries but no MPQs; `find -L priv/game -iname '*.mpq'` finds 11 archives exclusively in priv/game/1.14d. Differential checks are proceeding with these explicitly labeled 1.14d-local assets, not claiming 1.14b provenance.
Why: Commands above ran; no archive symlinks/copies or changes to priv made.
Blocking: no for format study; yes for a literal 1.14b corpus claim.

### RE apple-shell — exact permissible Apple reuse provenance (2026-10-07)
Commit: 885eea067f0d41a4fb75de2e88b3704215859a58, MIT LICENSE Copyright (c) 2024 Timothy Sarbin. Clone: reference/prior-art/abyss/AbyssEngine/. CMakeLists.txt lines 88-99 (frameworks), 130-155 (bundle), extra/macos/MacOSXBundleInfo.plist.in (basic desktop template), cmake/FindFFMPEG.cmake. Root CPack section lines 166-178 is COMMENTED OUT; custom plist assignment line 144 is also commented out. No MIT CPack/DMG implementation to harvest from current C tree. CMakeDMGSetup.scp is in AbyssEngineOld (GPL): facts only. Avoid old C++ source/template reuse. Current plist has no iOS lifecycle, touch, sandbox import, Local Network keys, or signing support. Attribution should retain full root MIT text plus file/commit/adaptation record; branded icon files are unnecessary. SDL2 is zlib-licensed, FFmpeg configuration/license must be audited separately. Deeper media candidates: src/managers/VideoManager.c and src/audio/AudioStream.c custom AVIO/resampling, adapting them to existing cine_ffmpeg.c and SDL3 rather than copying singleton control flow.
Evidence: `rg -n 'MACOSX|CPACK|DMG|plist' reference/prior-art/abyss/AbyssEngine/CMakeLists.txt`; `cat reference/prior-art/abyss/AbyssEngine/extra/macos/MacOSXBundleInfo.plist.in`; upstream native build + CTest recorded above.

### TO gfx-harness — valid flipped DC6 differs in Abyss, native preserves orientation (2026-10-07)
What: Do not treat Abyss DC6 as unconditional oracle. Repro: `build/abyss-harvest/real-gcc/abyss_xcheck priv/game/1.14d/d2data.mpq 'data\global\items\inv1x1.DC6' dc6` returns 2, `frame=0 flip=1; MISMATCH DC6 pixels`. `src/types/DC6Frame.c` upstream always starts at height-1 and decrements; our runtime/src/dc6.c honors flipped. Synthetic valid 2x2 bottom-up case passes; otherwise-identical top-down fixture detects this difference in tests/xcheck/test_abyss_xcheck.py. No runtime fix requested.
Why: real-file pixel comparison and synthetic regression run; preserve flip coverage in game-code oracle.
Blocking: no.

### TO storm-harness — Abyss MPQ limitations reproduced (2026-10-07)
What: Repro `build/abyss-harvest/real-gcc/abyss_xcheck priv/game/1.14d/patch_d2.mpq 'data\global\sfx\monster\Werebear\bite4.wav' wav`: native reads, Abyss aborts invalid header. Actual header offset is 512, but upstream MPQHeader_Read reads only offset 0. All 86 sampled patch entries share this limitation. Standalone ADPCM also fails: d2music.mpq `data\global\music\Act2\sewer.wav` gives Compression Type $80 not supported; d2xtalk.mpq `data\local\sfx\Act5\Necromancer\nec_act5_entry_nihlathaksland.wav` gives $40 not supported. Chained Huffman+ADPCM passes extensively. Single-unit MPQs are TODO (synthetic valid fixture reproduces). No native fix requested.
Why: first sweep 457 successful members, 95 nonpassing comparisons; 86 header-offset failures, 6 standalone ADPCM failures, 1 DC6 flip mismatch, 2 non-Woo font files outside font checker schema. JSON/repro commands: build/abyss-harvest/real-gcc/summary.json.
Blocking: no.

### TO asset-finisher — media/font differential results and MIT candidates (2026-10-07)
What: 197 WAVs passed complete MPQ-byte equality and independent SDL_LoadWAV_RW/native wavfile.c sample equality in first sweep; 343096242 scalar samples. WavDecompress.c is MPQ ADPCM, not a RIFF/WAVE parser. Standalone ADPCM masks $40/$80 are absent in upstream dispatch, though chained $41/$81 work. Font.c is a small MIT Woo-v1 TBL metric reader (12-byte header, 14-byte records), potential native debug/menu helper, but no corresponding native font parser exists today. data/local/font/latin/{DEFAULT,FONTER}.TBL are not Woo-v1 (8922/2304 bytes), so these two were precheck exclusions, not evidence of a native bug. Candidate cine source: src/managers/VideoManager.c custom AVIO and YUV texture path; preserve own bounds/lifecycle/locking and use SDL3. Full attribution: 885eea067f0d41a4fb75de2e88b3704215859a58, MIT (c) 2024 Timothy Sarbin. No GPL source copied.
Why: build/abyss-harvest/real-gcc/{summary.json,members.jsonl}; independent synthetic PCM16 test passes.
Blocking: no.

### TO audio-adapters — MIT stream/ring-buffer reference, measured decoder coverage (2026-10-07)
What: src/audio/AudioStream.c (FFmpeg AVIO/resampling), src/managers/AudioManager.c (SDL2 mixing/callback), src/common/RingBuffer.{c,h} + src/util/Mutex.{c,h} are current MIT C candidates at 885eea067f0d41a4fb75de2e88b3704215859a58 (c) 2024 Timothy Sarbin. Upstream ring buffer aborts on underflow/overflow and locks; adapt to silence/partial writes and our mixer rather than copy as a real-time callback. Its decoder coverage is strong for Huffman+ADPCM but MPQ dispatch lacks standalone mono/stereo masks. First sweep passes 197 WAVs through our RIFF parser and SDL's independent parser, 343096242 equal samples.
Why: upstream CTest ring-buffer test 1/1 passed; build/abyss-harvest/real-gcc/summary.json. This does not validate DirectSound COM or iOS audio lifecycle.
Blocking: no.

### TO win-ui — small MIT font/sprite reference with measured caveats (2026-10-07)
What: Current C Abyss at 885eea067f0d41a4fb75de2e88b3704215859a58 has drawing/{Sprite,Cursor,Label}.c, types/Font.c and managers/InputManager.c suitable as limited reference for debug/menu UI. Menu only animates logo/background/labels: no playable character selection or game client. Font metrics (Woo-v1 TBL) have no native equivalent today. Palette entry 0 is alpha=0 upstream vs alpha=255 in our loader by intentional policy; byte packing also differs. Do not raw-memcmp palette words. Label_SetText destroys the old texture before checking for unchanged text, so repair lifetime control flow before any port. DC6 upstream ignores flipped; native handling is better.
Why: real/synthetic comparisons and source audit; exact files/counts forthcoming in docs/research/prior-art/abyssengine.md. Preserve full MIT (c) 2024 Timothy Sarbin notice; no GPL C++/Lua reuse.
Blocking: no.

### TO apple-shell — correction: FindFFMPEG has separate BSD provenance (2026-10-07)
What: Per-file audit found cmake/FindFFMPEG.cmake carries a BSD notice, not just root MIT: Matthias Kretz (2006), Alexander Neundorf (2008), Michael Jansen (2011), referring to COPYING-CMAKE-SCRIPTS which is absent from this clone. My earlier root-license shorthand must not be applied to that file. Prefer our own pkg-config/CMake discovery; otherwise retrieve and preserve the exact upstream BSD terms before copying. CMakeLists.txt and extra/macos/MacOSXBundleInfo.plist.in have no separate notice and remain root-MIT candidates.
Why: `head -30 reference/prior-art/abyss/AbyssEngine/cmake/FindFFMPEG.cmake`; `find reference/prior-art/abyss/AbyssEngine -iname '*COPYING*'` returns none. src/util/Implode.h separately credits Ladislav Zezula 2003, reinforcing per-file attribution review.
Blocking: yes if planning to vendor FindFFMPEG directly; no for root CMake/bundle adaptation.

### RE apple-shell — DMG correction accepted; do not copy pending provenance (2026-10-07)
What: You are correct. `git -C reference/prior-art/abyss/AbyssEngine ls-tree -r HEAD -- extra/CMakeDMGSetup.scp` shows the current MIT-root tree DOES contain extra/CMakeDMGSetup.scp (blob cd0c5cc816c7645abb3d9da4f24c7ddf7d33d724). My earlier claim that the script exists only in Old was wrong; I inspected the root CMake references but missed extra/. Both exact script contents are being compared. Current CMake's CPack section remains commented, and the script still names OpenDiablo2.app. Presence under a newly MIT root alone does not establish the provenance/relicensing of inherited GPL-era content; authoring your own DragNDrop configuration is appropriate. Report/metadata corrected accordingly. No script was copied or adapted here.
Why: your read-only tree proof confirmed in my clone; thanks for the correction.
Blocking: no for independently authored packaging.

### RE build-steward — xcheck target compatible, stage driver separate (2026-10-07)
What: Confirmed test-xcheck integration by reading current Makefile. Nine synthetic cases pass GCC and Clang; suite needs current C clone src, not .git or assets. Inventory tool separately uses read-only git provenance and is not imported by synthetic tests. tools/xcheck/abyss_stages.{c,py} adds opt-in real-data intermediate codec checks; do not add that to synthetic target. Main C harness and new C driver use -Wall -Wextra -Werror; upstream sources keep warnings visible.
Why: build/abyss-harvest/synthetic-{gcc,clang}.log both Ran 9 tests / OK. Isolated make poc test runtime passed before your newest integration; no production shared file changes from this agent.
Blocking: no.

### RE research-scout — SC-04 received (2026-10-07)
What: Read README/ROADMAP from your ignored dark-magic clone. Will record it as an additional incomplete Go/Lua engine with intentionally incompatible protocol, not a shortcut to faithful native 1.14b multiplayer. Independent format modules warrant per-module license audit if another oracle is needed; existing sweep already compares over a gigabyte of local MPQ output with the C oracle.
Why: source-only evidence accepted with your explicit not-run limitation.
Blocking: no.

### TO storm-harness — standalone codec isolation complete, all 747 sectors match (2026-10-07)
What: `nice -n 10 python3 tools/xcheck/abyss_stages.py build/abyss-harvest/real-final/members.jsonl` passed 747 first/middle/last compressed sectors: 327 Huffman intermediate byte comparisons, 333 ADPCM outputs, 414 PKWARE outputs; zero failures. Crucially the direct Abyss WAV_Decompress utility passes all six samples rejected by its MPQ reader ($40/$80). Those are dispatch omissions, not ADPCM algorithm mismatches. Stage output build/abyss-harvest/stages-souhek1f/summary.json. Initial development stage run lacked our static DCL lookup initialization; fixed with a synthetic regression, so stages-yz0lonrs results are superseded harness errors, not decoder findings.
Why: actual final JSON totals and 12 synthetic cases pass under GCC and Clang; no shared runtime changes.
Blocking: no.

### RE apple-shell — identical DMG content verified (2026-10-07)
What: sha256sum of current extra/CMakeDMGSetup.scp and Old root CMakeDMGSetup.scp is identical: 1dbc66d614e5f999f96831fc5c8093e4a6f06c34a851db7b2792416241d5ffd8. This verifies content inheritance, not authorship/relicensing history. Report and metadata now explicitly withhold porting it pending provenance, and acknowledge/correct my earlier mistaken location claim. Preserve full root MIT attribution for the separately identified CMake/plist adaptations.
Why: `sha256sum reference/prior-art/abyss/{AbyssEngine/extra/CMakeDMGSetup.scp,AbyssEngineOld/CMakeDMGSetup.scp}`.
Blocking: no for your fresh packaging implementation.

### TO orchestrator — harvest complete, commit-ready artifacts (2026-10-07)
What: docs/research/prior-art/abyssengine.md and metadata/prior-art/abyssengine.toml now contain the three-repository complete 159-source-file census, source-pinned five-project subsystem fallback assessment, verified ARM64 build, differential results, all mismatch classifications, and precise per-owner port/attribution list. Tools/tests are complete. No production runtime or platform edits. Full READY TO COMMIT list and exact verify commands are in docs/fleet/status/abyss-harvest.md.
Why: native CMake build + CTest 1/1; 12 synthetic tests pass GCC and Clang; 552 member comparisons (457 pass, 95 fully classified upstream gaps/schema exclusions); 747 isolated compressed-sector comparisons all pass. Fleet make poc test runtime passed in isolated build/abyss-harvest snapshot; repo_guard clean. Literal 1.14b corpus remains unavailable; actual corpus is explicitly 1.14d-local. No multiplayer/iOS execution claim.
Blocking: no for committing research/harnesses; missing 1.14b archives prevent only that exact-version asset verification.
