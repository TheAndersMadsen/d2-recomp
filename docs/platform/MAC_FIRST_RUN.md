# MAC_FIRST_RUN — from "a Mac with Xcode" to the translated game

Wave 80 (w80-apple), 2026-10-12; inventory-audited and updated 2026-10-15
(make-the-kit-real pass): every artifact referenced below was re-verified to
exist and match the campaign's current state, a pre-flight smoke script was
added (`tools/first_run/smoke.sh` — run it before step 1), and the
campaign-reality section near the end records what works today vs what is
pending. This is the exact, low-risk first-run procedure. Everything here was
authored and proven as far as Linux allows; every step that still needs the
Mac is marked and listed in the gap table.

**Update 2026-12-07 — first Mac session done (iOS simulator).** On an Apple
M5 Pro with macOS 27.0 and Xcode 27.1 the 1.14d bundle compiled with
AppleClang, `d2r-ios` was built for the arm64 simulator, and the game ran in
the iOS 27.1 simulator: title, main menu, a new character named on the
on-screen keyboard, Rogue Encampment, walking, a valid save, and after a
relaunch the saved character loaded again. The recipe is section 7; evidence,
the three app defects it exposed and the remaining limits are in
[`docs/fleet/status/w94-lift100.md`](../fleet/status/w94-lift100.md). Sections
0-6 below are the older macOS-app and physical-iPhone procedure. The macOS
app has since been built on that Mac (section 3) but never launched; the
physical-iPhone path has still not been run. Where the text below says the app
cannot start the game, read it as "without `D2R_APPLE_GAME_LAUNCH=ON`".

**Honest scope of "done" today.** The Apple CMake graph builds the real
translated-game shards (68 generated `game_NNN.c` + 7 authored `world_*.c`
overrides + thunks/targets/contracts, ~390 MB) into `game114b` with the host
compiler, links the authored primary-host libraries, and passes its checks on
Linux aarch64. On a Mac the same graph targets AppleClang. The **app launch
gate stays fatal by design** (`platform/apple/CMakeLists.txt` fatals when
`D2R_APPLE_GAME=ON` reaches the app target): nothing yet calls
`d2r_apple_session_start` with a boot-owned run callback, so today's iPhone
app is the import/controls shell, not a running game. The boot-integration
lane's explicit opt-in `D2R_APPLE_GAME_LAUNCH=ON` downgrades that fatal to a
loud warning and compiles the *wired* start call site into the app
(`D2R_APPLE_BOOT_WIRING` in `app_main.c`): import completion then arms
`d2r_apple_session_start`, and the `boot_run` callback **refuses to boot**
(`D2R_APPLE_BOOT_REFUSED`) until boot-owned runtime startup lands — a
development vehicle, not a playable game; the call-site seam is proven on
Linux by the `apple-app-bootwiring` ctest. First Mac/iPhone
milestones are therefore: (1) library graph green on AppleClang, (2)
platform-check app signed and running on device, (3) game data import
verified — then the boot-integration lane replaces `boot_run`.

## 0. Prerequisites

Mac (Apple Silicon, macOS 13+):

| Tool | Install | Check |
|---|---|---|
| Xcode (full, not just CLT) | App Store | `xcodebuild -version` |
| Xcode license accepted | — | `sudo xcodebuild -license accept` |
| CMake ≥ 3.24 | `brew install cmake` | `cmake --version` |
| Ninja | `brew install ninja` | `ninja --version` |
| SDL3 (static) | nothing: CMake fetches and builds `release-3.4.20` (needs network). Homebrew's `sdl3` installs only the shared library and cannot be used | — |
| zlib, bzip2 | nothing: the macOS and iOS simulator SDKs of Xcode 27.1 include both, and CMake found them there on 2026-12-07 | — |

If CMake does not find zlib/bzip2 in your SDK, `brew install zlib bzip2` and
add `-DCMAKE_PREFIX_PATH="$(brew --prefix zlib);$(brew --prefix bzip2)"` to
the configure line.

