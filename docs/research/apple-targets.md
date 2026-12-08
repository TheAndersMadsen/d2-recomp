# Apple Targets: macOS / iOS / iPadOS — Platform Research

*Part of the d2-recomp research fleet. Status: current as of late 2025–2026. d2-recomp statically recompiles Diablo II (x86 32-bit Windows) into portable C; this doc covers what it takes to ship that C on Apple platforms.*

---

## 1. Execution model, architectures, minimum OS versions

### 1.1 What Apple platforms forbid (and why it doesn't hurt us)
- **No runtime code loading:** iOS apps cannot `dlopen` third-party code or ship Mach-O code that wasn't signed into the app bundle; App Review Guideline 2.5.2 forbids apps executing downloaded code (<https://developer.apple.com/app-store/review/guidelines/>). A recompiled binary is fully AOT — all game logic is plain C in the app binary. No issue.
- **No JIT / W^X:** iOS enforces write-xor-execute; `MAP_JIT` is macOS-only (<https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man2/mmap.2.html>). Since we emit C compiled ahead-of-time (unlike an interpreter/emulator), **no JIT is needed anywhere**. This is the core architectural win of recompilation vs. emulation on iOS.
- **Everything statically linked:** the recompiled D2 core links into the app as a static library/framework. Third-party code (SDL3, FFmpeg, etc.) must be compiled into the bundle at build time — standard practice on iOS.

