#!/usr/bin/env python3
"""Static + opt-in live check of docs/fleet/CINE_CHAIN_RECIPE.md.

The doc publishes a standalone source-only reproduction of the completed
`tests/astra_wave42/cine_full_chain_test.c` (authored PE/IAT binding chain
with an authored RAW2 decoder seam — NOT Bink/FFmpeg codec evidence and no
hardware/display-parity claim). This test re-parses the doc without a
compiler and checks it token-for-token against the 83-entry closure sealed
by the root rerun `build/w42-cine-full-chain/run-p5_zsj0q/` (GCC, Clang and
Clang ASan/UBSan, `drift.json == []` at freeze). Nothing under gitignored
`build/` is required: the seal is embedded below, and the frozen run is only
cross-checked read-only when it still exists.

`D2R_CINE_CHAIN_RECIPE_LIVE=1` opts into the one bounded nice-10 GCC
compile+run in a unique frozen run dir under `build/w43-chain-portable/`:
inputs hashed before the compile, SDL3 required (DEPENDENCY_MISSING policy,
never an invented success), the three PASS lines required exactly once, the
four PPM readbacks and `movie.raw2` checked byte-for-byte against
independent literals, and drift labeled honestly (winshim.c/h is actively
changing under w43-worker-rollback). Stdlib only; no git writes, installs,
aggregate builds or game boots.
"""
from pathlib import Path
import hashlib
import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
DOC = ROOT / "docs/fleet/CINE_CHAIN_RECIPE.md"
RUN_BASE = ROOT / "build/w43-chain-portable"
FROZEN_RUN = ROOT / "build/w42-cine-full-chain/run-p5_zsj0q"
TEST_C = "tests/astra_wave42/cine_full_chain_test.c"
STUB_C = "tests/claude_wave4/audio_stub_test.c"
PLAYBACK_DEFINE = "-DD2R_CINE_BINDING_PLAYBACK"

# Exact GCC argv source order of the accepted root rerun (commands.json).
SOURCES = (
    TEST_C,
    "platform/host/cine_packed_present.c",
    "platform/host/cine_graphics_lock.c",
    "platform/host/cine_surface_owner.c",
    "platform/host/cine_surface_provider_bridge.c",
    "platform/host/cine_playback_provider.c",
    "platform/host/cine_binding.c",
    "platform/host/cine_decoder_bridge.c",
    "platform/host/cine_frame_session.c",
    "platform/host/cine_frame_copy.c",
    "platform/host/sdl_video.c",
    "platform/host/sdl_input.c",
    "runtime/src/audio_stub_adapters.c",
    "runtime/src/dispatch.c",
    "runtime/src/cpu.c",
    "runtime/src/pe_image.c",
    "runtime/src/address_space.c",
    "runtime/src/winshim.c",
)
# The test #includes the authored PE/IAT fixture: compiled content that is
# sealed but never an argv entry.
SEALED_C = (TEST_C, STUB_C) + SOURCES[1:]
# winshim is under active repair by w43-worker-rollback; expected live drift.
KNOWN_ACTIVE_DRIFT = ("runtime/include/d2r/winshim.h", "runtime/src/winshim.c")