iPhone: iOS/iPadOS 16+, unlock-passcode cable connection, and a free Apple ID
signed into Xcode (Settings… → Accounts). Free provisioning is enough for
on-device install (see step 5 limits).

On the Linux box (m1box) the private inputs are:

- `priv/game/1.14b/PC/Game.exe` — the binary the loader boots (SHA256
  `0680e266…52178`, rechecked 2026-10-15).
- The **generated shard tree `build/game/src/` is NOT retained** — completed
  build trees are deleted under the storage-hygiene rule, and it was cleaned
  after the w80 proof. That is expected: the transferable output of step 1,
  `priv/transfer/game-bundle-20261012T061217Z.tar.gz` (53,353,919 bytes,
  SHA256 `580ce598…812e2`, 68 shards + 7 overrides), **is** the artifact —
  guard it. If it is ever lost, regeneration is `tools/recomp/build_game.py
  --lift-only` (docs/reversing/LIFTER.md), which itself needs the canonical
  Ghidra p-code export (`build/ghidra/game114b_pcode.jsonl` — also not
  retained; a full re-export job, not a keystroke).

## 0.5 Pre-flight smoke check (run this first)

`tools/first_run/smoke.sh` is host-side only (no game code runs): it verifies
the kit artifacts and their load-bearing claims (launch gate closed, import
allowlist shape, loader game-control API, identity pins), the Mac toolchain,
your game folder (presence + exact size + sha256 against the tracked 1.14d
identities + MPQ header scan), and the private game bundle. It prints a
`[PASS]/[FAIL]/[SKIP]` checklist; exit 0 = every run check passed. Full
hashing of ~1.9 GB of MPQs takes under a minute on an M1; `--fast` checks
presence + exact size only.

```sh
# on the Linux box (also hash-verifies the private bundle):
tools/first_run/smoke.sh

# on the Mac, with your Diablo II install folder and the transferred bundle:
tools/first_run/smoke.sh --game-dir "/path/to/Diablo II" \
                         --bundle ~/Downloads/game-bundle-*.tar.gz
```

A `[FAIL]` here means "do not attempt the boot": a mismatched Game.exe or MPQ
is exactly the failure the identity gates would hit later, with less context.
If you re-export a new bundle, update the `PINNED_BUNDLE` block at the top of
the script (a stale pin is a loud FAIL, never a silent pass).

## 1. Export the private game bundle (Linux)

**Skip this step if `priv/transfer/` already holds
`game-bundle-20261012T061217Z.tar.gz` and `tools/first_run/smoke.sh` passes
it** — that is the w80-apple export the steps below were proven against
(68 shards + 7 overrides). Re-export only after the shard sources change.

```sh
cd /home/anders/.t3/worktrees/d2-recomp/t3code-0a611284
platform/apple/scripts/export_game_sources.sh
# → priv/transfer/game-bundle-<stamp>.tar.gz
#   priv/transfer/game-bundle-<stamp>.tar.gz.MANIFEST.json
```

The script packs: `game_NNN.c` shards, `world_*.c` overrides (they are part of
the proven boot archive; without them the final link fails on undefined
`f_*` symbols), `game_thunks.c`, `targets.c`, `contracts.c`, `game_protos.h`,
`Game.exe` (identity-gate input only — hashed, never executed as x86), and a
`MANIFEST.json` with every sha256. It refuses to run with missing modules and
warns loudly if no overrides exist.

**These bytes derive from your Game.exe — never commit them; move them by a
private channel** (USB stick, private share). Both gitignored locations.

## 2. Transfer + verify on the Mac

Copy the tarball and its `.MANIFEST.json` to the Mac, then let the build
script unpack and hash-check them:

```sh
cd ~/src                       # wherever you keep the repo checkout
git clone <your private clone of d2-recomp>   # tracked sources only
cd d2-recomp
~/Downloads/game-bundle-*.tar.gz            # keep outside the repo
platform/apple/scripts/macos_build.sh libraries --bundle ~/Downloads/game-bundle-*.tar.gz
```

