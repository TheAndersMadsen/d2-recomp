#!/usr/bin/env python3
"""Cross-check the kernel32_text adapter registry against the catalogue.

Usage (repo root, after building the test binary, see kernel32_text_test.c):
    python3 -I tests/claude_wave4/kernel32_text_contract_check.py \
        build/claude-wave4/kernel32_text/k32t_test

Verifies, for every shim the adapter registers (`k32t_test --dump`), that
metadata/win32-import-contracts.json has a verified KERNEL32 stdcall row
whose stack_bytes equals the registered nargs*4. If the private 1.14b
export build/ghidra/game114b_meta.json exists it also reports which game
KERNEL32 imports of this lane are registered / left to other lanes.
Stdlib only; reads only the catalogue and the optional private export.
"""
import json
import os
import subprocess
import sys

# Imports this lane owns (brief). Anything the game imports from this set
# must be registered; anything else in the lane-adjacent list is reported
# as "left to another lane".
EXPECTED_NAMES = {
    'GetCommandLineA',
    'GetEnvironmentStrings',
    'GetEnvironmentStringsW',
    'FreeEnvironmentStringsA',
    'FreeEnvironmentStringsW',
    'GetACP',
    'GetOEMCP',
    'IsValidCodePage',
    'GetCPInfo',
    'MultiByteToWideChar',
    'WideCharToMultiByte',
    'GetUserDefaultLangID',
    'GetSystemDefaultLangID',
    'GetUserDefaultLCID',
    'GetSystemDefaultLCID',
    'GetLocaleInfoA',
    'GetLocaleInfoW',
    'IsValidLocale',
    'EnumSystemLocalesA',
    'LCMapStringA',
    'LCMapStringW',
    'GetStringTypeA',
    'GetStringTypeW',
    'CompareStringA',
    'CompareStringW',
    'lstrlenA',
    'GetLastError',
    'SetLastError',
}

OTHER_LANES = {
    "GetEnvironmentVariableA", "SetEnvironmentVariableA", "GetVersion",
    "GetVersionExA", "GetStdHandle", "SetStdHandle", "OutputDebugStringA",
    "GetPrivateProfileStringA", "GetProfileStringA", "GetLogicalDriveStringsA",
    "GetModuleFileNameA", "GetModuleHandleA",
}


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    dump = subprocess.run([argv[1], "--dump"], check=True, capture_output=True,
                          text=True).stdout.split("\n")
    registered = {}
    bad = 0
    for line in dump:
        if line.strip():
            name, bytes_, conv = line.split()
            if name in registered:
                print(f"DUPLICATE registered shim: {name}")
                bad += 1
            registered[name] = (int(bytes_), conv)

    with open(os.path.join(root, "metadata", "win32-import-contracts.json")) as f:
        cat = json.load(f)
    rows = {c["symbol"]: c for c in cat["contracts"]
            if c.get("dll") == "kernel32.dll" and "symbol" in c}

    if set(registered) != EXPECTED_NAMES:
        print(f"REGISTRY missing={sorted(EXPECTED_NAMES - set(registered))} "
              f"unexpected={sorted(set(registered) - EXPECTED_NAMES)}")
        bad += 1
    for name, (nbytes, conv) in sorted(registered.items()):
        row = rows.get(name)
        if row is None:
            print(f"MISSING catalogue row: {name}")
            bad += 1
        elif row["status"] != "verified" or row["calling_convention"] != conv \
                or row["stack_bytes"] != nbytes:
            print(f"MISMATCH {name}: registered {nbytes}/{conv}, catalogue "
                  f"{row['stack_bytes']}/{row['calling_convention']}/{row['status']}")
            bad += 1
    print(f"{len(registered) - bad}/{len(registered)} registered shims agree "
          f"with the verified catalogue (stdcall, stack_bytes)")

    meta_path = os.path.join(root, "build", "ghidra", "game114b_meta.json")
    if os.path.exists(meta_path):
        with open(meta_path) as f:
            imps = json.load(f)["imports"]
        k32 = sorted({i["name"] for i in imps
                      if (i.get("library") or "").upper() == "KERNEL32.DLL"
                      and i.get("name")})
        covered = [n for n in k32 if n in registered]
        other = [n for n in k32 if n in OTHER_LANES]
        print(f"1.14b KERNEL32 named imports: {len(k32)}; registered by this "
              f"adapter: {len(covered)}; adjacent, left to other lanes: "
              f"{len(other)} ({', '.join(other)})")
        not_in_game = sorted(set(registered) - set(k32))
        print(f"registered but not imported by 1.14b Game.exe: "
              f"{len(not_in_game)} ({', '.join(not_in_game) or '-'})")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