# Sealed snapshot: every entry of run-p5_zsj0q/manifest.json (19 .c files
# plus every header under runtime/include and platform/host at freeze).
EMBEDDED_SNAPSHOT = {
    "platform/host/asset_view.h": "3ed0a03e978e37fcd01b00854ba3fd2219ca14e48da90e3a71a94273f379f604",
    "platform/host/cine.h": "7ad850b762715d61aaf81bf8223b144ac5c2ce4b26fa110c451f525c8f4640d9",
    "platform/host/cine_binding.c": "d3dc211bbea2b6e557fce99a65cead8522685bb74800216fcc2c1c3ec9608509",
    "platform/host/cine_binding.h": "eee634bcf235feebe698956ec719de48cffebb1d5c1ce9352ed67e2ebf3a4ea0",
    "platform/host/cine_decoder_bridge.c": "939a80bd8fa65b559a7b4b3b77b824f4de2ff666072cacab599d73c91ac02c9d",
    "platform/host/cine_decoder_bridge.h": "8476406fd1c3994702bef9b08e1eebe3c7039080c803b57af9c86ed79c273aad",
    "platform/host/cine_frame_copy.c": "c2cb96484d3315fd0fc297ec0b88e2037115eb0db4f6fd0fabb32c853606ca64",
    "platform/host/cine_frame_copy.h": "ecd024eec4ee30430cc7e5de4d913e18ce629da1c0ac21bc42726e59aa5b09ed",
    "platform/host/cine_frame_session.c": "15c79844c396ffd89e20246e66b5355a16e0b256bd45bbb011e855216a49c309",
    "platform/host/cine_frame_session.h": "1b072d7c86c0556dcde90a1bb5ef4289e85f782658c11066d3bced75b15408c7",
    "platform/host/cine_graphics_lock.c": "741a8d59b6fbbc24e491e2348eb61ba293eb479e2e8b6d0f15b2147e3772defc",
    "platform/host/cine_graphics_lock.h": "48475276f74b42b7eb7793ccf641ee2987f3ff30f4861f90d68cfa822ed5fa0c",
    "platform/host/cine_packed_present.c": "7e732a555ea9b93d5732415bc525dc1e613962fcd3fc59530682084a8bb4bac8",
    "platform/host/cine_packed_present.h": "5eff79d4949ea45bab64663778a2ae87e4c5149ea112cc5981a39ac8fc0822aa",
    "platform/host/cine_playback_provider.c": "d20e7800d900fa1686517df6bd25d54bf4b64fe5be7ba90890f37944cc34043c",
    "platform/host/cine_playback_provider.h": "11f257e75cefc3b7eeecad7ba9b4fdf7f3d842c9c40bb75bead7abbe0dc98546",
    "platform/host/cine_surface_owner.c": "eb707825293b3bda8b252845e141792edc536f55a5676f1c943a1ee77c47ae0b",
    "platform/host/cine_surface_owner.h": "1ba0e47c53b1965c7a9bc725b36a6389f67237a923ccf98dcf2a7980cad7e323",
    "platform/host/cine_surface_provider_bridge.c": "99fbb9de4b091441b5ea502d9e46e1fcf45fa01ad815ac19351a44d7afac3994",
    "platform/host/cine_surface_provider_bridge.h": "f03aa25c2cfeaf938434a2809528c846c06f3efee8a3c75271cafddbf35072e8",
    "platform/host/game_audio_binding.h": "605ef933844aafd21078cea9700206e8adf0587771ceca2f762f69a89b36a92c",
    "platform/host/game_runtime.h": "cd0130e5480c3bb3c6b574c92c328c1cc4b2ec1972bce0675377169821c779cf",
    "platform/host/game_runtime_session.h": "835d3e9dd6cb577607101601be972d3c38aed56feb0c03c301910687d65d8238",
    "platform/host/game_session.h": "dca5d22d631cd59b6cf4ae897c84bf04c549a0a328556301dcc25bce0277be3b",
    "platform/host/gdi_host_bridge.h": "b02070ba244d308c00e8b8e3769d4b77ef5837d0919053d3d935c0eccd5f102a",
    "platform/host/host_input.h": "5675bebcfb0c45dea55436695c8fe953681a1e96a32f7d7d28154f222c1b0875",
    "platform/host/host_video.h": "71e58dc26865886b1f0b49e2f09faf7a86a293dbc63d196d91c14ff268b70390",
    "platform/host/sdl_audio.h": "df3bb41d8154c69c713010f8278348784d8d923072b177c3bdad2f3190a13953",
    "platform/host/sdl_input.c": "aa4490b51c847a8520d150e8b7fda33937a03df178c51a5393876fa2614a6e87",
    "platform/host/sdl_video.c": "7cb1207efec6fb7401d50e9cb3962385cab10bec81dbe2cb28180d8b954c9988",
    "platform/host/user32_host_input.h": "8621ae30f2dd1e3441b959052fb02a2a6e45149df5c7290dd392abf15bb081e3",
    "runtime/include/d2r/address_space.h": "183102d8d86cc73cc12cdb71d03bcd08e764cdfdc9b265ed7fe307400a0a0f1b",
    "runtime/include/d2r/advapi_adapters.h": "361977891f720d64365ec7b10ed21e98f6de00286303e5b97f7d086359f77cb7",
    "runtime/include/d2r/animdata.h": "f925ab0decc83da71839bb933018aba314df0f26ad48fabfbf4ff9a6e26bac25",
    "runtime/include/d2r/asset_io.h": "fe7d752a84626c05f4c352978b08816360d35c11bb76bd26da86afc44e568a22",
    "runtime/include/d2r/audio_stub_adapters.h": "88efbdddc74894b5b18c231cf8546b013d1418cefa6eb900f22db528203c27a2",
    "runtime/include/d2r/cof.h": "1c62a82598809e8e7b6642bace117a7104f3ce639e558f77e20b3fab7c49c0da",
    "runtime/include/d2r/cpu.h": "2704f63eb0287e4fb21b02a023957568be079b67690d93f961ab081568bd8e16",
    "runtime/include/d2r/crt_native.h": "133df586c2633431042e0881db4691d0438e11827750e4ab0ce01852da975a9b",
    "runtime/include/d2r/d2gfx_driver.h": "44f8314727811a1cf960381eacd982370ade23e8410167f398b59acdd0cc8ead",
    "runtime/include/d2r/d2pal.h": "63f74d0a7a1656514ffae3af83eb67a0002bb9ca461049812456af893f0d95e5",
    "runtime/include/d2r/d2s.h": "d194ab8a0a6f9260429a120b7ea92d80c691d208577bdc473703ed308f26ebf2",
    "runtime/include/d2r/d2s_initial.h": "35228e3f2aba51d0c9fae8499575e6437d9bc53fabcf6b5102ed892cebf22b8c",
    "runtime/include/d2r/d2s_itemdb.h": "7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac",
    "runtime/include/d2r/dc6.h": "49e52fc47dcffd5f6f3dc8ac3058c45fe5ce2a285f82b9a52f6425632238f6eb",
    "runtime/include/d2r/dcc.h": "07cfd6aeafc582ec07302b144436b7e5fc6ec15803b5fa6c51cbaec8e1862dbd",
    "runtime/include/d2r/dispatch.h": "d0e8ae1708dd1213c05452dc1b1925ac38381679f3f1c8dff67e312aac460f2a",
    "runtime/include/d2r/ds1.h": "ce50511f4ff16c6aabda6dde5f55c20a26f0fdd02b366dd197a5a3f44a3c589a",
    "runtime/include/d2r/dsound_adapters.h": "dccb8de5466018403559c677e16924321052000414165e121e279702022ee021",
    "runtime/include/d2r/dt1.h": "303a7a28b0b72191de9653a12388a6573eb5145754701b962e7fa6b90751de5e",
    "runtime/include/d2r/fp80.h": "3a400dcd57acaed4bec0c59e731df1838e3727d89f421cac3b5b3b5d64898b60",
    "runtime/include/d2r/gdi32_adapters.h": "aae2963c4c49e6ec6e69aef1dd8c0691fa86efb5fb96e06fc091a1d5bbb1e18b",
    "runtime/include/d2r/import_gap_adapters.h": "ce93917f4c7bcd2a322be656de9c4c6aaa2c491ca9e47acab9db7e8d77b66660",
    "runtime/include/d2r/kernel32_boot_adapters.h": "12a7be8fda6222623eee640cb4596a64781fba8174ad397142d7cabb5f719af2",
    "runtime/include/d2r/kernel32_files_adapters.h": "e2a9ff2a5e2d7e789c5c0d3d7cbf1634727eb10788e895053fac284a91dbaf50",
    "runtime/include/d2r/kernel32_memory_adapters.h": "d0b483459a1a384604a4cd4e5266d3b5a86018ae61c24a54a44470a0bfa93b0b",
    "runtime/include/d2r/kernel32_process_adapters.h": "c930f155f9fd697ed9c469bb6075e2312011be1f461561421d6ca9dd7696bf21",
    "runtime/include/d2r/kernel32_sync_adapters.h": "2ace4bc1e1e4f7118813f6f53337f7e56066ab61ff0d7cc9ff20230dade00a9d",
    "runtime/include/d2r/kernel32_text_adapters.h": "5b8e63037636b207fbf39866d34195048f92367f66ebef820675beea71af526a",
    "runtime/include/d2r/misc_adapters.h": "1851e0f3d7d17a12bfc7be6272cca20fe2bfdb6300987ec2b14ea3df561cb658",
    "runtime/include/d2r/mixer.h": "f3a6c34082b0c5e246c8432c43b7daf26103ec99c53238d8924fa78a7dc2b1b9",
    "runtime/include/d2r/mpq.h": "f7332fea9ea3fb45e33d61777820aef1f3054ee49b8156ee06dbf7c4c5aa593e",
    "runtime/include/d2r/pe_image.h": "acc841fbe5728cb663ce7c949448d895aed5766608b9381f1f49fed26e099422",
    "runtime/include/d2r/raster.h": "56af9842c33b517b02e5c7f149fd3892f3b614b9280fb9b2008837ea2159c857",
    "runtime/include/d2r/seh.h": "6c127de6107c39cee647f2cbbf1fe71ce1fca524a764e8cf9c4c1b5128900770",
    "runtime/include/d2r/seh_activation.h": "1ba92780d090c9c7c4a2f5657597687132bcf41506ef95adaf0701de52ce9ce4",
    "runtime/include/d2r/socket_stub_adapters.h": "3e5208c43c4b505b33f27fda9b22749b447264e54dfb5c6aad0ffbe03ae97394",
    "runtime/include/d2r/teb.h": "cd00b9e2e00035404a47bccb5ff7ae6a3df43eb5f1411b879f4ff65dde2429bd",
    "runtime/include/d2r/unitcomp.h": "19b153b52408f0cfa8b87a5840a6c3237afa238f29e4749a8dcd61e8b979bc4c",
    "runtime/include/d2r/user32_adapters.h": "c97027b66a9395d8b311bcf325c83b9ed03fde8b9d2a2a447c0b25869c7ec79f",
    "runtime/include/d2r/user32shim.h": "94c1c5f252609a73196269580bc7c7bf94052ebe6c663d0c17e65654bfc0791d",
    "runtime/include/d2r/video_driver.h": "d71b4ae88646094cf3e1ef5603d90e62cc251e389557843c40995e47c20513b6",
    "runtime/include/d2r/wavfile.h": "add53fed55221249ae570c10b33dcdcf539f981a459baed607cae881f95438da",
    "runtime/include/d2r/winshim.h": "8be41f706385151938dea94bee3fec4000a4fe7e9e755f0147b5ceb09280caed",
    "runtime/include/d2r/winsock_adapters.h": "f05a303c2426fb4b9965b4430b4a9a695f4eaf1c875423f54e87d73ec691237f",
    "runtime/src/address_space.c": "839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8",
    "runtime/src/audio_stub_adapters.c": "7fc91e163c156da133d50519af41b209f85b10064a5fcad949a0d82a85971791",
    "runtime/src/cpu.c": "f318e00e218ef1c7adb696e3c760d79fa9253207eb6c50d846c137c1b5493f71",
    "runtime/src/dispatch.c": "f6160425a6de1d5bc330a098e8f26ac9ceccca1f1cf1833f5d65b0b6340c1e78",
    "runtime/src/pe_image.c": "87e2bcf3b7e67dfb10f64ec3e4182e6ea42b4e5e2a503edd4ce53049b9397bc0",
    "runtime/src/winshim.c": "58d01fa3e51a6007cb38fccfd372fefe60d84435a8430e6635584e52e48b87fc",
    "tests/astra_wave42/cine_full_chain_test.c": "aecc9d9d401ddf2236a4dd6cd7a9286616f78ed89697139e521c95467cea4608",
    "tests/claude_wave4/audio_stub_test.c": "fccf7918786351686ad5b7c389d8add8e7eb8afd374bbe81f035aaf8df4da025",
}