The script verifies the tarball sha256 against the manifest, stages the bundle
under `build/macos-bundle/` (the CMake guard `d2r_private_path` only accepts
`build/` or `priv/`), re-runs `tools/check_apple_game_identity.py` on
`Game.exe`, then configures:

```sh
cmake -S platform/apple -B ~/d2r-apple-build/libraries -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DD2R_SDL3_PROVIDER=fetch \
  -DD2R_APPLE_CORE_ONLY=ON -DD2R_APPLE_BUILD_CHECKS=ON \
  -DD2R_APPLE_BUILD_SHELL_CHECK=OFF \
  -DD2R_APPLE_GAME=ON -DD2R_GAME_SOURCE_DIR=<bundle> -DD2R_GAME_IMAGE=<Game.exe> \
  -DD2R_APPLE_BUILD_PRIMARY_HOST=ON -DD2R_APPLE_BUILD_RESOURCES=ON \
  -DD2R_APPLE_BUILD_MPQ=ON
```

**Expected output.** Configure ends with
`game114b (1.14b): 68 generated shards + 7 overrides, O2, unity=OFF; shard job pool=1 (D2R_GAME_COMPILE_JOBS)`
(for the 1.14d bundle: `game114b (1.14d): 74 generated shards + 0 overrides, …`).
The shards compile through a Ninja job pool: `-DD2R_GAME_COMPILE_JOBS=<n>`
raises it (7 on an M5 Pro took 83 s for the whole graph, peak RSS about
1.5 GB); other generators ignore the pool, so keep `--parallel 1` there.
Build order (the script runs exactly this): `d2rapple_primary_host`
(`--parallel 3`), then `game114b` (`--parallel 1`, the 75-shard compile is the
long step — tens of minutes on an M1 Max), then `d2r-game-link-check`, then
ctest selecting `apple-translated-linkage` (+ core/arena/lifecycle/mpq
checks). The linkage test prints
`apple translated archive: PASS (<N> targets, <M> import contracts; native linkage only)`.
The identity-check custom target runs before `game114b` and exits 0
(exit 2/3/4 = missing/mismatched/stale — stop and re-export).

On success you have, on the Apple toolchain:
`~/d2r-apple-build/libraries/libgame114b.a` (translated game) and
`libd2rapple_primary_host.a` (authored primary host).

## 3. Build + run the platform-check app on macOS

```sh
platform/apple/scripts/macos_build.sh app
```

This builds the `d2r-macos` bundle **without** the game. It ran on a Mac on
2026-12-07 (Xcode 27.1, with `--build-root` inside the clone): CMake's Xcode
generator configured the project, SDL3 was built from source, the asset
catalog and the icon were compiled, and Xcode signed the bundle ad hoc with
the hardened runtime and the sandbox entitlements; no team was needed. The
Xcode generator builds its Debug configuration, so the bundle is in
`app/Debug/`. **The bundle has not been launched**: what follows is what to
expect, not something that was seen. Run it from Finder or:

```sh
open ~/d2r-apple-build/app/Debug/d2r-macos.app
```

`macos_build.sh play --bundle <tarball>` configures the same bundle with the
translated game linked (`D2R_APPLE_GAME=ON`, `D2R_APPLE_GAME_LAUNCH=ON`). That
mode has not been run. The same configuration was built by hand with Ninja on
2026-12-07 (1.14d, 74 shards: it compiles and links into a 37 MB executable)
and was not launched either, so whether the game starts in the macOS app is
still open.

**Expected:** an 800×600 import/status screen; the folder picker imports a
Diablo II install into Application Support (sandboxed:
`~/Library/Containers/com.d2recomp.d2r-macos/Data/Library/Application
Support/com.d2recomp.d2r-macos/GameData`, per `apple_platform.m` + the
sandbox entitlement); validation rejects wrong files. This is the Mac-side
import milestone.

## 4. iPhone: configure, build, sign (free Apple ID)

