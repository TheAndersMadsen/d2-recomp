#!/usr/bin/env python3
"""Linux source/plist checks; optional full synthetic PPM comparison.

This is not an Apple compiler, Metal compiler, signing or runtime check.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import plistlib
import re
import subprocess
import sys

APPLE = Path(__file__).resolve().parents[1]
ROOT = APPLE.parents[1]


def validate_sources() -> None:
    cmake = (APPLE / "CMakeLists.txt").read_text() + "\n".join(
        p.read_text() for p in (APPLE / "cmake").glob("*.cmake"))
    roots = {"D2R_ROOT": ROOT, "D2R_APPLE_DIR": APPLE}
    paths = set()
    for variable, suffix in re.findall(r'"\$\{(D2R_ROOT|D2R_APPLE_DIR)\}/([^"\n]+)"', cmake):
        if variable == "D2R_ROOT" and suffix in ("build", "priv"):
            continue  # Optional private inputs, not source dependencies.
        path = roots[variable] / suffix
        if not path.exists():
            raise ValueError(f"missing CMake source/resource/include: {path}")
        paths.add(path)
    for platform, target, minimum_key, minimum in (
        ("macos", "d2r-macos", "LSMinimumSystemVersion", "13.0"),
        ("ios", "d2r-ios", "MinimumOSVersion", "16.0"),
    ):
        template = (APPLE / platform / "Info.plist").read_text()
        expanded = template.replace("@D2R_MINIMUM_OS@", minimum).replace(
            "@D2R_BUNDLE_IDENTIFIER@", f"com.d2recomp.{target}")
        plist = plistlib.loads(expanded.encode())
        if not plist.get("NSLocalNetworkUsageDescription"):
            raise ValueError(f"{platform}: missing Local Network usage description")
        if "NSBonjourServices" in plist:
            raise ValueError("Direct-address TCP does not advertise Bonjour services")
        for key, expected in (
            ("CFBundleExecutable", target), ("CFBundleName", target),
            ("CFBundleIdentifier", f"com.d2recomp.{target}"),
            ("CFBundlePackageType", "APPL"), (minimum_key, minimum),
        ):
            if plist.get(key) != expected:
                raise ValueError(f"{platform}: {key} must be {expected!r}")
        if platform == "ios":
            for key in ("UIFileSharingEnabled", "LSSupportsOpeningDocumentsInPlace",
                        "UIApplicationSupportsIndirectInputEvents"):
                if plist.get(key) is not True:
                    raise ValueError(f"ios: {key} must be true")
            if plist.get("UISupportsDocumentBrowser") is not True:
                raise ValueError("ios: the Files-app document browser must stay enabled")
            if plist.get("UIDeviceFamily") != [1, 2]:
                raise ValueError("ios: device family mismatch")
            # Storyboard-free launch screen built from catalog assets only.
            launch = plist.get("UILaunchScreen")
            if not isinstance(launch, dict) or set(launch) - {
                    "UIColorName", "UIImageName", "UIImageRespectsSafeAreaInsets"}:
                raise ValueError("ios: unexpected launch screen keys")
            for key, kind in (("UIColorName", "colorset"), ("UIImageName", "imageset")):
                name = launch.get(key)
                if name and not (APPLE / "Assets.xcassets" / f"{name}.{kind}" / "Contents.json").is_file():
                    raise ValueError(f"ios: launch screen {key} {name!r} is not in the asset catalog")
            if plist.get("UIStatusBarHidden") is not True or plist.get("UIRequiresFullScreen") is not True:
                raise ValueError("ios: the game shell is full screen without a status bar")
            if plist.get("UIUserInterfaceStyle") != "Dark":
                raise ValueError("ios: the keyboard and file picker must follow the app's dark look")
        validate_icon(platform, plist)
    with (APPLE / "entitlements-macos.plist").open("rb") as f:
        entitlements = plistlib.load(f)
    if entitlements.get("com.apple.security.app-sandbox") is not True:
        raise ValueError("macos sandbox must remain enabled")
    for key in ("network.client", "network.server", "files.user-selected.read-only"):
        if entitlements.get(f"com.apple.security.{key}") is not True:
            raise ValueError(f"macos missing entitlement: {key}")
    for key in ("allow-jit", "allow-unsigned-executable-memory", "disable-executable-page-protection"):
        if entitlements.get(f"com.apple.security.cs.{key}", False):
            raise ValueError(f"unexpected executable-memory entitlement: {key}")
    template = (APPLE / "ios/entitlements.plist.in").read_text()
    for enabled in (False, True):
        entry = "<key>com.apple.developer.kernel.extended-virtual-addressing</key><true/>" if enabled else ""
        values = plistlib.loads(template.replace("@D2R_IOS_EXTENDED_VA_ENTRY@", entry).encode())
        expected = {"com.apple.developer.kernel.extended-virtual-addressing": True} if enabled else {}
        if values != expected:
            raise ValueError("Unexpected iOS entitlement or implicit memory-limit/JIT capability")
    notice = (APPLE / "licenses/AbyssEngine-MIT.txt").read_text()
    if "Copyright (c) 2024 Timothy Sarbin" not in notice or "THE SOFTWARE IS PROVIDED" not in notice:
        raise ValueError("Missing AbyssEngine MIT notice")
    # Check new, not-yet-indexed files too; repo_guard tree only sees git's index.
    blocked = {".mpq", ".exe", ".dll", ".d2s", ".gpr", ".air", ".ir", ".metallib", ".a", ".o"}
    for path in APPLE.rglob("*"):
        if path.is_file():
            if path.suffix.lower() in blocked:
                raise ValueError(f"binary/asset in Apple source directory: {path}")
            blob = path.read_bytes()[:1 << 20]
            if blob.startswith(b"MZ") or b"MPQ\x1a" in blob:
                raise ValueError(f"binary/asset magic in Apple source directory: {path}")
    print(f"apple source validation: PASS ({len(paths)} CMake paths, 3 plists + 2 iOS entitlement modes, MIT notice, asset guard)")


def validate_icon(platform: str, plist: dict) -> None:
    """Icon keys name catalog entries that exist, with every file present."""
    catalog = APPLE / "Assets.xcassets"
    name = plist.get("CFBundleIconName")
    if not name:
        raise ValueError(f"{platform}: missing CFBundleIconName")
    icon_set = catalog / f"{name}.appiconset"
    contents = json.loads((icon_set / "Contents.json").read_text())
    idioms = set()
    for image in contents["images"]:
        if not (icon_set / image["filename"]).is_file():
            raise ValueError(f"{platform}: icon file missing: {image['filename']}")
        data = (icon_set / image["filename"]).read_bytes()
        if not data.startswith(b"\x89PNG\r\n\x1a\n"):
            raise ValueError(f"{platform}: icon is not a PNG: {image['filename']}")
        if image.get("platform") == "ios":
            # App Store icons are 1024 px, opaque: IHDR colour type 2 (RGB).
            width, height = int.from_bytes(data[16:20], "big"), int.from_bytes(data[20:24], "big")
            if (width, height) != (1024, 1024) or data[25] != 2:
                raise ValueError(f"{platform}: iOS icon must be 1024x1024 without alpha")
        idioms.add(image.get("platform") or image.get("idiom"))
    wanted = "ios" if platform == "ios" else "mac"
    if wanted not in idioms:
        raise ValueError(f"{platform}: icon set {name} has no {wanted} images")
    accent = plist.get("NSAccentColorName")
    if accent and not (catalog / f"{accent}.colorset" / "Contents.json").is_file():
        raise ValueError(f"{platform}: accent colour {accent!r} is not in the asset catalog")
    if platform == "macos" and plist.get("CFBundleIconFile") != name:
        raise ValueError("macos: CFBundleIconFile must match the catalog icon")


def png_size(path: Path) -> tuple[int, int]:
    data = path.read_bytes()[:24]
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError(f"not a PNG: {path}")
    return int.from_bytes(data[16:20], "big"), int.from_bytes(data[20:24], "big")


def validate_artwork() -> None:
    """What the touch overlay draws from: present, cut the way the code cuts
    it, in the order the code expects, and current with its generator."""
    catalog = APPLE / "Assets.xcassets"
    code = (APPLE / "apple_platform.m").read_text()
    # Sheets the overlay cuts into cells: name -> (columns, rows).
    sheets = {"PadPlaques": (3, 1), "RoundPlaques": (3, 1), "PadGlyphs": (4, 6), "Slab": (1, 2)}
    cuts = dict(re.findall(r'D2RSheetCell\(@"(\w+)",[^;]*?,\s*(\w+,\s*\w+)\)', code, re.S))
    constants = dict(re.findall(r"\b(D2R_GLYPH_(?:COLUMNS|ROWS)) = (\d+)", code))
    for name, grid in sheets.items():
        cut = [int(constants.get(word, word)) for word in re.split(r",\s*", cuts.get(name, "0, 0"))]
        if tuple(cut) != grid:
            raise ValueError(f"{name}: apple_platform.m cuts {cut}, the sheet is {grid[0]}x{grid[1]}")
    named = set(re.findall(r'imageNamed:@"(\w+)"', code)) | set(cuts)
    for name in sorted(named):
        image_set = catalog / f"{name}.imageset"
        columns, rows = sheets.get(name, (1, 1))
        points = set()
        for image in json.loads((image_set / "Contents.json").read_text())["images"]:
            width, height = png_size(image_set / image["filename"])
            scale = int(image["scale"].rstrip("x"))
            if width % (scale * columns) or height % (scale * rows):
                raise ValueError(f"{name}: {image['filename']} is not {columns}x{rows} whole cells at {scale}x")
            points.add((width // scale, height // scale))
        if len(points) != 1:
            raise ValueError(f"{name}: its scales disagree about the size in points")
    # A key shows the glyph at its enum value's place in the sheet. The enum
    # is the control layer's (apple_play.h): it says which picture a key has.
    enum = re.search(r"typedef enum d2r_apple_glyph \{(.*?)D2R_APPLE_GLYPH_COUNT",
                     (APPLE / "apple_play.h").read_text(), re.S)
    generator = ROOT / "tools/apple_assets/make_icon.py"
    drawn = re.search(r"^GLYPHS = \((.*?)^\)", generator.read_text(), re.S | re.M)
    if not enum or not drawn:
        raise ValueError("cannot find the glyph enum or the generator's glyph list")
    wanted = [name.lower() for name in re.findall(r"D2R_APPLE_GLYPH_(\w+)", enum.group(1))]
    sheet = re.findall(r'^    \("(\w+)",', drawn.group(1), re.M)
    if wanted != sheet or len(sheet) != sheets["PadGlyphs"][0] * sheets["PadGlyphs"][1]:
        raise ValueError(f"glyph order: apple_play.h has {wanted}, make_icon.py draws {sheet}")
    if "D2R_APPLE_GLYPH_COUNT == D2R_GLYPH_COLUMNS * D2R_GLYPH_ROWS" not in code:
        raise ValueError("apple_platform.m no longer checks the sheet against the glyph enum")
    # The committed sources and stone tile are what the generator writes today.
    check = subprocess.run([sys.executable, "-I", str(generator), "--check"],
                           capture_output=True, text=True)
    if check.returncode:
        raise ValueError(f"app artwork is stale: {(check.stdout + check.stderr).strip()}")
    # CMake's inventory is the catalog, file for file.
    listed = set(re.findall(r'"\$\{D2R_APPLE_DIR\}/(Assets\.xcassets/[^"\n]+)"',
                            (APPLE / "CMakeLists.txt").read_text()))
    on_disk = {path.relative_to(APPLE).as_posix() for path in catalog.rglob("*") if path.is_file()}
    if listed != on_disk:
        raise ValueError(f"CMake's asset inventory and the catalog differ: {sorted(listed ^ on_disk)}")
    print(f"apple artwork: PASS ({len(named)} overlay images, {len(sheet)} glyphs in sheet order, "
          f"{len(on_disk)} catalog files inventoried, generator current)")


def validate_screenshot(path: Path) -> None:
    # Exact independent oracle for display_check.c's synthetic frame at a 1x view.
    data = path.read_bytes()
    header, width_height, maximum, pixels = data.split(b"\n", 3)
    if (header, width_height, maximum) != (b"P6", b"640 480", b"255"):
        raise ValueError("expected a 640x480 binary PPM")
    if len(pixels) != 640 * 480 * 3:
        raise ValueError("incorrect screenshot payload length")
    for y in range(480):
        for x in range(640):
            index = (x // 8 + y // 8) % 256
            expected = bytes((index, 255 - index, index ^ 0x55))
            offset = (y * 640 + x) * 3
            if pixels[offset:offset + 3] != expected:
                raise ValueError(f"screenshot pixel mismatch at ({x}, {y})")
    print("apple synthetic screenshot: PASS (307200 pixels match RGB oracle)")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--screenshot", type=Path)
    args = parser.parse_args()
    try:
        validate_sources()
        validate_artwork()
        if args.screenshot:
            validate_screenshot(args.screenshot)
    except (ValueError, OSError, KeyError, plistlib.InvalidFileException) as error:
        print(f"apple validation: FAIL: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