# Independent literals from the fixture: the authored 56-byte RAW2 movie and
# the per-frame expected RGB (alpha dropped). These mirror the test source
# literals and are checked against the run artifacts, never generated.
MOVIE = bytes([
    82, 65, 87, 50, 3, 2, 2, 25,
    13, 51, 207, 0, 42, 51, 200, 77, 71, 51, 193, 255,
    13, 82, 188, 19, 42, 82, 181, 128, 71, 82, 174, 1,
    240, 7, 19, 33, 6, 222, 81, 0, 101, 33, 199, 254,
    19, 171, 44, 99, 90, 12, 33, 77, 2, 88, 250, 0,
])
EXPECTED_RGB = (
    bytes([13, 51, 207, 42, 51, 200, 71, 51, 193,
           13, 82, 188, 42, 82, 181, 71, 82, 174]),
    bytes([240, 7, 19, 6, 222, 81, 101, 33, 199,
           19, 171, 44, 90, 12, 33, 2, 88, 250]),
)
BANNER = "d2r_host: render backend 'software' (video driver 'dummy')"
REQUIRED_LINES = (
    "PASS authored full chain: IAT/binding/provider/decoder-bridge/"
    "session/copy/graphics/owner/packed/SDL",
    "PASS exact 3x2 RGB: 2 frames x 2 orders; opaque upload; 4096-byte "
    "guards; rational wait; decode cache",
    "PASS unlock/stale-token/reallocation/closed refusal; 6 uploads/"
    "presents; decoder/surface/arena cleanup",
)
LIVE_ENV = "D2R_CINE_CHAIN_RECIPE_LIVE=1"
COMPILE_TIMEOUT = 180  # s harness bound around `timeout 120s`
RUN_TIMEOUT = 60       # s harness bound around `timeout 30s`