```sh
platform/apple/scripts/ios_install.sh --configure-only --team <TEAMID>
open ~/d2r-apple-build/ios/d2r_apple.xcodeproj
```

One-time GUI pass (free profiles are easiest to create from Xcode):

1. Target `d2r-ios` → Signing & Capabilities → confirm your Personal Team and
   that "Automatically manage signing" is on (the CMake config already sets
   `CODE_SIGN_STYLE=Automatic`, bundle id `com.d2recomp.d2r-ios`).
2. Connect the iPhone, select it as run destination, press Run. Xcode creates
   the free provisioning profile and installs.
3. On the phone: Settings → General → VPN & Device Management → trust your
   developer certificate.

`--team` is the 10-character Team ID (Xcode → Settings → Accounts → View
Details). Free-tier limits: apps **expire after 7 days** (re-run from Xcode or
re-install to refresh), max 3 free-signed apps per device, and the paid-only
entitlements (`com.apple.developer.kernel.extended-virtual-addressing`,
increased memory limit) are **not** available — `D2R_IOS_EXTENDED_VA` must
stay OFF (it is OFF by default).

## 5. iPhone: install + launch without the GUI

```sh
platform/apple/scripts/ios_install.sh --team <TEAMID> --udid <UDID>
```

(`xcrun devicectl list devices` prints the UDID.) The script builds via
`xcodebuild -allowProvisioningUpdates`, installs with
`xcrun devicectl device install app`, and launches
`com.d2recomp.d2r-ios` with `devicectl device process launch`.

**Expected:** the start panel (emblem, status text, **Import Game Files**).
This script builds the platform-check configuration, in which no game session
runs. The playable app goes onto a phone with `ios_device_build.sh`
(section 8).

## 6. Provision game data into the app