### 1.2 Architectures
- **iOS/iPadOS:** arm64 only. Simulators: arm64 (Apple Silicon) / x86_64 (Intel Macs).
- **macOS:** build **universal2** (arm64 + x86_64) or arm64-only. Note the deadline: **macOS 26 (Tahoe) is the final release supporting Intel Macs and Rosetta; macOS 27 is Apple silicon only** (<https://9to5mac.com/2026/09/10/apple-now-accepting-app-store-submissions-built-for-ios-27-macos-27-more>). Recommendation: ship arm64-only macOS builds; keep x86_64 only if legacy-Intel demand matters before macOS 27 ships.
- The original i386 PE code is irrelevant post-recompilation; the C output compiles cleanly to arm64 (watch for pointer-width assumptions, `long` being 64-bit, and x87 float semantics in the recompiler's IR).

### 1.3 Minimum OS versions (recommendation)
Apple's floor is low — since Sept 2026 uploads must target iOS 13+; since Apr 2026 apps must be built with Xcode 26 / iOS 26 SDK (<https://developer.apple.com/news/upcoming-requirements/>) — but games should pick a practical floor:
- **iOS/iPadOS 16.0** (covers ~95%+ of active devices in 2025–26; gives us Metal 3 features, modern `UIWindowScene` APIs, Game Controller enhancements). Bump to 17 only if a specific API demands it.
- **macOS 13 Ventura** if we want Intel coverage; **macOS 14+** is reasonable for arm64-only. Recommendation: **macOS 13.0 universal2 floor** initially (matches SDL3's own deployment defaults), revisit when macOS 27 ships.
- Rationale mirrors Android NDK guidance: target the oldest OS that still lets you use the features you need; don't chase the newest, don't sink below the "~2 major versions back" custom.

## 2. Graphics & platform layer: SDL3 vs raw UIKit/AppKit + Metal

### 2.1 Comparison
| | SDL3 | Raw UIKit/AppKit + Metal |
|---|---|---|
| License | **zlib** (permissive, static-link fine, App Store clean) — <https://wiki.libsdl.org/SDL3/FAQLicensing> | none (Apple frameworks) |
| iOS/macOS backend maturity | iOS backend shipped for 10+ years (SDL 2 era) and carried into SDL3; Xcode project + xcframework officially supported (<https://wiki.libsdl.org/SDL3/README-ios>) | always mature |
| Window/events/audio | unified C API, one codebase for both platforms | two divergent shells (UIKit vs AppKit) |
| Metal | **SDL_GPU** has a Metal backend; or drive your own `CAMetalLayer` via `SDL_Metal_CreateView` (<https://github.com/libsdl-org/SDL/blob/main/docs/README-gpu.md>) | direct |
| Controllers | built-in GameController mapping | GameController directly |
| Risk | extra dependency (low: zlib, huge install base) | you write/maintain platform glue twice |

### 2.2 Recommendation: SDL3
For a 640×480 / 800×600, 8-bit palettized 2D game, SDL3 is the right call: zlib license is App Store-trivial; one C platform layer for macOS + iOS + (future) Windows/Linux builds of the same core; mature iOS/macOS backends; C ABI matches our portable-C core. Raw Metal remains reachable — SDL never blocks dropping to `CAMetalLayer`/Metal for the one hot path we care about. Use SDL for windowing/events/audio/controllers; use a **thin custom Metal renderer** (or SDL_GPU) for the framebuffer.

### 2.3 Standard palettized rendering technique
1. **Indexed texture:** 640×480 (or 800×600) `R8Uint` texture holding palette indices.
2. **Palette texture:** 256×1 `BGRA8Unorm` texture (or 256×256 for multiple simultaneous palettes/colormaps, which D2 uses for lighting tints — "unit 6" colormaps).
3. **Fragment shader:** sample index, look up palette, output RGBA. Palette animation (e.g. fire, menus) = re-upload the 256×1 palette row per frame — 1 KB upload, free.
4. **Dirty-rect uploads:** D2 renders in software into its own framebuffer; upload only changed rectangles via `replaceRegion` (<https://developer.apple.com/documentation/metal/mtltexture/1515393-replaceregion>) — typically the UI panel + viewport changes; full-frame upload of 640×480 = 1.2 MB, still trivial.
5. **Lighting:** D2's light radius/colormap effects are palette remaps; implement as a second palette lookup (light-level → colormap sheet texture) in the shader rather than re-indexing on CPU.

### 2.4 Scaling / upscalers
- Default: **integer-scale nearest-neighbor** (640×480 → 2×/3×) with letterboxing; crisp and correct for D2's art.
- Optional smooth: linear sampling at non-integer sizes.
- **xBRZ caveat:** xBRZ (Zenju) is **GPLv3** (<https://sourceforge.net/projects/xbrz/>) — fine only if d2-recomp ships GPL-compatible; otherwise use a permissive scaler (simple EPX/Scale2K reimplementation) or GPU linear. Keep the scaler behind a compile-time switch so licensing stays clean.
- SDL3's `SDL_SetRenderLogicalPresentation` handles logical-size mapping; for the custom Metal path, handle viewport scaling + aspect (640:480 = 4:3) ourselves. Consider a "widescreen stretch" toggle; purists want pillarboxed 4:3.

## 3. Audio

### 3.1 What D2 actually plays (verified)
- **Sound effects & speech:** RIFF **WAV** (22 kHz PCM) stored in MPQs; inside the archive they may be MPQ-compressed, where **WAVs get split into per-channel blocks compressed with IMA ADPCM** (documented in community format studies: <https://github.com/DGX2000/devolo>, <https://pkg.go.dev/github.com/OpenDiablo2/OpenDiablo2/d2common/d2data>). Decode is ~100 lines of C — no codec dependency.
- **Music:** WAV streams inside the MPQ (same formats). **No MP3 in the classic game's core audio path.**
- **Cinematics:** `.bik` Bink files with **Bink audio** (<https://www.radgametools.com/bnkmain.htm>) — decoded with the movie, see §4.
- Classic D2 also supported user-dropped **MP3 files** as a custom soundtrack feature; if we reimplement it, iOS/macOS **CoreAudio decodes MP3/AAC natively** via `AudioConverter`/`AVAudioPlayer` — system-provided, no licensing exposure.

### 3.2 SDL audio vs CoreAudio
- **Recommendation: SDL3 audio** (callback/`SDL_AudioStream` resampling). D2's sound engine (D2Sound.dll) becomes a thin shim: mix PCM in software (as original) and hand SDL float/stereo output. Same code on macOS + iOS.
- CoreAudio directly buys nothing here (we don't need 3D spatialization, AURCP effects, or ultra-low latency); it would fork the shell code per platform. If a specific need arises (e.g. background-audio session policies on iOS), drop to `AVAudioSession` from the iOS shell only.

## 4. Video codecs: Bink/Smacker via FFmpeg (LGPL)

- D2 cinematics are Bink Video (.bik); older Blizzard assets may include Smacker (.smk). FFmpeg has native LGPL decoders for **Bink video, Bink audio, and Smacker** (<https://ffmpeg.org/ffmpeg-codecs.html>) — no Rad Game Tools SDK needed.
- **Licensing mechanics** (per FFmpeg's own compliance checklist, <https://ffmpeg.org/legal.html>):
  1. Build **without** `--enable-gpl` / `--enable-nonfree` (LGPLv2.1+).
  2. **Ship FFmpeg as a separate embedded dynamic framework** (`.framework`/xcframework inside the app bundle) rather than static-linking it into the main executable — this is the standard iOS App Store pattern for LGPL, since the app remains distributable and FFmpeg can be swapped/relabeled independently. Static linking is only OK if you also offer your object files for relinking (impractical on iOS).
  3. Offer FFmpeg source + exact version used (link in app's About/settings screen or website).
- Decoding these codec **decoders** is fine under LGPL; avoid GPL-only components (x264 etc.) — we only decode anyway.
- **Alternatives:** libbinkdec-style community Bink decoders vary in completeness/license — FFmpeg is the maintained, audited choice. If we want zero LGPL footprint, we could decode only the audio track and show a slideshow… not worth it; LGPL dynamic-framework FFmpeg is well-trodden (many shipped iOS games/apps do this).
- Note: FFmpeg can also serve as fallback for any exotic WAV/ADPCM variant, but the C decoders in §3 make that unnecessary.

## 5. MPQ archive reading

- **StormLib** (<https://github.com/ladislav-zezula/StormLib>) is the reference reader/writer — and notably is now **MIT-licensed** (verify per release tag; v9.x repo ships MIT), builds with CMake, and links zlib/bzip2. It is *more* permissive than the LGPL assumed in earlier planning.
- MPQ v1 format is fully documented (<http://www.zezula.net/en/mpq/mpqformat.html>): user-data header, block table + hash table (encrypted with the PKWARE table cipher), file data compressed via **PKWARE DCL implode, Huffman, zlib, and (v2) bzip2**; WAVs additionally use per-channel IMA ADPCM; files identified via 3-slot hash lookups with fixed seeds. D2 also uses patch MPQs (`patch_d2.mpq`) and `listfile` handling.
- **Recommendation for App Store cleanliness:** write a **small clean-room MPQ v1/v2 reader** (~2–3 kLOC: table decrypt, implode/unhuff/unzip/unbzip — bzip2 via the BSD-style libbz2, zlib via Apple's system libz) using only the published format docs. Rationale: (a) full control of the memory model (we want zero-copy region reads), (b) no writer/patch-creation code we don't need, (c) avoids any question about provenance of Blizzard-derived tooling. StormLib (MIT) remains the reference oracle for correctness testing — differential-test our reader against it in CI on desktop.

## 6. App Store review reality (2024–2026) for "bring your own files" games

### 6.1 Precedents
- **April 2024:** Apple amended Guideline 4.7 to allow **retro game console emulator apps** worldwide (<https://developer.apple.com/app-store/review/guidelines/>; coverage: <https://www.macworld.com/article/2290431/apple-now-allows-retro-game-emulators-in-the-app-store.html>).
- **Delta** shipped on the App Store April 17, 2024 — free, no bundled ROMs, users import their own files (<https://www.theverge.com/2024/4/17/24132984/delta-free-emulator-nintendo-gba-n64-iphone-app-store-us>). Dozens of emulators followed.
- **iDOS history** is the cautionary tale: original iDOS pulled 2010, returned 2011; iDOS 2 (since 2014) got a 2021 removal threat under **2.5.2** precisely because it *executed imported code* (DOS executables) via File Sharing (<https://appleinsider.com/articles/21/07/22/apple-to-remove-popular-dos-emulator-for-ios-from-app-store>); in June 2024 iDOS 3/UTM were rejected because "PC ≠ retro game console" (<https://arstechnica.com/gaming/2024/06/apple-rejects-pc-emulators-on-the-ios-app-store>), then **iDOS 3 was approved Aug 2024** after the rule reading was revisited (<https://www.theverge.com/2024/8/12/24218754/apple-idos-3-app-store-pc-emulator-rule-change>).
- **Our position is materially safer than any emulator:** d2-recomp contains zero Blizzard code (clean-room recompilation target), executes **no user-supplied code** (D2 MPQs are data: sprites, tables, audio), and needs no JIT. The app is closest to "official PC port ships without assets," not to iDOS. Remaining risks are trademark ("Diablo" must not headline the store listing) and any reimplemented Blizzard-protocol networking (keep Battle.net out of App Store builds).

### 6.2 The safe pattern (BYO files)
- **No bundled Blizzard assets whatsoever** — no MPQs, no palettes, no fonts, no sounds, not even placeholder D2-derived art. First-run flow directs the user to their own legally-obtained D2 files.
- **Import paths:** enable in Info.plist `UIFileSharingEnabled` + `LSSupportsOpeningDocumentsInPlace` (<https://developer.apple.com/documentation/bundleresources/information_property_list/uifilesharingenabled>) so users drop MPQs via Finder/Files; additionally accept Open-in / document picker (`UIDocumentPickerViewController`) and `.d2app`-style archive imports. On macOS: standard open panel.
- **Document a DMCA/anti-piracy stance** in the listing: app ships no copyrighted content, requires user-owned game files, honors takedowns. This mirrors Delta's "not affiliated with Nintendo" posture.
- Do not name it "Diablo" or use Blizzard trademarks/art in icon or listing; review considers metadata (Guideline 2.3.7).

### 6.3 Alternates: TestFlight and EU sideloading
- **TestFlight:** up to 10,000 external testers; external builds still pass App Review but this is a legitimate always-available channel if App Store review stalls (<https://developer.apple.com/testflight/>). Note TestFlight builds expire after 90 days.
- **EU (DMA):** since iOS 17.4/17.5, apps can ship via **alternative app marketplaces and Web Distribution** (developer's own website, notarized; iOS 17.5+/<iPadOS 18) (<https://developer.apple.com/support/dma-and-apps-in-the-eu/>). Fees differ (Core Technology Commission/CTC regime since June 2025). This is a real fallback if worldwide App Store review ever objects, but for us the App Store path is realistic; EU-only distribution shouldn't drive architecture.

## 7. Build system & packaging

- **CMake as the single source of truth** for the portable C core (builds on Linux/Windows/macOS/iOS CI alike). Apple shells:
  - `cmake -G Xcode` generates real Xcode projects (<https://cmake.org/cmake/help/latest/generator/Xcode.html>); for iOS use a toolchain file — **leetal/ios-cmake** is the maintained standard: `cmake -B build -G Xcode -DCMAKE_TOOLCHAIN_FILE=ios.toolchain.cmake -DPLATFORM=OS64` (<https://github.com/leetal/ios-cmake>).
  - **XcodeGen** (<https://github.com/yonaskolb/XcodeGen>) is nicer for the thin *app shells* (Storyboard-free Swift app targets, entitlements, Info.plist, embedding frameworks) via `project.yml`.
  - **Recommendation:** CMake monorepo for the core + third-party (SDL3, FFmpeg) with `-G Xcode`; XcodeGen for the two small Apple app targets (macOS, iOS) that consume the core as an XCFramework. Swift Package Manager is a poor fit as the top level: our core is plain C with platform-specific cc flags, and SPM complicates non-Apple builds.
- **Notarization (macOS non-App-Store) basics:** sign with Developer ID + hardened runtime, `xcrun notarytool submit --keychain-profile`, then `xcrun stapler staple` (<https://developer.apple.com/documentation/xcode/notarizing-macos-software-before-distribution>). App Store path skips notarization (Reviewer-signed). Remove `com.apple.quarantine` attrs from bundle contents before upload (Apple requirement since Feb 2025, <https://developer.apple.com/news/upcoming-requirements/>).
- Keep third-party libs as pinned submodules/CDN downloads; never pre-built binaries (signing + arch requirements).

## 8. Input & platform integration (iOS/iPadOS)

- **Touch for a point-and-click ARPG** — two viable models:
  1. **Virtual cursor:** touch maps to a floating cursor with relative offset (iDOS/trackpad-style). Most faithful to D2's mouse-driven UI (inventory drag-drop, hover tooltips), but feels remote.
  2. **Direct touch (recommended default):** tap-to-move/attack, drag-to-hold (like mobile ARPGs); tap on ground = walk/attack, tap on monster = target, long-press = secondary action; UI panels get touch-sized hit targets. Ship **both**, with virtual cursor as an accessibility/precision toggle — the engine already routes everything through its mouse-event layer, so both are cheap.
- **iPadOS pointer support:** since iPadOS 13.4, trackpads/mice deliver real `UIEvent` cursor moves — feed them straight into the engine's native mouse path; D2 is a natural fit on iPad + trackpad.
- **Keyboard:** hardware keyboards (iPad) map WASD/potion belt/hotkeys directly.
- **Game Controller:** use the **Game Controller framework** (<https://developer.apple.com/documentation/gamecontroller>); SDL3's GameController support sits on top of it on Apple platforms and normalizes mappings across desktop/iOS — use SDL's API and skip raw GCController. Remember SDL's note to weak-link GameController for older simulators (<https://wiki.libsdl.org/SDL3/README-ios>).
- iOS-specific plumbing for the shell: `AVAudioSession` category (playback, mixable off), suspend/resume (save & pause on `scenePhase` changes), State Restoration for long sessions, and Files-app bookmarks to the user's MPQ folder (security-scoped bookmarks, re-resolve on launch).

## 9. Summary of recommendations

| Area | Choice |
|---|---|
| Targets | macOS 13+ (arm64-first), iOS/iPadOS 16+; universal2 optional; no JIT anywhere (AOT C) |
| Platform layer | SDL3 (zlib) for window/audio/events/controllers; custom Metal palette renderer on SDL's CAMetalLayer |
| Rendering | R8 index texture + 256×1 palette texture, dirty-rect uploads, integer-scale default, optional (license-clean) upscaler |
| Audio | SDL audio out; PCM WAV + IMA ADPCM decode in-tree; Bink audio via FFmpeg; CoreAudio only if MP3 jukebox is wanted |
| Video | FFmpeg LGPL (no GPL flags) as embedded dynamic framework + source offer |
| MPQ | Clean-room MPQ v1/v2 reader from published docs; differential-test vs StormLib (MIT) |
| Distribution | App Store with BYO-files (File Sharing + document picker), no bundled assets, DMCA statement; TestFlight and EU Web Distribution as fallbacks |
| Build | CMake monorepo (`-G Xcode` + ios-cmake toolchain) for core; XcodeGen for thin Apple app shells; notarytool for macOS |
| Input | Direct touch default + virtual cursor toggle; SDL GameController (over GCController); native mouse/keyboard on iPad/macOS |

### Source index
Apple: upcoming requirements — <https://developer.apple.com/news/upcoming-requirements/> · App Review Guidelines — <https://developer.apple.com/app-store/review/guidelines/> · mmap/MAP_JIT — <https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man2/mmap.2.html> · EU DMA — <https://developer.apple.com/support/dma-and-apps-in-the-eu/> · TestFlight — <https://developer.apple.com/testflight/> · Notarization — <https://developer.apple.com/documentation/xcode/notarizing-macos-software-before-distribution> · GameController — <https://developer.apple.com/documentation/gamecontroller> · replaceRegion — <https://developer.apple.com/documentation/metal/mtltexture/1515393-replaceregion> · UIFileSharingEnabled — <https://developer.apple.com/documentation/bundleresources/information_property_list/uifilesharingenabled>
SDL: <https://github.com/libsdl-org/SDL> · <https://wiki.libsdl.org/SDL3/FAQLicensing> · <https://wiki.libsdl.org/SDL3/README-ios> · <https://github.com/libsdl-org/SDL/blob/main/docs/README-gpu.md>
FFmpeg: legal — <https://ffmpeg.org/legal.html> · codecs — <https://ffmpeg.org/ffmpeg-codecs.html>
MPQ/D2 formats: StormLib — <https://github.com/ladislav-zezula/StormLib> · MPQ format — <http://www.zezula.net/en/mpq/mpqformat.html> · D2 formats (WAV IMA ADPCM, .bik) — <https://github.com/DGX2000/devolo> · Bink — <https://www.radgametools.com/bnkmain.htm>
Store precedents: Delta — <https://www.theverge.com/2024/4/17/24132984/delta-free-emulator-nintendo-gba-n64-iphone-app-store-us> · 4.7 change — <https://www.macworld.com/article/2290431/apple-now-allows-retro-game-emulators-in-the-app-store.html> · iDOS 2021 — <https://appleinsider.com/articles/21/07/22/apple-to-remove-popular-dos-emulator-for-ios-from-app-store> · iDOS 2024 — <https://arstechnica.com/gaming/2024/06/apple-rejects-pc-emulators-on-the-ios-app-store> / <https://www.theverge.com/2024/8/12/24218754/apple-idos-3-app-store-pc-emulator-rule-change> · macOS 27 Apple-silicon-only — <https://9to5mac.com/2026/09/10/apple-now-accepting-app-store-submissions-built-for-ios-27-macos-27-more>
Build: CMake Xcode generator — <https://cmake.org/cmake/help/latest/generator/Xcode.html> · ios-cmake — <https://github.com/leetal/ios-cmake> · XcodeGen — <https://github.com/yonaskolb/XcodeGen>
Upscaling: xBRZ (GPLv3) — <https://sourceforge.net/projects/xbrz/>