failures = []


def check(name, ok, detail=""):
    print(f"{'PASS' if ok else 'FAIL'} {name}"
          + (f": {detail}" if detail and not ok else ""))
    if not ok:
        failures.append(name)


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fences(doc, lang):
    return re.findall(r"```%s\n(.*?)```" % lang, doc, re.S)


def normalize(text):
    return " ".join(text.replace("\\\n", " ").split())


def subsequence_order(text, items):
    pos = 0
    for item in items:
        idx = text.find(item, pos)
        if idx < 0:
            return False
        pos = idx + len(item)
    return True


def probe_sdl():
    try:
        flags = shlex.split(subprocess.check_output(
            ["pkg-config", "--cflags", "--libs", "sdl3"], text=True))
        version = subprocess.check_output(
            ["pkg-config", "--modversion", "sdl3"], text=True).strip()
        return flags, version
    except (subprocess.CalledProcessError, FileNotFoundError, OSError):
        return [], ""


def check_doc():
    check("recipe doc present", DOC.exists(), str(DOC))
    if not DOC.exists():
        return
    doc = DOC.read_text()
    sh = fences(doc, "sh")
    check("doc has sh command fences", len(sh) >= 2, f"count={len(sh)}")
    norm = [normalize(f) for f in sh]
    probe = [f for f in sh if "pkg-config --exists sdl3" in f]
    check("doc probes sdl3 explicitly", len(probe) == 1)
    check("probe states both outcomes",
          bool(probe) and "SDL-READY" in probe[0] and "SDL-MISSING" in probe[0])
    lanes = [f for f in norm if PLAYBACK_DEFINE in f]
    check("exactly one compile lane", len(lanes) == 1, f"count={len(lanes)}")
    if not lanes:
        return
    lane = lanes[0]

    # Freeze seal before compile: the 19 .c files, then the header sweep.
    seal_end = lane.find("sdlflags=")
    check("seal precedes compile", 0 < seal_end < lane.find("gcc"), "")
    seal, rest = lane[:seal_end], lane[seal_end:]
    check("seal covers all 19 .c in order", subsequence_order(seal, SEALED_C))
    check("included PE/IAT fixture sealed exactly once",
          lane.count(STUB_C) == 1)
    check("seal sweeps both header trees",
          "find runtime/include platform/host" in seal
          and "xargs sha256sum" in seal)
    check("seal written to inputs.txt", "inputs.txt" in seal)
    check("compile closure in accepted argv order",
          subsequence_order(rest, SOURCES))
    for flag in ("-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g",
                 PLAYBACK_DEFINE, "-Iruntime/include", "-Iplatform/host",
                 "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
                 "-pthread", "-lm", "nice -n 10 gcc", "timeout 120s",
                 "timeout 30s"):
        check(f"lane uses {flag}", flag in lane)
    check("lane takes sdl3 flags from pkg-config",
          "sdlflags=$(pkg-config --cflags --libs sdl3)" in lane
          and "$sdlflags" in lane)
    check("run passes unique data dir", 'mkdir -p "$out/data"' in lane
          and '"$out/gcc-chain" "$out/data"' in lane)
    check("run pins SDL dummy/software backend",
          "SDL_VIDEODRIVER=dummy" in lane and "SDL_RENDER_DRIVER=software" in lane
          and "ASAN_OPTIONS=detect_leaks=1" in lane)
    check("outputs stay in the run dir", "$out/inputs.txt" in lane
          and '-o "$out/gcc-chain"' in lane)
    for bad, why in ((r"\bmake\b", "make"), (r"verify\.py", "verify.py"),
                     (r"priv/", "priv/")):
        offenders = [i for i, f in enumerate(norm) if re.search(bad, f)]
        check(f"no {why} inside command fences", not offenders,
              f"fence indices {offenders}")

    # SDL3 is a required dependency with an honest missing policy.
    check("SDL3 documented as required, not optional",
          "SDL3 is required, not optional" in doc)
    check("SDL-MISSING is DEPENDENCY_MISSING, never invented success",
          "DEPENDENCY_MISSING" in doc)

    # The playback define is load-bearing and reaches every TU.
    provider = ROOT / "platform/host/cine_playback_provider.c"
    binding = ROOT / "platform/host/cine_binding.c"
    check("provider #errors without the playback define",
          provider.exists() and
          '#error "cine playback provider requires D2R_CINE_BINDING_PLAYBACK"'
          in provider.read_text())
    check("binding gates its playback surface on the define",
          binding.exists() and "#ifdef D2R_CINE_BINDING_PLAYBACK"
          in binding.read_text())
    check("doc explains the define reaches every TU in one command",
          "every" in doc and "single `gcc` invocation" in doc)

    # Honest scope and distinctness.
    check("authored RAW2 seam stated",
          "authored 56-byte `RAW2` fixture" in doc)
    check("no Bink/FFmpeg codec-evidence claim",
          "not Bink and not FFmpeg codec evidence" in doc)
    check("no display-parity/activation claim",
          "display-parity" in doc and "real-game activation" in doc)
    check("distinct from w42-packed-recipe", "w42-packed-recipe" in doc
          and "PACKED_PRESENT_RECIPE.md" in doc)
    check("distinct from w33 cine portable recipe",
          "w33-cine-portable-recipe" in doc)
    check("subject is the full-chain fixture", TEST_C in doc
          and "cine_packed_present_test.c" not in doc.split("##")[0])
    check("doc references this regression and live env",
          "tests/astra_wave43/test_cine_chain_recipe.py" in doc
          and LIVE_ENV in doc)

    # Snapshot integrity and worktree presence (hard, named failures).
    check("sealed snapshot has 83 entries", len(EMBEDDED_SNAPSHOT) == 83,
          f"len={len(EMBEDDED_SNAPSHOT)}")
    cs = [p for p in EMBEDDED_SNAPSHOT if p.endswith(".c")]
    hs = [p for p in EMBEDDED_SNAPSHOT if p.endswith(".h")]
    check("snapshot is 19 .c + 64 .h", len(cs) == 19 and len(hs) == 64,
          f"{len(cs)} .c / {len(hs)} .h")
    check("sealed .c set equals closure", set(cs) == set(SEALED_C),
          str(sorted(set(cs) ^ set(SEALED_C))))
    missing = sorted(p for p in EMBEDDED_SNAPSHOT
                     if not (ROOT / p).exists())
    check("every sealed input exists in the worktree", not missing,
          f"missing={missing}")

    # Independent literals agree with each other and with the fixture.
    check("movie is RAW2 with 56 bytes",
          MOVIE[:4] == b"RAW2" and len(MOVIE) == 56)
    check("expected RGB rows match movie RGB channels",
          bytes(MOVIE[8 + i * 4 + c] for i in range(6) for c in range(3))
          == EXPECTED_RGB[0]
          and bytes(MOVIE[32 + i * 4 + c] for i in range(6) for c in range(3))
          == EXPECTED_RGB[1])
    test_src = (ROOT / TEST_C).read_text() if (ROOT / TEST_C).exists() else ""
    check("fixture test still embeds the same movie/expected literals",
          bool(test_src) and "'R','A','W','2', 3,2,2,25," in test_src
          and "expected_rgb[2][18]" in test_src)
    for line in REQUIRED_LINES:
        check("required PASS line in fixture", line in test_src,
              line[:60])

    check("no duplicate fixture under tests/astra_wave43/",
          not (ROOT / "tests/astra_wave43/cine_full_chain_test.c").exists())
    return doc


