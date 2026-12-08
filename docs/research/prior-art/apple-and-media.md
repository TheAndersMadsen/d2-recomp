# Prior art: Apple ports, audio, cinematics, input, networking

Agent `prior-art/apple-and-media`, 2026-10-07. Extends
[../apple-targets.md](../apple-targets.md) (platform rules, SDL3/Metal choice, BYO-files
App Store position) and does not repeat it. Machine-readable twin:
[`metadata/prior-art/apple-and-media.toml`](../../../metadata/prior-art/apple-and-media.toml).

Evidence tags: **[V]** verified this session by a command or by reading the file in a
shallow clone (`reference/`, gitignored); **[R]** read from a primary web page or GitHub API
this session; **[S]** secondhand (search-engine summary or a third party's claim), treat as a
lead. No code from any project below is copied into this repo (MIT, see
[../../LEGAL.md](../../LEGAL.md)); licenses decide what we may *link*, not what we may *read*.

## 0. Headlines (things that change plans)

1. **DevilutionX is not reusable code.** Its `LICENSE.md` is the *Sustainable Use License
   v1.0* (internal-business / non-commercial use; distribution only free and non-commercial)
   **[V]**. It is a UX and build-recipe reference only, as is every fork of it (DevilTouch).
   `docs/research/recomp-toolchains.md` should not list it as linkable.
2. **Cinematics are Bink 1 revision `i` with RDFT audio, nothing else [V].** FFmpeg decodes
   every D2 `.bik` we tried with no errors. **There is no `.smk` in any 1.14d MPQ [V]**, so
   Smacker is import-stub-only work. D2's `binkw32.dll` is the 1998-99 RAD build, which
   matters for the `HBINK` struct the guest reads (section 3.4).
3. **Blizzard's own macOS 1.14d i386 Mach-O client exists and has been analysed in public**
   (`jaenster/d2-dedicated-server`, MIT). It keeps the original `__FILE__` assert strings
   (252 distinct source paths, 1,146 anchored functions) that the Windows 1.14d build lacks.
   A cross-version function-naming aid for the reversing fleet (section 6.1).
4. **Apple-platform recomp precedent is real but thin.** Zelda64Recomp ships macOS releases
   (Apple Silicon, macOS 13+, Metal). UnleashedRecomp has macOS, Metal and iOS as open PRs.
   Nothing recompiled has shipped on the iOS App Store. The only App Store precedent for
   "reimplemented engine + user-supplied data" is **ScummVM** (free, GPLv3, since April 2024).
5. **`-w` (GDI) mode has no cinematics even on a real Windows/Wine stack [R]**
   (AppleGamingWiki, CrossOver). That matches BOOT.md section 3.1, where GDI slots 13/14 are stubs.
6. **iOS 14+/macOS 15+ gate LAN play behind Local Network privacy [V]** (TN3179), which
   hits D2's TCP/IP host/join path (section 6.2).

## 1. Recomp/decomp/reimplementation projects on Apple platforms

| Project | License | Apple status (verified) | What we reuse |
|---|---|---|---|
| [DevilutionX](https://github.com/diasurgical/devilutionX) | Sustainable Use v1.0 (non-commercial) [V] | v1.5.5 (2025-10-30) ships `devilutionx-iOS.ipa` (unsigned, sideload via AltStore/Sideloadly), `macOS-universal.dmg`, `intel-x86.dmg`, `tiger-ppc.dmg` [R]. `docs/installing.md` documents only sideloading for iOS; no App Store listing found [V]. | Build recipe, plist keys, touch-pad layout math, MPQ-provisioning UX lessons |
| [DevilTouch](https://github.com/chrissotraidis/deviltouch) | SUL (non-commercial), pins DevilutionX 1.5.5 [R] | iPad-only developer preview, unsigned IPA via AltStore/SideStore/Sideloadly; **no TestFlight/App Store** [R]. 37 stars; README discloses substantial AI assistance. | Best written spec of direct-touch for an isometric ARPG + native import flow |
| [Zelda64Recomp](https://github.com/Zelda64Recomp/Zelda64Recomp) (+ [N64Recomp](https://github.com/N64Recomp/N64Recomp) MIT, [RT64](https://github.com/rt64/rt64) MIT) | GPL-3.0 (port) | `macOS.zip` in v1.2.1/v1.2.2 releases (Aug 2025); needs Apple Silicon or Intel 7th-gen, macOS 13+, Metal Argument Buffers Tier 2 [R]. PR #382 (MoltenVK, 2024-06) closed unmerged; PR #537 "macOS Support" closed 2025-03-14; native Metal in RT64 [R]. | Packaging/path lessons, Metal thread-lifetime bug (below) |
| [UnleashedRecomp](https://github.com/hedge-dev/UnleashedRecomp) | GPL-3.0 | PR #745 "Add support for macOS" merged (opened 2025-03-03); PR #1648 Metal backend open (uses [plume](https://github.com/renderbag/plume) MIT RHI + XenosRecomp MSL shaders, "macOS 15+ for optimal perf"); PR #1767 **iOS port** open since 2026-06-06. Releases (v1.0.3, 2025-04-03) are still Windows/Flatpak only; README FAQ still says "not on the roadmap" [R]. | iOS blockers list (below) |
| [OpenRCT2](https://github.com/OpenRCT2/OpenRCT2) | GPL-3.0 | macOS and Android upstream; **no iOS dir in `src/`** [R]. Community iPad forks: [kkirby/openrct2touch](https://github.com/kkirby/openrct2touch) (source-only preview, BYO data, engine framebuffer through SDL's Metal renderer), [cjgaspari/OpenRCT2-iOS](https://github.com/cjgaspari/OpenRCT2-iOS) | Same architecture as ours: software framebuffer to SDL/Metal, touch gestures into the engine's pointer path |
| OpenTTD | GPL-2.0 | GitHub search found no iOS port [R] | none |
| [ScummVM](https://github.com/scummvm/scummvm) | GPL-3.0 | **App Store**, "ScummVM" by Eugene Sandulenko, free, 9+, listing `id6446184412` [R]; launch April 2024 and "approved because it is an interpreter of reverse-engineered engines with no copyrighted material" are [S] | UX of BYO game data; Bink/Smacker decoders (GPL, FFmpeg-derived) |
| CrossOver / Wine / GPTK / Whisky | Wine LGPL; Whisky GPL-3 (**archived 2025-05-11** [R]) | AppleGamingWiki: D2 "Perfect" on CrossOver 21 (M1) and Wine+GPTK 1.04 (Sonoma); Parallels "Playable". Windowed `-w` needs the launch option; **cinematics are disabled in windowed mode** [R] | Evidence for the `-w` limitation; D2GL supports "MacOS with Wine (Crossover)" [V, README] |

### 1.1 DevilutionX, concretely (all [V] from `reference/devilutionX` @ `dac104b`, 2026-10-03)

- **iOS/macOS build:** CMake with `CMake/Platforms/ios.toolchain.cmake` (`-DPLATFORM=OS64`, zip
  `Payload/` into an IPA; `SIMULATOR64` for Xcode). CI has `iOS.yml`, `macOS_arm64.yml`,
  `macOS_x86_64.yml`; the macOS DMG is a CPack output, **with no codesign/notarize step**.
  SDL2 plus an in-tree SDL3 path (`3rdParty/SDL3`, `SDL3_mixer`, `SDL3_image`).
- **`Packaging/apple/Info.plist` keys:** `UIFileSharingEnabled`,
  `LSSupportsOpeningDocumentsInPlace`, `UIApplicationSupportsIndirectInputEvents`,
  `CADisableMinimumFrameDurationOnPhone` (ProMotion 120 Hz), landscape-only,
  `UIRequiresFullScreen`, `UIStatusBarHidden`, `UILaunchStoryboardName`. Same set our
  apple-targets.md recommends.
- **File provisioning UX (a warning):** `docs/installing.md` has the "copy MPQs via Files.app"
  route **struck through ("may no longer work")**; the working routes are Finder/iTunes File
  Sharing. First launch must run once to create `Documents/`, then it says "cannot find the
  data file". Android adds an "Import Data" and "Check again" button. Lesson: do not rely on
  `UIFileSharingEnabled` alone; add an in-app picker (DevilTouch below).
- **Touch/virtual gamepad:** `Source/controls/touch/{gamepad,renderers,event_handlers}.cpp`
  (~1,300 lines). `VirtualDirectionPad` (circle) bottom-left; a diamond of four circular
  buttons bottom-right (primary right, secondary top, spell left, stand-ground diagonal);
  four rectangular menu-panel buttons top-right (char / quests / inventory / map). Sizes are
  **physical**: `menuButtonWidth = 0.2 in`, `padButtonSize = 0.3 in`, `spacing = 0.1 in` from
  DPI, with a screen-fraction fallback. Pad buttons carry an `isUsable` predicate (hidden
  when a panel needs the space).
- **Gamepad logic is at game-state level** (`plrctrls.cpp`, 2,593 lines: target search,
  inventory/stash grid navigation, spell hotbar, automap, simulated mouse on right stick).
  It reads Diablo's internal structures; we only get that if we read guest memory (section 5).
- **Audio:** SDL_audiolib `Aulib` (SDL2) or `SDL3_mixer` for SFX/music; Smacker video audio is
  pushed through an `SDL_AudioStream` (`SVidInitAudioStream`, `SDL_AUDIO_U8`/`S16LE`).
- **Video:** `3rdParty/libsmackerdec` CMake fetches
  [diasurgical/libsmackerdec](https://github.com/diasurgical/libsmackerdec) (LGPL-2.1) at a
  pinned hash; frames are 8-bit palettised `SDL_Surface`s blitted/scaled to the window, palette
  from `Smacker_GetPalette`. Smacker is 8-bit; **Bink is YUV 4:2:0** so our path is a YUV to
  RGB texture, not a palette blit.

### 1.2 DevilTouch: the best BYO-files and direct-touch write-up [R]

- **No bundled data;** on first launch with no base archive it opens the native Files picker
  automatically, accepts `DIABDAT.MPQ`/`spawn.mpq` (+ optional Hellfire MPQs, multi-select),
  **validates recognised filenames and MPQ headers**, copies lower-cased files into the
  Files-visible `Documents/`, never copies executables/movies/manuals, then lets the engine
  do its own content validation.
- **Direct touch is the default; virtual D-pad is an opt-in overlay** (Settings > Controller >
  Touch Controls). Mapping: tap world = walk/act on tapped target; **press-and-hold keeps
  original held-left-click** (continuous walk/attack); drag = continuously retarget under
  finger; tap ground item = highlight + walk + pick up as one action; tap inventory item =
  lift, tap slot = place; **two-finger tap = native context action** (use potion, transfer
  item); menu rows need select-then-confirm taps; merchant lists scroll by swipe without
  activating the row where the swipe began; hardware mouse/trackpad primary/secondary = left/right
  click; text prompts raise the iPadOS keyboard.
- Distribution honesty worth copying: free Apple Personal Team signing has a short
  provisioning lifetime and a three-app limit; paid membership removes that; neither makes a
  sideload an App Store build.
- Caveat: SUL, so design reference only; minimum iOS 13 (preview IPA) / 15 (source default).

### 1.3 Zelda64Recomp / UnleashedRecomp lessons [R]

- **Metal + threads:** Zelda64Recomp issue #713 (open): clean-exit SIGSEGV in
  `objc_release`/`AutoreleasePoolPage::releaseUntil` because RT64 worker threads create
  autoreleased Metal/Foundation objects **without stable autorelease pools**; draft fix
  rt64 PR #256. Our HOST.md has the game thread rendering on a non-main thread, so every
  per-thread Metal/AppKit touch needs an `@autoreleasepool` (or `objc_autoreleasePoolPush`)
  around the frame.
- **File layout on macOS:** saves under `~/Library/Application Support/Zelda64Recompiled/saves`
  (PR #553), a portable-mode fix (PR #552); Unleashed issue #1721 shows users resent
  Application-Support-only data. Offer both (default Application Support, honour a portable
  marker).
- **Controller hot-plug crash** (#619, closed: 8BitDo reconnect on macOS) means test
  `SDL_EVENT_GAMEPAD_ADDED/REMOVED` churn early.
- **iOS blockers (Unleashed PR #1767):** lock-synchronisation deadlocks/thread starvation
  specific to iOS, sharply lower performance than macOS, and BC/DXT textures only on
  Apple9-family GPUs (A17 Pro+, M-series). **D2 art is 8-bit palettised; there is no BC
  texture issue for us.**
- **Shader path:** both projects write a Metal back-end rather than rely on MoltenVK
  long-term. We need only an index texture plus 256-entry palette (HOST.md section 6), so
  plume/RT64 are overkill; SDL3 + a tiny Metal pipeline stays correct.
- BYO data in all three: ROM chosen from the main menu (Zelda), `DIABDAT.MPQ` pickers
  (DevilTouch), a file dialog (Unleashed, needs a custom iOS path because `nativefiledialog-extended`
  has no iOS support).

### 1.4 What breaks under Wine/CrossOver (useful hints) [R]

AppleGamingWiki's only quantitative notes: D2 runs; `-w` windowed is the working mode;
**windowed mode loses cinematics**. D2GL (GPL-3, in `reference/prior-art/d2gl`) lists
"MacOS with Wine (CrossOver)" and needs OpenGL 3.3. CodeWeavers' publicly reported D2:R
work (MoltenVK + SPIRV-Cross bugs) is about the 2021 remaster, not classic. Wine runs the
game's own `binkw32.dll`/`ijl11.dll` natively, so the codec seams we must replace never
appeared as Wine problems; and Rosetta ends with macOS 27 (apple-targets.md section 1.2), so
this is not a shipping route.

## 2. Audio

### 2.1 What D2 asks the host for (D2-local facts [V])

- `d2sfx.mpq` 2,328 WAVs, `d2speech.mpq` 1,565, `d2xtalk.mpq` 476, `d2music.mpq` 33 WAVs
  (+ 8 `.bik` logo videos packed alongside), `d2xmusic.mpq` 10.
- **Every sampled WAV (random 25 per archive, 10 in `d2xmusic`) fails `tools/mpq.py extract`
  with "compression mask 0x41 / 0x81 ... not implemented"**: mask `0x41` is Huffman + MPQ
  ADPCM mono (sfx, speech); `0x81` is Huffman + ADPCM stereo (music). This is MPQ-level
  compression, not WAV-level; in the game it is decoded by the recompiled Storm code, so only
  *tools* need it. MIT reference: `reference/StormLib/src/{adpcm,huffman}/`.
- `data\global\excel\Sounds.txt` (3,587 rows, columns: Handle, Index, FileName, Volume,
  Group Size, Loop, Fade In/Out, Defer Inst, Stop Inst, Duration, Compound, Reverb, Falloff,
  Cache, Async Only, Priority, Stream, Stereo, Tracking, Solo, Music Vol, Block 1-3):
  **1,284 rows have `Stream=1`** (so streaming DirectSound buffers via Lock/Unlock are the
  common case, consistent with BOOT.md section 3.2); `Reverb=1` on 3,493 rows; `Falloff` in
  {0..4}; `Priority` up to 255 (1,302 rows at 255); `Defer Inst=1` on 1,603 and `Stop Inst=1`
  on 1,197.
- Bink cinematics carry **44,100 Hz stereo 16-bit RDFT audio** (section 3.1).

### 2.2 D2Sound internals and reimplementations

- BOOT.md section 3.2 already lists the DirectSound COM surface D2Sound uses (IDirectSound
  `CreateSoundBuffer/GetCaps/SetCooperativeLevel`; IDirectSoundBuffer 15 methods; 3D/EAX via
  `QueryInterface`, falling back to 2D).
- **D2MOO** (MIT, `reference/prior-art/D2MOO/source/D2Sound`) has **no D2Sound
  implementation**: 142 lines, a `.def` with 71 ordinals `@10000..@10070` of which only
  `OpenSoundSystem`/`CloseSoundSystem` are named [V]. Nothing to reuse; irrelevant for 1.14
  anyway since D2Sound is inside `Game.exe`.
- **OpenD2** (GPL-3, `reference/OpenD2/Engine/Audio_SDL.cpp`, 220 lines): `SDL_mixer`,
  `Mix_OpenAudio(44100, ..., 2, 1024)`, `Mix_LoadWAV_RW`, `Mix_PlayChannel(-1, ...)`,
  `Mix_Volume`. Shows how much of `Sounds.txt` it does *not* implement. Reference only.
- **Riiablo** (`reference/riiablo`, **Apache-2.0** [V]): `audio/Audio.java` plays `Sounds.txt`
  rows through libGDX (`Channel {SFX, MUSIC, ENVIRONMENT, SPEECH}`), `// TODO: Support group
  size`, `// TODO: global vs local sounds`; per-channel volume controllers. A readable
  `Sounds.txt`-semantics example, but incomplete.
- **Wine `dsound`** (LGPL-2.1+) and **[DSOAL](https://github.com/kcat/dsoal)** (LGPL-2.1, DirectSound
  to OpenAL Soft, EAX up to v4) are the only complete DirectSound reimplementations found.
  Semantics reference (play/write cursors, loop wrap, `-10000..0` hundredths-of-dB volume/pan,
  `SetFrequency`) only; LGPL + static-link-on-iOS friction (section 7) makes linking unattractive.
- **Mac 1.14d build:** see section 6.1; it replaced DirectSound with its own Mac audio layer,
  a structural hint that Blizzard kept D2Sound's engine-facing API stable.

### 2.3 Libraries

| Library | License | Use |
|---|---|---|
| SDL3 audio (3.4.18, 2026-10-02) | zlib [R] | Output + `SDL_AudioStream` resampling; same code on macOS/iOS; already our platform layer |
| SDL3_mixer 3.2.4 | zlib [R] | Wrong abstraction: it plays decoded assets, but D2 hands us raw PCM Lock/Unlock rings. Skip. |
| miniaudio | Unlicense OR MIT-0 [V, LICENSE] | Viable single-header alternative device layer; adds nothing over SDL3 here |

**Pattern to adopt:** one SDL3 playback stream; emulate IDirectSoundBuffer in our own small
mixer (float accumulate, per-buffer cursor/loop/volume/pan/frequency, ring write-back for
streaming buffers), as BOOT.md section 3.2 already plans. DevilutionX's `SoundSample` wraps a
mixer; ours cannot because the guest owns buffer layout.

## 3. Cinematics: Bink 1 and Smacker

### 3.1 What D2 ships [V]

- Videos: `d2video.mpq` (441,697,807 B), `d2xvideo.mpq` (110,685,575 B); `d2music.mpq` also
  carries 8 `.bik` (the six logo clips and a localised intro). 16 `.bik` in `d2video`: Blizzard
  logos (`BlizNorth640x240`, `New_Bliz640x480`, `BlizNorth320x480` ...), Act intros/outros in
  **two heights** (`...640x292.bik` and `...640x146.bik`, half height, presumably for
  line-doubling; role unverified).
- Header parse (my script, three files incl. a 183 s Act IV ending): magic `BIK`, **revision
  `i`**, 12 fps, 1 audio track, **44,100 Hz, flags `0xE000`**: 16-bit (0x4000) and stereo
  (0x2000) set, DCT bit (0x1000) clear so **RDFT**; the 0x8000 bit was not interpreted.
- **No `.smk` in any MPQ** (0 matches over d2data/d2char/d2exp/patch_d2/d2sfx/d2music/
  d2speech/d2xmusic/d2xtalk). Smacker (`smackw32`, 6 imports, GDI/DDraw slots 16-18) is
  stub-forever unless a mod ships `.smk`.
- **FFmpeg n9.0.2 on this box:** `ffprobe` reports `binkvideo / BIKi / 640x240 / 12 fps` and
  `binkaudio_rdft / 44100 / 2 ch`; `ffmpeg -i X.bik -f null -` decodes the 640x240 logo, a
  17.8 MB / 2,200-frame ending and a 10.5 MB outro with **rc=0 and no stderr**, 0.3-0.4 s each.
  FFmpeg source read this session: `libavcodec/bink.c` branches on versions `b`, `h`, `i`
  and `k` (and alpha);
  `binkaudio.c` has both `binkaudio_rdft` and `binkaudio_dct`; both **LGPL-2.1+**.

### 3.2 Decoders

| Decoder | License | Scope | Verdict |
|---|---|---|---|
| FFmpeg `bink.c`/`binkaudio.c`/`libavformat/bink.c` | LGPL-2.1+ [V] | Bink 1 (rev `i` verified on D2 files), audio RDFT+DCT; needs `av_tx` RDFT | **Primary.** Configure `--disable-everything --enable-decoder=binkvideo,binkaudio_rdft,binkaudio_dct --enable-demuxer=bink`, no `--enable-gpl/-nonfree`; supply our own AVIO over MPQ/guest memory |
| [Helco/bonkdec](https://github.com/Helco/bonkdec) | **MIT** [R], C# | "i-revision with RDFT audio" tested (Zanzarah), spec-derived from MultimediaWiki, no Bink 2 | Permissive *spec cross-check* for a clean-room C port; wrong language to ship |
| [jbendtsen/bink-audio](https://github.com/jbendtsen/bink-audio) | MIT [R], C (1 file) | Bink audio decoder | Possible audio-only permissive piece; unvetted (0 stars) |
| [1372704087/Bink-Decoder](https://github.com/1372704087/Bink-Decoder) | LGPL-2.1+ [R], C | "bit-exact vs FFmpeg, zero deps" port of demux+video+audio incl. SDL2 player | Same license as FFmpeg with fewer dependencies; 0 stars, <3 months old, unaudited |
| FriskTheFallenHuman/libbinkdec | LGPL-2.1 [R] | FFmpeg-derived (AvP) | Same family |
| ScummVM `video/bink_decoder.cpp` | GPL-3 [V] | "Based on eos' decoder, itself heavily FFmpeg-based" | Not linkable (GPL) |
| [americusmaximus/Yoink](https://github.com/americusmaximus/Yoink) | MIT, **`Bink.h` header carries RAD copyright** [R] | Appears to reimplement **Bink 1.0Q (2000-07-10)** `binkw32` (`Video.cxx` 90 KB, `DirectSound.cxx`, bundled test `.bik`s); decoding not tested by me | **Provenance unclear (RAD notice inside); do not adopt.** Read-only evidence that an `API-shaped` replacement is feasible |
| Riiablo `video/BIK.java`,`BinkAudio.java` | Apache-2.0 [V] | Container + audio only (`BinkVideo.java` is an empty stub; asserts version `'i'`) | Confirms D2 is `'i'`; not a full decoder |
| greg-kennedy/libsmacker, diasurgical/libsmackerdec | LGPL-2.1 [R] | Smacker | Not needed for D2 |
| devbrain/onyx_anim | unspecified | C++20 multi-format incl. Bink1+Smacker, "cross-checked vs ffmpeg" | No license, skip |

**Why not Apple's frameworks:** AVFoundation/VideoToolbox have no Bink support; a one-time
transcode would still need a Bink decoder, and a transcode cache would hold derived Blizzard
assets on user storage (legal gray area, drop).

### 3.3 App Store license mechanics (add to apple-targets.md section 4)

Embedded dynamic frameworks are allowed on iOS and are the common LGPL answer. Historic
arguments (FFmpeg trac #1229, 2012, "LGPL is not compatible with iOS") assumed no dynamic
libraries; they are obsolete, but the "relink" obligation remains if you static-link [S].
VLC is the cautionary precedent: pulled in January 2011 over GPLv2 vs App Store terms, then
returned in 2013 after re-licensing the core to LGPLv2.1+ [S]. Conclusion matches
apple-targets.md: LGPL-only FFmpeg, embedded framework, source offer.

### 3.4 The part prior art does not solve: the `binkw32` ABI seam

- D2's `binkw32.dll` is the **1998-1999 RAD build** (string "Copyright (C) 1998-1999 RAD Game
  Tools"), **68 exports**; the game imports only **9**: `_BinkOpen@8`, `_BinkClose@4`,
  `_BinkDoFrame@4`, `_BinkNextFrame@4`, `_BinkWait@4`, `_BinkCopyToBuffer@28`,
  `_BinkSetSoundSystem@8`, `_BinkOpenDirectSound@4`, `_BinkDDSurfaceType@4` [V].
- The guest will almost certainly read fields of the returned `HBINK` (Width, Height, Frames,
  FrameNum, FrameRate/FrameRateDiv...). Yoink's 1.0Q header shows the layout of the *later*
  struct; the 1999 layout may differ. **Open question for the reversing owner:** which `HBINK`
  fields does Game.exe read and at which offsets (this is a *fact* list, fine to commit), and
  whether `BinkOpen` is given a filename or a memory pointer (`BINKFROMMEMORY` flag), since
  the files live inside MPQs.
- FFmpeg gives us frames; we must allocate and maintain the `HBINK` block in guest memory, and
  implement `BinkWait` (frame pacing at the file's rate), `BinkCopyToBuffer@28`
  (dest, pitch, height, x, y, flags: YUV to 8/16/32 bpp copy with the scale/double flags that
  explain the 146/292 line variants) and `BinkSetSoundSystem` + `BinkOpenDirectSound` (route
  Bink audio to our DirectSound emulator or straight to SDL3).

## 4. How DevilutionX plays Smacker (for pattern, not code)

`play_movie` pauses music, calls `SVidPlayBegin` -> libsmackerdec decodes to an 8-bit
`SDL_Surface`, palette applied per frame, scaled to the window with `SDL_BlitSurfaceScaled`
(linear) when the output is not indexed; audio frames go to a dedicated `SDL_AudioStream` at
the video's rate and bit depth; the loop runs on the game thread, polls SDL events (key down,
mouse up, controller buttons skip; Esc always skips) and pauses/unpauses on window focus
loss/gain, which is the same hook iOS app-switching needs. iOS needs nothing special because it
is all SDL. Our D2 equivalent: slots
13/14 (or the `_Bink*` shim), same shape with YUV planes uploaded to Metal textures.

## 5. Input: touch and controller

### 5.1 Facts

| Source | License | Pattern |
|---|---|---|
| DevilutionX game-controller scheme (docs wiki, `plrctrls.cpp`) [V/R] | SUL | Left stick/D-pad move; A attack/interact; B spell menu; X pick up/open/use; Y cast; L1/R1 = health/mana potions; L2/R2 char/inventory; Select+face = spell hotkeys; right stick = automap or **simulated mouse**; remap via `[Padmapping]` in `diablo.ini` / SDL mapping env |
| D2:R "Crafting the controller experience" (PlayStation Blog, 2021-08-13) [R] | n/a (design doc) | **Pathfinding disabled for stick**, walk/run **toggle**; no cursor, **cone-based scan** showing only the primary target (monster > item > object > player > corpse); **12 skill slots = 6 buttons + 6 behind left-trigger hold**; slow-walk to pick specific loot |
| Project Diablo 2 (mod) [S] | n/a | Search summaries claim "native controller support by default" and a "Menu cursor" mode; `Russianranger/pd2-android` (LGPL-2.1, 0 stars, "vibe coded" Android launcher) documents modes: **Menu cursor** (either stick moves pointer, A click, B/Select Esc, Start/R3 Enter, L3 Tab, D-pad arrows) and **Mouse/keyboard layout** (left stick WASD, right stick pointer, A/B left/right click) [R] |
| Nexus Mods "Diablo 2 (LoD) gamepad profile - Xpadder" [S, page 403] | n/a | Xpadder profile, left stick moves cursor. The community default for 1.0x era |
| Steam Input configs / dedicated D2 gamepad project | | **Nothing found.** No XInput mod project for classic D2 on GitHub (several searches); the controller landscape is mouse-emulation profiles |

### 5.2 Mapping onto our architecture (recommendation)

Recompiled D2 only understands mouse and keyboard, so **all input lives in the host
translator (HOST.md section 4)**. Three tiers, cheapest first:

1. **Touch direct mode = DevilTouch gestures.** Tap = move cursor + click; hold = held LMB
   (D2 walks toward the cursor while LMB is down); two-finger tap = RMB (skill); drag = held
   LMB retargeting; Shift = stand-still modifier as an on-screen toggle.
2. **Controller cursor tier = PD2/Xpadder pattern:** right stick moves the cursor, A/B =
   LMB/RMB, triggers = Shift/Ctrl modifiers, face buttons = F1-F8 skill hotkeys, bumpers =
   belt potions 1-4, D-pad = arrows/Esc/Tab, Start = Esc. Needs per-device-class presets
   (SDL gamepad mapping DB).
3. **D2:R-style smart targeting (later).** Because our guest memory is inspectable, the host
   can read the unit lists and snap the virtual cursor to the nearest valid target in a cone,
   and walk without pathfinding. That is only possible because we recompile instead of
   emulate input at pixel level. Needs struct offsets from the reversing fleet.

DevilutionX's virtual-pad layout (inch-based sizes, `isUsable` hiding) is the right geometry
reference for an *optional* overlay; keep it off by default as DevilTouch does.

## 6. Networking facts (for later)

### 6.1 The Mac 1.14d client (important find, [R])

[jaenster/d2-dedicated-server](https://github.com/jaenster/d2-dedicated-server) (MIT, 27 stars,
active 2026-10-05) maps and runs "Diablo II 1.14d's **macOS i386 Mach-O**" binary directly on i386
Linux (no Wine) as a game server, via a custom Zig Mach-O loader that slides pointers and
binds ~594 imports to host functions or self-naming thunks. Its docs record:

- The Mac build keeps `__FILE__` assertion strings with original build paths (e.g.
  `.../Diablo2/Source/DiabloAll/../Fog/Src/QServer/QServerNT.cpp`): **237 assert-path strings,
  236 files, 1,146 of 11,977 functions anchored, 236 contiguous runs, no file split**. The
  Windows 1.14d build has no such strings. Their `mac-tu-map.md` / `mac-address-map.md` give
  Windows 1.14d `Game.exe` to Mac address pairs (62 of 189 hook addresses confirmed, 35 refuted;
  "the Mac DB is not authoritative", 594 imported vs 11,375 applied names).
- Mac has `StormMac` (`STORM.CPP`, `SFILE.CPP`, `SGDI.CPP` ...), a `mach_override` crash
  handler and its own `MAC_beginthreadex`; no D2Win/GDI seam like ours.
- Mac client app-mode table and `QSERVER_CreateAndInit` flow (below) confirm the TCP/IP
  host path is **in-process**.

For us: a possible *naming* aid (strings to translation units to function ranges) for the
Windows binary, and proof that Blizzard's own port needed a thin HAL. It is not an input to
this project (we recompile the user's Windows files). Whether the user owns a Mac client is
unknown, so treat as read-only reference; legal status of any Mac binary is not ours to assume.

### 6.2 TCP/IP LAN and Battle.net

- **D2 TCP/IP host = the game process runs the server in-process.** Mac analysis [R, third
  party]: "Host Game" sets connection type 8, runs
  `NET_QServer_StartServer -> QSERVER_CreateAndInit(CONNECTIONTYPE_SERVER, 1)`, spawns an
  "OpenServerThread" tick loop; type 9 = join; 6/7 = open Battle.net host/join. No external
  server needed for LAN. Windows equivalent paths need confirmation by our Ghidra team.
- Ports (project docs [R]): D2GS game traffic **TCP 4000**; realm/Battle.net **6112**
  (BNCS+MCP).
- **[PvPGN](https://github.com/pvpgn/pvpgn-server)** (GPL-2.0, last commit 2026-08-08):
  Battle.net emulator; supports **Diablo II / LoD 1.10 through 1.14d** [R].
- **[d2-dedicated-server](https://github.com/jaenster/d2-dedicated-server)** (MIT): "cloud-native"
  `realmd` (replaces PvPGN's daemons; unmodified 1.14d client logs in, creates/joins games),
  `d2gs` headless (injected into `Game.exe` under Wine, or the native Mac Mach-O port), a game
  ingress on :4000; eight-player parties, fleets and ~450 sequential games tested [R, their docs].
  Older emulators exist (Zakamurite/D2GS 1.11b, 2012; PvPGN+D2GS Docker repos).
- **Apple constraint [V, TN3179]:** Local Network privacy (iOS/iPadOS 14+, **macOS 15+**) gates
  outgoing TCP connects to local addresses and receiving UDP broadcast; *accepting* incoming TCP
  does not prompt; it applies to BSD sockets. Need `NSLocalNetworkUsageDescription`; Bonjour
  types in `NSBonjourServices` only if used; **iOS multicast needs a signed entitlement**
  (not on macOS). So LAN host works silently, LAN join prompts once per app.
- App Review: keep the Battle.net client path out of App Store builds (apple-targets.md
  section 6.1); TCP/IP LAN only. Not relevant until WS2_32 is real (BOOT.md section 3.3: M6).

## 7. App Store / legal constraints that bind these choices

| Constraint | Source | Applies to |
|---|---|---|
| 4.7 now reads "retro game console **and PC emulator** apps can offer to download games" and lists 4.7.1-4.7.5 (privacy, filtering/report/block, no extending native APIs to hosted software, an index of software, age gating). Written for emulators with downloadable software; we host none, so 4.7 sub-rules are not triggered, but cite it if review frames us as an "emulator" | Apple guidelines [R] | store review |
| 2.5.2 self-contained bundles: no reading/writing outside the container, no executing downloaded code | [R] | BYO import must copy into the container or use a picker/security-scoped URL; we execute no user code |
| 5.2.1 no protected third-party material, apps from the IP owner or licensee | [R] | no Diablo name/art/sounds in metadata or bundle; ScummVM bundles only free demos |
| 2.3.7 metadata trademarks | [R] | listing and name |
| 2.5.15 apps that let users select files should include Files-app/iCloud items | [R] | picker should be the standard document picker |
| FFmpeg LGPL: embedded dynamic framework + source offer + no GPL/nonfree | apple-targets.md s4, FFmpeg legal | cinematics |
| DevilutionX/DevilTouch: Sustainable Use (non-commercial, no sublicense) | [V] | cannot embed their code in any shipped build; they themselves are sideload-only |
| GPL-3 ports (Zelda64Recomp, UnleashedRecomp, ScummVM, OpenRCT2) | repos | read-only for us (our repo is MIT) |
| Unsigned/un-notarised distribution is the norm for these projects (DevilutionX macOS DMG, Zelda64Recomp zip) | [V] workflows | we should still sign+notarise macOS releases |

BYO-files app precedents, ranked by closeness to us: **ScummVM** (reimplemented engine, App
Store, user supplies data via Files/cloud/LAN) > Delta/RetroArch/iDOS 3 (emulators, per
apple-targets.md) > DevilTouch/openrct2touch (sideload only).

## 8. Gaps and handoffs

- HBINK field reads and `BinkOpen` source (file vs memory) in `Game.exe`: ask reversing/boot.
- `tools/mpq.py` lacks Huffman + MPQ-ADPCM (`0x41`, `0x81`): needed to inspect sound data
  (StormLib MIT is the reference); not needed in-game.
- Verify whether Windows 1.14b's TCP/IP host path matches the Mac flow (connection types 8/9).
- Measure real Metal-on-non-main-thread behaviour on a Mac before committing to the HOST.md
  thread layout (Zelda64Recomp #713 is the warning).
- Whether `ijl11` (JPEG) is on any path is untouched here; libjpeg-turbo (BSD/IJG/zlib) remains
  the plan in BOOT.md section 3.3.

## 9. Top-5 "adopt this"

1. **Bink via a minimal LGPL FFmpeg embedded framework.**
   `--disable-everything` + `binkvideo, binkaudio_rdft, binkaudio_dct, bink demuxer`, custom
   AVIO over MPQ/guest memory, YUV planes to Metal. Evidence: this box's FFmpeg decodes D2
   BIKi/RDFT cleanly. Implement the 9-import `binkw32` shim in front of it; keep `smackw32`
   as failure stubs (no `.smk` exists). Optional phase B: clean-room permissive C decoder from
   MultimediaWiki, using Helco/bonkdec (MIT) as cross-check, if the LGPL footprint ever matters.
2. **DevilTouch's BYO-files flow, with ScummVM as the App Store precedent.** First-run native
   document picker (`UIDocumentPickerViewController` / `NSOpenPanel`), validate by MPQ header
   + known names, copy into the app container (or keep a security-scoped bookmark), never
   bundle Blizzard files, keep `UIFileSharingEnabled`/`LSSupportsOpeningDocumentsInPlace` as
   the secondary route (DevilutionX shows the Files-app route is fragile). Listing: no
   "Diablo", no art.
3. **One SDL3 audio stream + our own DirectSound-semantics mixer; do not adopt SDL_mixer/
   OpenAL.** Reference Wine dsound/DSOAL for cursor and ramp semantics (read-only, LGPL),
   `E_NOINTERFACE` for 3D/EAX, drive behaviour from `Sounds.txt` facts (Stream 1,284;
   Priority; Falloff 0-4; Reverb flag can be ignored initially).
4. **Input as a host-side translator in three tiers:** DevilTouch direct-touch gestures
   (default), PD2/Xpadder-style cursor emulation for controllers, then D2:R-style cone targeting
   by reading guest unit lists. Take DevilutionX's inch-based virtual-pad geometry for the
   optional overlay, off by default.
5. **Ship in stages and copy the macOS hygiene of the working recomps:** macOS first
   (notarised DMG; Application Support saves + portable marker; `@autoreleasepool` around every
   non-main-thread Metal frame per Zelda64Recomp #713; test gamepad hot-plug), iOS via
   TestFlight/AltStore as DevilTouch does, App Store only after the Bink/IP posture is clean;
   gate LAN on `NSLocalNetworkUsageDescription`. **Do not use DevilutionX/DevilTouch code**
   (non-commercial license).

## Sources

DevilutionX <https://github.com/diasurgical/devilutionX> (LICENSE.md, docs/installing.md,
docs/building.md, Packaging/apple/Info.plist, Source/controls/touch/*, Source/storm/storm_svid.cpp,
3rdParty/libsmackerdec/CMakeLists.txt) · DevilTouch <https://github.com/chrissotraidis/deviltouch> ·
Game Controller Scheme wiki <https://github-wiki-see.page/m/diasurgical/DevilutionX/wiki/Game-Controller-Scheme> ·
Zelda64Recomp <https://github.com/Zelda64Recomp/Zelda64Recomp> (PR #382, #537, #552, #553, issues #619, #713) ·
UnleashedRecomp <https://github.com/hedge-dev/UnleashedRecomp> (PR #745, #1648, #1767) ·
plume <https://github.com/renderbag/plume> · OpenRCT2 forks <https://github.com/kkirby/openrct2touch> ·
ScummVM iOS docs <https://docs.scummvm.org/en/latest/other_platforms/ios.html>, App Store <https://apps.apple.com/app/id6446184412> ·
AppleGamingWiki <https://www.applegamingwiki.com/wiki/Diablo_II> · D2GL <https://github.com/bayaraa/d2gl> ·
FFmpeg `libavcodec/bink.c`, `binkaudio.c` <https://github.com/FFmpeg/FFmpeg> · bonkdec <https://github.com/Helco/bonkdec> ·
Bink-Decoder <https://github.com/1372704087/Bink-Decoder> · libsmacker <https://github.com/greg-kennedy/libsmacker> ·
Yoink <https://github.com/americusmaximus/Yoink> · DSOAL <https://github.com/kcat/dsoal> ·
miniaudio <https://github.com/mackron/miniaudio> · SDL <https://github.com/libsdl-org/SDL> ·
Riiablo <https://github.com/collinsmith/riiablo> · OpenD2 <https://github.com/eezstreet/OpenD2> ·
D2MOO <https://github.com/ThePhrozenKeep/D2MOO> (as vendored in `reference/prior-art/D2MOO`) ·
D2:R controller design <https://blog.playstation.com/2021/08/13/diablo-ii-resurrected-crafting-the-controller-experience> ·
PvPGN <https://github.com/pvpgn/pvpgn-server> · d2-dedicated-server <https://github.com/jaenster/d2-dedicated-server>
(docs/mac-tu-map.md, mac-address-map.md, mac-tcpip-host-path.md, native-vs-wine.md, STATUS.md) ·
Apple App Review Guidelines <https://developer.apple.com/app-store/review/guidelines/> ·
TN3179 <https://developer.apple.com/documentation/technotes/tn3179-understanding-local-network-privacy> ·
FFmpeg trac #1229 <https://trac.ffmpeg.org/ticket/1229> · VLC removal coverage (TNW 2011-01-08, MacTrast 2012-11).