Required files (the app's compiled allowlist, `apple_assets.c`): 9 required
MPQs — `d2data d2char d2exp d2sfx d2speech d2music d2xmusic d2xtalk
patch_d2` — plus `Game.exe` and `D2.LNG`; `d2video.mpq` / `d2xvideo.mpq`
optional (movies). This matches the proven Linux install
(`tools/recomp/run_boot.py` `INSTALL_BASE_FILES` + 1.14b `patch_d2.mpq`).
`D2.LNG` joined the allowlist on 2026-10-15 (gap A6 closed): it is the PE32
resource datafile the guest maps via
`LoadLibraryExA("D2.LNG", …, LOAD_LIBRARY_AS_DATAFILE)` during boot, so the
app validates it structurally as a Windows x86 PE32 image — locale variants
pass (no identity gate; `tools/first_run/smoke.sh` still pins the tracked
1.14d copy for reference).

- **iPhone:** `UIFileSharingEnabled` is on — Finder → your iPhone → Files →
  **D2 Recomp**, or AirDrop to Files, then use the in-app document picker
  (imports are security-scoped, validated, and copied into
  `Documents/GameData`; `Documents/Saves` for `.d2s`).
- **macOS:** the in-app folder picker on the original install folder
  (`security-scoped` access); files are copied, the install is not touched.

**Expected:** the status screen reports all required files present. (Exact
UI text on device: first Mac/iPhone verification — see gap A4.)

## 7. iOS simulator: build, install, run (verified 2026-12-07)

No Apple ID, team or provisioning is involved: the simulator slice is signed
ad hoc. Needs Xcode with an iOS simulator runtime, plus CMake and Ninja
(`brew install cmake ninja`). SDL3 is fetched by CMake (`release-3.4.20`).

```sh
# once: a simulator of your own (any device type the runtime offers)
xcrun simctl create "D2 Recomp" <device type> <runtime>   # prints the UDID
xcrun simctl boot <UDID>

platform/apple/scripts/ios_sim_build.sh --round <round-name> \
    --bundle priv/transfer/game-bundle-<UTC>.tar.gz \
    --udid <UDID> --game-dir <folder with Game.exe, D2.LNG and the MPQs>
```

The script verifies the bundle against its manifest, runs the identity check,
configures `build/<round-name>/apple/ios-sim` (arm64 simulator,
RelWithDebInfo, `D2R_APPLE_GAME=ON`, `D2R_APPLE_GAME_LAUNCH=ON`), builds
`d2r-ios`, signs it ad hoc, installs it and clones the game files into the
app's `Documents/GameData`. It writes nothing outside `build/<round-name>/`.
Re-running it after a source change rebuilds incrementally and reinstalls;
`--configure-only` and `--skip-build` exist for the obvious cases.

**Expected.** Configure prints the `game114b (1.14d): 74 generated shards …`
line and one warning that the app is experimental. Launching the app (tap its
icon, or add `--launch`) shows the title screen within a few seconds; the
unified log has `Arena check: reserve=4 GiB … commit=ok release=ok` and
`d2r-apple: Game session started.`

**Things that will otherwise cost you time.**

- The app's data container path changes on every install. Never keep it in a
  variable across installs; ask `xcrun simctl get_app_container <UDID>
  com.d2recomp.d2r-ios data` each time.
- `d2r-launch:` lines (preflight, guest exit, CPU traps) go to `stderr`, which
  the unified log does not show. Start the app with a console attached
  (`xcrun simctl launch --console-pty`, or an automation tool's launch console)
  to see them.
- Tap **Keys** to raise the on-screen keyboard (for the character name, say)
  and **Done** above it to put it away. In portrait the keyboard covers the
  key pads, not the game image. The pads and what each key sends are listed in
  [apple.md](apple.md#the-playable-app-wave-94).
- **Exit Diablo II** in the game's own menu ends the app. A guest trap is
  meant to bring back the start panel with a message; that path has not been
  exercised in the simulator.
- Sound is on for a normal launch; `--no-audio` (or `D2R_AUDIO=0`) turns it
  off, and a run bounded with `--max-frames` or `--timeout` is silent unless it
  passes `--audio`. The audio threads run in the simulator; nobody has
  listened to the output yet.

## 8. iPhone: build, sign, install with the game (verified 2026-12-07)

The device sibling of section 7: the same round directory and bundle, the
iphoneos SDK and a real signature.

```sh
platform/apple/scripts/ios_device_build.sh --round <round-name> \
    --bundle priv/transfer/game-bundle-<UTC>.tar.gz \
    --udid <device UDID> --game-dir <folder with Game.exe, D2.LNG and the MPQs> \
    [--save-dir <folder with the .d2s files>] [--launch]
```

It signs with a development provisioning profile the Mac already has (Xcode
makes one the first time it runs any app of the team on the device) and
picks the one that covers the bundle identifier, the device and a
certificate whose key is in a keychain. `xcrun devicectl list devices` gives
the UDID; the device must be paired and in Developer Mode. Later runs need
neither `--bundle` nor `--game-dir`: they rebuild what changed and install
over the old app, which keeps its game files and saves.

**Things that will otherwise cost you time.**

- Over ssh the login keychain is locked and `codesign` fails with
  `errSecInternalComponent`. Run `security unlock-keychain
  ~/Library/Keychains/login.keychain-db` in that shell first.
- Installing works while the phone is locked; starting the app does not
  (`--launch` ends with "the device was not, or could not be, unlocked").
  Installing over a running app ends it.
- `xcrun devicectl device info processes --device <UDID>` shows whether the
  app runs, and `... device info files --domain-type appDataContainer
  --domain-identifier com.d2recomp.d2r-ios --subdirectory Documents` what its
  folder holds.
- Without a console the app keeps its standard error on the phone. Fetch it
  with `xcrun devicectl device copy from --device <UDID> --domain-type
  appDataContainer --domain-identifier com.d2recomp.d2r-ios --source
  Documents/Logs/last-run.log --destination <file>`; `previous-run.log` is the
  run before. Its `d2r-apple: layout ...` lines give the window, safe area
  and image rectangle of the screen as it is held, which
  `D2R_WINDOW`/`D2R_SAFE` reproduce on Linux
  ([apple.md](apple.md#looking-at-it-without-a-phone)).
- A folded phone reports its camera corner as safe-area insets on two edges
  (seen: 84 pt at the side and 34 pt at the bottom of a 678 × 466 pt window).
  The image ignores them and the controls do not.

## Campaign reality (updated 2026-10-15)

Where the campaign stands while you work through the steps above — so the Mac
work targets the right frontier. Live checkpoint: `RECOMP_STATE.md`.

**Works today (all on ARM64 Linux, 1.14b boot evidence):**

- The translated game boots and plays: world entry, 334/334 import preflight,
  walking, NPC dialogue, inventory/menus, save-and-exit, reload, Act-I area
  crossing (RECOMP_STATE.md "Last verified milestones").
- **The programmatic game-control API** (docs/fleet/GAME_CONTROL_API.md,
  2026-10-14): the loader `platform/host/boot_probe.c` exposes a
  `control.fifo` with `read/write/call/callf/walkto` — guarded guest-memory
  R/W, lifted guest calls (incl. the `__fastcall` shape), and closed-loop
  walking through the game's own MapToAbsScreen + WndProc click pipeline.
  Driver: `tools/fleet/gamectl.py`. With it the waypoint panel opens
  (demonstrated in four runs); the save-bit "activation" claim was re-scoped —
  a real activation witness is Cold Plains (act-I bit1), not Rogue Encampment.
  Note this API is a **Linux-loader surface**; wiring an equivalent into the
  Apple app is future work past gap A1, not something a Mac runner gets today.
- **First native TCP/IP session** (docs/fleet/TCPIP_SESSION.md, w80-tcpip):
  two recomp processes hosted/joined a real-Winsock game. Realm-protocol
  slice 1 (session state machine, frame carrier, snapshot codec) landed the
  week after — the multiplayer path is under active construction.
- **The corpus gate is COMPLETE** (docs/fleet/CANONICAL_CORPUS_REPORT.md,
  refresh-71): 7,827 unique rows — 7,492 VERIFIED, 248 VERIFIED-DEADFLAG,
  75 RECORD-ARTIFACT, 8 ORACLE-REPLEAK, 4 INCONCLUSIVE — **0 DIVERGED, 0
  UNSUPPORTED, 0 untriaged**. Asserted by
  `tests/glm_wave2/canonical_corpus_report_test.py`. This is the bounded
  isolated-body evidence class behind the shards you build in step 2.
- **Save format truth** (docs/fleet/SAVE_POSITION_ENCODING.md): v96 `.d2s`
  carries NO walked position — reload-to-act-town is retail-accurate
  behavior, not a writer defect. Writer: `runtime/src/d2s.c`.

**Pending for this kit (the Mac/iPhone frontier):** everything in the gap
table — Apple-toolchain compilation of the shards (A3), the Xcode/device pass
(A4), bulk MPQ import UX (A7), iOS bzip2 (A8), and multiplayer-in-the-Apple-app
(A9). (D2.LNG import, A6, the arena capacity-ladder fallback, A5, and the
combined primary-host + translated-game link, A2, closed host-side on
2026-10-15; A2's run-half — the boot-owned consumer — is A1's remaining step.)
The
app you can build today is the import/controls shell; the launch gate stays
fatal by design until boot-owned runtime startup lands (A1) — the
`D2R_APPLE_GAME_LAUNCH=ON` opt-in compiles the wired but refusing call site
for boot-integration development.

## Gap table

| # | Gap between here and "game boots to menu" | Evidence | Suggested owner |
|---|---|---|---|
| A1 | **RUNS (2026-12-07): with `D2R_APPLE_GAME=ON` and `D2R_APPLE_GAME_LAUNCH=ON` the real runner `apple_game_launch.c` is linked (Wave 94) and the game reached the world in the iOS 27.1 simulator; still experimental because guest-wide safe points and guest exit/trap teardown are unverified (`docs/fleet/status/w94-lift100.md`).** Older state: App never starts the game — **call site now wired behind a flag (2026-10-15), boot-owned callback still missing.** `app_main.c` arms `d2r_apple_session_start(session, boot_host, boot_run, app)` once import completes, but only when compiled with `D2R_APPLE_GAME_LAUNCH=ON` (`D2R_APPLE_BOOT_WIRING`); without it the CMake gate stays fatal. `boot_run` refuses with `D2R_APPLE_BOOT_REFUSED` — **remaining step:** replace `boot_run` with the primary-host consumer that owns PE/MPQ/adapter setup, capture-backend installation and guest execution (docs/platform/apple.md "Remaining integration work" steps 2-5), and establish verified guest-wide safe points before checkpoint | `platform/apple/CMakeLists.txt` (gate fatal by default + `D2R_APPLE_GAME_LAUNCH` warning path), `app_main.c` wiring, Linux host proof: `apple-app-bootwiring` ctest (14/14 green 2026-10-15), `tools/first_run/smoke.sh` A1 invariants | boot-lead + an apple lane (W62/W66/W68 bridge is built and accepted as libraries) |
| A2 | ~~No executable on any platform links `d2rapple_primary_host` + `game114b` together; Linux boots via `boot_probe.c` driver instead~~ **CLOSED (host-side, 2026-10-15).** `d2r-combined-link-check` (ctest `apple-combined-linkage`) links the authored primary host and the real translated game into ONE executable, pulling archive members from both sides — native linkage only, no guest runs; the consumer that RUNS the game remains exactly A1's remaining step (`boot_run` body), and the AppleClang repetition of the same link belongs to A3/A4 | `platform/apple/CMakeLists.txt` (combined check behind the explicit `D2R_APPLE_GAME` + `D2R_APPLE_BUILD_PRIMARY_HOST` graph, identity-check dependent), `checks/combined_link_check.c`; Linux proof: `game114b` rebuilt from the pinned 20261012T061217Z bundle (68 shards + 7 overrides) + primary host, `apple-combined-linkage` green alongside `apple-translated-linkage` | closed by the apple gap round 2 (this commit) |
| A3 | **CLOSED for 1.14d (2026-12-07): Apple clang 21.0.0 (Xcode 27.1) compiled all 74 shards at `-O2` for the arm64 simulator, 0 errors, and the result runs.** Older state: Apple toolchain compile of all 68 real shards + 7 overrides unproven (Linux proves host GCC/Clang); flag deltas: shards build `-O2` here vs `-O1` in the proven Linux archive | the w80-apple Linux proof (build tree since deleted per storage hygiene; evidence hashes retained in RECOMP_STATE.md "Active jobs (wave 80)"); W71/W74 | w80-apple next wave, on the user's Mac |
| A4 | **PARTLY CLOSED (2026-12-07): the Ninja + fetched-SDL simulator path (section 7, `ios_sim_build.sh`) is verified, Metal presentation included. On macOS `macos_build.sh app` built and ad-hoc signed `d2r-macos` with Xcode once it fetched SDL3 (Homebrew's `sdl3` has no static library), and a hand-run Ninja build with the game linked compiled and linked; neither bundle was launched. Signing with a team, signing prompts and 7-day expiry are still unverified.** Older state: Xcode steps unverified on a Mac: Homebrew SDL3-static/bzip2 layout, Metal compile, signing prompts, 7-day expiry behavior | scripts marked UNVERIFIED-ON-MAC | user's first Mac session (steps above), report back |
| A5 | ~~iOS 4 GiB arena reservation (`d2r_apple_arena`) without the paid extended-VA entitlement may fail on device; `apple_arena.c` probes and reports but no fallback exists~~ **CLOSED (host-side, 2026-10-15).** The reserve-failure path now runs a capacity ladder (2 GiB→64 MiB anonymous PROT_NONE probes) and reports the largest reservation the host grants in the failure message; the refusal verdict is unchanged (boot still needs the full 4 GiB linear space), so the reported capacity is the datum the first device session uses to choose between `D2R_IOS_EXTENDED_VA=ON` and a boot-side reserve-smaller design | `platform/apple/apple_arena.c` (ladder + extended failure message; the pinned success format stays byte-identical), `checks/arena_test.c` + `apple-arena-fallback` ctest (forced reserve failure: ladder lands 512 MiB under the wrapped mmap threshold, exhausted ladder reports none, positive control unchanged), `tools/first_run/smoke.sh` A5 invariant. Remaining device-side exercise (whether 4 GiB actually fails without the entitlement) belongs to A4's first Xcode session | closed by the apple gap round 2 (this commit) |
| A6 | ~~`D2.LNG` missing from `apple_assets.c` allowlist~~ **CLOSED (host-side, 2026-10-15).** `D2.LNG` is now a required allowlist entry validated as a PE32 datafile (the `LoadLibraryExA(…, LOAD_LIBRARY_AS_DATAFILE)` module the guest loads at boot); locale variants pass structurally, no identity gate | `platform/apple/apple_assets.c` (allowlist + PE32 check), `platform/apple/checks/assets_test.py` (import/replacement fixtures) run green in the `apple-asset-import` ctest on Linux; `tools/first_run/smoke.sh` allowlist cross-check + `locale` class updated. Remaining device-side exercise (picker flow on iPhone/Mac) belongs to A4's first Xcode session | closed by the w83 kit pass (this commit) |
| A7 | MPQ provisioning UI is import-only per file; no bulk "select folder" on iOS (Files picker is per-file); 11 files × picker is tedious | `apple_platform.m` (document picker) | apple lane |
| A8 | **CLOSED for the simulator SDK (2026-12-07): `find_package` finds BZip2 1.0.8 and ZLIB 1.2.12 in iPhoneSimulator 27.1; the device SDK was not configured.** Older state: bzip2 on the iOS SDK unproven (`find_package(BZip2)` against iphoneos sysroot); SDL3 is fetched for iOS, zlib is in the SDK, bzip2 tbd presence unverified | TranslatedGame/graph requirements | w80-apple next wave on Mac |
| A9 | Winsock multiplayer: first native TCP/IP session landed on Linux (docs/fleet/TCPIP_SESSION.md, 2026-10-12) and realm-protocol slice 1 followed (session state machine + frame carrier + snapshot codec), but neither is wired into the Apple app; Apple hosting additionally needs `D2R_WINSOCK_ALLOW` covering the Wi-Fi subnet (or `0.0.0.0/0`) before HOST GAME is offered, and JOIN's first connect triggers the iOS Local Network prompt; the Apple-only `SO_NOSIGPIPE` send path has never run | TCPIP_SESSION.md; docs/fleet/REALM_PROTOCOL_ADOPTION.md; w80-tcpip outbox RE 2026-10-12 05:57Z (set_mode → set_allowlist → set_traffic_log before lane registration; teardown `d2r_winsock_reset` while the arena is alive, then `d2r_iocp_reset`) | w80-tcpip (session owner), then apple integration |

## Known risks

- **7-day expiry** quietly breaks a working install; keep step 5 handy.
- **Flag delta** (`-O2` here vs the archived `-O1` build) is deliberate
  (W74-reviewed) but means the Apple `game114b` is not byte-identical to the
  frozen Linux archive; identity is pinned to the PE, not the archive.
- Free-profile wildcard App IDs can collide if you change
  `D2R_APPLE_BUNDLE_ID_PREFIX`; keep the default.
- The app links a **static** SDL3 (`SDL3::SDL3-static`); the CMake graph
  enforces this and fails fast otherwise. Homebrew's `sdl3` (3.4.16 on
  2026-12-07) installs only the shared library, so `find_package` stops with
  `SDL3_FOUND` false. `macos_build.sh` therefore builds SDL3 from source like
  the iOS scripts do (`--sdl fetch`, its default); `--sdl find_package` is for
  a static SDL3 you installed yourself.