def check_frozen_run(doc):
    if not FROZEN_RUN.exists():
        print("NOTE frozen root rerun not present; source-only mode "
              "(embedded seal only)")
        return
    man = json.loads((FROZEN_RUN / "manifest.json").read_text())
    check("frozen manifest matches embedded seal", man == EMBEDDED_SNAPSHOT,
          "run-p5_zsj0q/manifest.json differs")
    cmds = json.loads((FROZEN_RUN / "commands.json").read_text())
    gcc_argv = cmds[0] if cmds else []
    c_args = [t for t in gcc_argv if t.endswith(".c")]
    check("frozen GCC argv compiles the sealed closure in order",
          c_args == list(SOURCES), str(c_args[:4]) + "...")
    check("frozen GCC argv carries the playback define and -lSDL3",
          PLAYBACK_DEFINE in gcc_argv and "-lSDL3" in gcc_argv
          and "gcc" in gcc_argv)
    drift = json.loads((FROZEN_RUN / "drift.json").read_text())
    check("frozen rerun recorded zero drift at freeze", drift == [],
          str(drift))
    log = (FROZEN_RUN / "gcc.log").read_text()
    check("frozen GCC log has banner and the three PASS lines",
          BANNER in log
          and all(log.count(line + "\n") == 1 for line in REQUIRED_LINES))
    check("frozen rerun is cross-checked read-only",
          "cross-check" in doc)


def live_lane():
    RUN_BASE.mkdir(parents=True, exist_ok=True)
    run_dir = Path(tempfile.mkdtemp(prefix="run-", dir=RUN_BASE))
    data = run_dir / "data"
    data.mkdir()
    print(f"run dir: {run_dir.relative_to(ROOT)}")

    sdl_flags, sdl_version = probe_sdl()
    if not sdl_flags:
        # Required dependency: report DEPENDENCY_MISSING, never a fake run.
        check("sdl3 via pkg-config (required)", False, "DEPENDENCY_MISSING")
        (run_dir / "result.json").write_text(json.dumps(
            {"verdict": "DEPENDENCY_MISSING", "sdl3": None,
             "run_dir": str(run_dir.relative_to(ROOT))}, indent=2) + "\n")
        return
    check(f"sdl3 via pkg-config ({sdl_version})", True)
    (run_dir / "sdl.txt").write_text(sdl_version + "\n")

    # Freeze: hash every sealed input BEFORE the compile.
    current, drift, missing = {}, [], []
    for rel in sorted(EMBEDDED_SNAPSHOT):
        p = ROOT / rel
        if not p.exists():
            missing.append(rel)
            continue
        h = sha256(p)
        current[rel] = h
        (run_dir / "inputs.txt").write_text("".join(
            f"{current[r]}  {r}\n" for r in sorted(current)))
        if h != EMBEDDED_SNAPSHOT[rel]:
            drift.append(rel)
    if missing:
        check("sealed inputs present at live run", not missing,
              f"missing={missing}")
        return
    headers_now = sorted(
        str(p.relative_to(ROOT))
        for d in ("runtime/include", "platform/host")
        for p in (ROOT / d).rglob("*.h"))
    header_set_drift = sorted(
        set(headers_now) ^ {p for p in EMBEDDED_SNAPSHOT if p.endswith(".h")})
    for rel in drift:
        why = ("known: w43-worker-rollback active repair" if rel in
               KNOWN_ACTIVE_DRIFT else "NEW-drift-since-root-rerun")
        print(f"DRIFT [{why}] {rel}")
    for rel in header_set_drift:
        print(f"DRIFT [header-set-change] {rel}")
    label = "WORKTREE" if not drift and not header_set_drift \
        else "WORKTREE-DRIFTED"
    print(f"seal label: {label}")
    (run_dir / "drift.json").write_text(json.dumps(
        {"label": label,
         "changed": [{ "path": r, "why": (
             "known: w43-worker-rollback active repair" if r in
             KNOWN_ACTIVE_DRIFT else "NEW-drift-since-root-rerun")}
             for r in drift],
         "missing": missing,
         "header_set_change": header_set_drift}, indent=2) + "\n")

    exe = run_dir / "gcc-chain"
    cmd = ["timeout", "120s", "nice", "-n", "10", "gcc", "-std=c11",
           "-Wall", "-Wextra", "-Werror", "-O1", "-g", PLAYBACK_DEFINE,
           "-Iruntime/include", "-Iplatform/host", "-ffunction-sections",
           "-fdata-sections", *SOURCES, "-Wl,--gc-sections", "-pthread",
           "-lm", *sdl_flags, "-o", str(exe)]
    (run_dir / "commands.json").write_text(json.dumps([cmd], indent=2) + "\n")
    print("+", shlex.join(cmd[:14]), "... [18 sources, sdl3, -o gcc-chain]")
    t0 = time.time()
    try:
        comp = subprocess.run(cmd, cwd=ROOT, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True,
                              timeout=COMPILE_TIMEOUT)
    except subprocess.TimeoutExpired:
        check(f"gcc compile ({time.time() - t0:.1f}s)", False,
              f"harness timeout after {COMPILE_TIMEOUT}s")
        return
    (run_dir / "gcc-compile.log").write_text(comp.stdout)
    check(f"gcc compile ({time.time() - t0:.1f}s)", comp.returncode == 0,
          comp.stdout.strip()[-1200:])
    if comp.returncode != 0:
        return

    env = dict(os.environ, SDL_VIDEODRIVER="dummy",
               SDL_RENDER_DRIVER="software", ASAN_OPTIONS="detect_leaks=1")
    try:
        proc = subprocess.run(
            ["timeout", "30s", "nice", "-n", "10", str(exe), str(data)],
            cwd=ROOT, env=env, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, text=True, timeout=RUN_TIMEOUT)
    except subprocess.TimeoutExpired as e:
        out = e.stdout or ""
        out = out.decode(errors="replace") if isinstance(out, bytes) else out
        check(f"test run exit 0 (timeout 30s)", False,
              f"harness timeout; partial output:\n{out[-1200:]}")
        return
    (run_dir / "gcc-run.log").write_text(proc.stdout)
    check("test run exit 0", proc.returncode == 0,
          f"rc={proc.returncode}\n{proc.stdout[-1200:]}")
    output = proc.stdout
    check("SDL banner exactly once", output.count(BANNER + "\n") == 1)
    for line in REQUIRED_LINES:
        n = output.count(line + "\n")
        check(f"required output exactly once: {line[:56]}...", n == 1,
              f"count={n}")

    movie = data / "movie.raw2"
    check("movie.raw2 is the authored 56 bytes",
          movie.exists() and movie.read_bytes() == MOVIE)
    for frame in (1, 2):
        for order in (0, 1):
            ppm = data / f"frame-{frame}-order-{order}.ppm"
            ok = ppm.exists() and ppm.read_bytes() == \
                b"P6\n3 2\n255\n" + EXPECTED_RGB[frame - 1]
            check(f"{ppm.name}: exact P6 3x2 255 authored pixels", ok)

    (run_dir / "result.json").write_text(json.dumps(
        {"verdict": "PASS" if not failures else "FAIL", "label": label,
         "sdl3": sdl_version, "drift": drift,
         "header_set_change": header_set_drift,
         "run_dir": str(run_dir.relative_to(ROOT))}, indent=2) + "\n")


def main():
    live = os.environ.get("D2R_CINE_CHAIN_RECIPE_LIVE") == "1"
    print(f"mode: {'live (one bounded gcc run)' if live else 'static'}")
    check_doc()
    check_frozen_run(DOC.read_text() if DOC.exists() else "")
    if live:
        live_lane()
    else:
        sdl_flags, sdl_version = probe_sdl()
        if sdl_flags:
            print(f"NOTE sdl3 {sdl_version} present; "
                  f"opt into the live lane with {LIVE_ENV}")
        else:
            print("NOTE sdl3 missing; live lane would be DEPENDENCY_MISSING")
    print(f"RESULT {len(failures)} group(s) failed"
          + (": " + ", ".join(failures) if failures else ""))
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
