#!/usr/bin/env python3
"""Independent acceptance auditor for the guest-import adapter lanes.

Two entry points, stdlib only:

    python3 tools/recomp/test_adapter_contracts.py            # self-test
    python3 tools/recomp/test_adapter_contracts.py audit ...  # audit the tree

The self-test is hermetic: it proves the auditor itself with synthetic PEs and
independently authored fixture adapters under
tests/claude_wave4/adapter_acceptance_fixtures/, using the real dispatcher.

`audit` looks for the registration functions
    d2r_register_kernel32_{memory,process,files,sync,text,boot}
    d2r_register_{advapi,user32,gdi32,misc,audio_stubs,socket_stubs}
in the runtime sources. A lane whose function is not defined is reported
PENDING — never PASS. For each present lane it links the real runtime with
`-Wl,--wrap=d2r_register_shim*`, records what is ACTUALLY registered
(header declarations and function bodies are not registrations), and checks:
duplicate bindings, catalogue contracts (stdcall stack bytes, cdecl/varargs
callee pop 0, PtInRect = 3 dwords), exact-spelling reachability, replay
stability, frozen-setup registration, real dispatcher marshaling through a
synthetic PE, cold multi-thread dispatch, guest-pointer out layouts with guard
pages, and callback/thread isolation. Complete-game boot is an external
criterion this tool cannot establish.

Private artifacts go under build/claude-wave4/adapter_acceptance/, or under
$D2R_ADAPTER_ACCEPTANCE_OUT when set (it must still resolve inside build/), so
a driver can keep its scratch apart from other agents' evidence.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))

CATALOGUE = ROOT / "metadata/win32-import-contracts.json"
FIXTURES = ROOT / "tests/claude_wave4/adapter_acceptance_fixtures"
HARNESS_C = FIXTURES / "harness/acceptance_harness.c"
OUT_ROOT = Path(os.environ.get("D2R_ADAPTER_ACCEPTANCE_OUT")
               or ROOT / "build/claude-wave4/adapter_acceptance")
REQUIRED_IMPORTS = ROOT / "metadata/boot/required_imports.txt"

# lane -> DLLs it may bind. A kernel32 lane binding USER32 is almost surely a
# copy/paste bug; `misc` is the only lane allowed to span libraries.
LANES: dict[str, set[str] | None] = {
    "kernel32_memory": {"kernel32.dll"},
    "kernel32_process": {"kernel32.dll", "winmm.dll"},  # timeGetTime lives here
    "kernel32_files": {"kernel32.dll"},
    "kernel32_sync": {"kernel32.dll"},
    "kernel32_text": {"kernel32.dll"},
    "kernel32_boot": {"kernel32.dll"},  # CRT console/debugger/SEH-filter imports
    "advapi": {"advapi32.dll"},
    "user32": {"user32.dll"},
    "gdi32": {"gdi32.dll"},
    "misc": None,
    "audio_stubs": {"dsound.dll", "winmm.dll", "dsound.dll", "ijl11.dll", "smackw32.dll",
                    "binkw32.dll", "ddraw.dll", "dinput.dll"},
    "socket_stubs": {"ws2_32.dll", "wsock32.dll"},
}
LANE_FUNC = {lane: f"d2r_register_{lane}" for lane in LANES}

# Independently authored (Microsoft API documentation) x86 facts, deliberately
# NOT read from the catalogue: (dll, name) -> (convention, fixed stack bytes).
# They guard both the catalogue and every registration.
ANCHORS: dict[tuple[str, str], tuple[str, int]] = {}
for _dll, _conv, _rows in [
    ("kernel32.dll", "stdcall", {
        "GetTickCount": 0, "Sleep": 4, "MulDiv": 12, "HeapCreate": 12, "HeapDestroy": 4,
        "HeapAlloc": 12, "HeapFree": 12, "HeapReAlloc": 16, "HeapSize": 12,
        "GetProcessHeap": 0, "VirtualAlloc": 16, "VirtualFree": 12, "VirtualProtect": 16,
        "VirtualQuery": 12, "GlobalAlloc": 8, "GlobalFree": 4, "GlobalLock": 4,
        "GlobalUnlock": 4, "GlobalReAlloc": 12, "GlobalSize": 4, "CreateFileA": 28,
        "ReadFile": 20, "WriteFile": 20, "SetFilePointer": 16, "GetFileSize": 8,
        "CloseHandle": 4, "GetModuleHandleA": 4, "GetModuleFileNameA": 12,
        "GetProcAddress": 8, "LoadLibraryA": 4, "FreeLibrary": 4, "GetCommandLineA": 0,
        "GetStartupInfoA": 4, "GetVersionExA": 4, "GetSystemInfo": 4,
        "GetCurrentThreadId": 0, "CreateThread": 24, "ExitThread": 4,
        "WaitForSingleObject": 8, "CreateEventA": 16, "SetEvent": 4,
        "InitializeCriticalSection": 4, "EnterCriticalSection": 4,
        "LeaveCriticalSection": 4, "DeleteCriticalSection": 4,
        "QueryPerformanceCounter": 4, "QueryPerformanceFrequency": 4,
        "GetSystemTimeAsFileTime": 4, "lstrcpyA": 8, "lstrlenA": 4, "lstrcatA": 8,
        "lstrcpynA": 12, "MultiByteToWideChar": 24, "WideCharToMultiByte": 32,
        "FindFirstFileA": 8, "FindNextFileA": 8, "FindClose": 4, "TlsAlloc": 0,
        "TlsGetValue": 4, "TlsSetValue": 8, "GetLastError": 0, "SetLastError": 4,
        "CreateMutexA": 12, "GetLocalTime": 4, "GetSystemTime": 4,
        "GlobalMemoryStatus": 4, "GetTimeZoneInformation": 4, "GetCurrentDirectoryA": 8,
        "GetWindowsDirectoryA": 8, "GetSystemDirectoryA": 8, "GetCurrentProcess": 0,
        "GetCurrentThread": 0, "GetCurrentProcessId": 0, "GetFileType": 4,
        "FlushFileBuffers": 4, "GetVersion": 0}),
    ("user32.dll", "stdcall", {
        "PtInRect": 12, "wvsprintfA": 12, "CreateWindowExA": 48, "RegisterClassExA": 4,
        "RegisterClassA": 4, "ShowWindow": 8, "PeekMessageA": 20, "GetMessageA": 16,
        "DispatchMessageA": 4, "TranslateMessage": 4, "SetWindowPos": 28,
        "GetClientRect": 8, "GetWindowRect": 8, "GetCursorPos": 4, "SetCursorPos": 8,
        "GetSystemMetrics": 4, "MessageBoxA": 16, "DefWindowProcA": 16,
        "PostMessageA": 16, "SendMessageA": 16, "SetTimer": 16, "KillTimer": 8,
        "ClientToScreen": 8, "ScreenToClient": 8, "AdjustWindowRect": 12,
        "AdjustWindowRectEx": 16, "GetKeyState": 4, "SetCursor": 4, "ShowCursor": 4,
        "LoadCursorA": 8, "LoadIconA": 8, "MoveWindow": 24, "FindWindowA": 8,
        "ClipCursor": 4, "GetDC": 4, "ReleaseDC": 8, "DrawTextA": 20,
        "LoadStringA": 16, "SetRect": 20, "OffsetRect": 12, "InflateRect": 12,
        "CopyRect": 8, "DestroyWindow": 4, "UpdateWindow": 4, "SetFocus": 4,
        "PostQuitMessage": 4}),
    ("gdi32.dll", "stdcall", {
        "BitBlt": 36, "StretchDIBits": 52, "CreateCompatibleDC": 4, "DeleteDC": 4,
        "SelectObject": 8, "DeleteObject": 4, "CreateDIBSection": 24,
        "SetDIBColorTable": 16, "GetDeviceCaps": 8, "CreatePalette": 4,
        "GetStockObject": 4, "CreateCompatibleBitmap": 12, "SetBkMode": 8,
        "TextOutA": 20, "GetTextExtentPoint32A": 16, "SetDIBitsToDevice": 48,
        "StretchBlt": 44, "RealizePalette": 4, "SelectPalette": 12, "SetTextColor": 8}),
    ("advapi32.dll", "stdcall", {
        "RegOpenKeyExA": 20, "RegCloseKey": 4, "RegQueryValueExA": 24,
        "RegSetValueExA": 24, "RegCreateKeyExA": 36, "RegDeleteKeyA": 8,
        "RegDeleteValueA": 8, "RegEnumKeyExA": 32, "GetUserNameA": 8,
        "RegOpenKeyA": 12, "RegCreateKeyA": 12}),
    ("winmm.dll", "stdcall", {
        "timeGetTime": 0, "timeBeginPeriod": 4, "timeEndPeriod": 4, "timeKillEvent": 4,
        "timeSetEvent": 20, "mciSendCommandA": 16, "PlaySoundA": 12}),
    ("ws2_32.dll", "stdcall", {
        "WSAStartup": 8, "WSACleanup": 0, "socket": 12, "closesocket": 4, "htons": 4,
        "bind": 12, "connect": 12, "send": 16, "recv": 16, "select": 20,
        "gethostname": 8, "ntohs": 4, "htonl": 4, "ntohl": 4}),
]:
    for _name, _bytes in _rows.items():
        ANCHORS[(_dll, _name)] = (_conv, _bytes)
ANCHORS[("user32.dll", "wsprintfA")] = ("cdecl", 0)


# ---------------------------------------------------------------------------
# small helpers
# ---------------------------------------------------------------------------

def finding(code: str, severity: str, message: str, *, lane: str = "",
            subject: str = "", fix: str = "") -> dict[str, str]:
    return {"code": code, "severity": severity, "lane": lane, "subject": subject,
            "message": message, "fix": fix or FIX.get(code, "")}


FIX = {
    "DUP_BINDING_SAME_LANE": "Register each DLL!name once; d2r_register_shim silently replaces earlier entries.",
    "DUP_BINDING_CROSS_LANE": "Move the import to exactly one lane; registration order currently decides the winner.",
    "NO_CONTRACT_BINDABLE": "Add a verified contract to metadata/win32-import-contracts.json before registering.",
    "UNBINDABLE_UNKNOWN_CONV": "Do not register: the catalogue has no verified convention, the dispatcher traps at bind. Resolve the contract first; never guess.",
    "UNBINDABLE_NO_STACK_BYTES": "Contract has no fixed stack_bytes, the dispatcher traps for stdcall.",
    "CONV_MISMATCH": "Register with the contract's convention (cdecl callee pops 0, stdcall pops stack_bytes).",
    "NARGS_MISMATCH": "nargs is stack DWORDS = stack_bytes/4 (PtInRect is 3, not 2).",
    "CDECL_FIXED_ARGS": "For cdecl varargs register only the fixed leading dwords; read the rest with d2r_shim_arg().",
    "ANCHOR_REG_MISMATCH": "Registration disagrees with the independently documented x86 signature.",
    "ANCHOR_CATALOGUE_CONFLICT": "The catalogue disagrees with the independently documented signature; review the evidence before trusting either.",
    "NEAR_MISS_NAME": "The registered spelling can never match a PE import (exact, case-sensitive name); fix the spelling.",
    "BAD_DLL_NAME": "DLL must be the import-descriptor basename including .dll (case-insensitive).",
    "REG_REJECTED": "d2r_register_shim returned -1 (bad arguments, name too long, nargs > 16, or registry full).",
    "REG_UNSTABLE": "Replay after d2r_shim_reset must preserve registration order, multiplicity, lane, body and ABI identity.",
    "HARNESS_PROTOCOL": "Require complete versioned harness output and reconcile every expected lane, registration and result; rerun after repairing the first missing or malformed row.",
    "REG_LATE": "Register only during single-threaded process setup, before guest threads run.",
    "LANE_FAILED": "The lane function reported failure.",
    "LANE_SPAWNED_THREAD": "Registration must not start threads.",
    "LANE_EMPTY": "A lane that registers nothing is a stub; do not count it as coverage.",
    "LANE_SIGNATURE": "Registration functions must take (void) and return void or int to be driven.",
    "CPU_GLOBAL": "Keep guest cpu pointers per call (use the shim's `c` / d2r_current_cpu()); a global breaks multi-thread guests.",
    "BUILD_FAILED": "The runtime plus adapter sources did not build/link; see the log.",
    "COMPILE_WARNING": "Adapter sources must be -Wall -Wextra clean.",
    "HARNESS_CRASH": "The harness process crashed or timed out; see the log.",
    "PROBE_TRAP": "The real dispatcher traps when this import is called.",
    "PROBE_MISMATCH": "The real dispatcher marshaled this import incorrectly.",
    "CONCURRENT_FAIL": "Cold multi-thread dispatch of the registered imports disagreed.",
    "OUT_LAYOUT": "Guest-pointer out parameter layout/extent violated.",
    "ISOLATION_FAIL": "Callback/thread isolation of the existing dispatcher failed.",
    "LANE_DLL": "Lane binds a DLL outside its remit.",
    "DECLARED_NOT_REGISTERED": "Register the import or remove it from the lane's declared inventory/docs.",
    "REGISTERED_NOT_DECLARED": "Keep the lane inventory (table/doc) in sync with its registrations.",
    "DECLARED_NARGS_DIFFER": "The inventory and the registration disagree about stack dwords.",
    "INVENTORY_UNCHECKED": "The lane's declared inventory was not compared; fix the glue or the API.",
    "INVENTORY_EMPTY": "A lane whose own inventory is empty cannot be cross-checked.",
    "PARTIAL_CONTRACT": "Contract is partial: verify the signature before relying on this binding.",
    "UNKNOWN_IMPORT": "Not an import of the observed image or catalogue; unreachable until a contract exists.",
}


def lev(a: str, b: str) -> int:
    prev = list(range(len(b) + 1))
    for i, ca in enumerate(a, 1):
        cur = [i]
        for j, cb in enumerate(b, 1):
            cur.append(min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (ca != cb)))
        prev = cur
    return prev[-1]


def confined(path: Path) -> Path:
    """Private artifacts only under the ignored build/ tree."""
    resolved = path.resolve()
    build = (ROOT / "build").resolve()
    # Harness.build removes its output directory before regenerating it.
    # Never let a caller select the shared build root itself.
    if build not in resolved.parents:
        raise SystemExit(f"refusing artifact outside build/: {path}")
    return resolved


# ---------------------------------------------------------------------------
# catalogue
# ---------------------------------------------------------------------------

class Catalogue:
    def __init__(self, doc: dict[str, Any]):
        self.rows = doc["contracts"]
        self.by_name: dict[tuple[str, str], dict] = {}
        self.by_ord: dict[tuple[str, int], dict] = {}
        self.dlls: set[str] = set()
        self.names_by_dll: dict[str, list[str]] = {}
        for row in self.rows:
            dll = row["dll"].lower()
            self.dlls.add(dll)
            if "symbol" in row:
                self.by_name[(dll, row["symbol"])] = row
                self.names_by_dll.setdefault(dll, []).append(row["symbol"])
            else:
                self.by_ord[(dll, row["ordinal"])] = row

    @classmethod
    def load(cls, path: Path = CATALOGUE) -> "Catalogue":
        return cls(json.loads(Path(path).read_text()))

    def lookup(self, dll: str, name: str, ordinal: int, by_ordinal: bool):
        dll = dll.lower()
        return self.by_ord.get((dll, ordinal)) if by_ordinal else self.by_name.get((dll, name))

    def contracts_tsv(self) -> str:
        letter = {"stdcall": "s", "cdecl": "c"}
        lines = []
        for row in self.rows:
            sb = row.get("stack_bytes")
            lines.append("\t".join([
                row["dll"], row.get("symbol", ""), str(row.get("ordinal", 0)),
                letter.get(row.get("calling_convention"), "u"),
                str(sb if isinstance(sb, int) else -1)]))
        return "\n".join(lines) + "\n"


# ---------------------------------------------------------------------------
# lane discovery and lints
# ---------------------------------------------------------------------------

def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def discover(roots: list[Path]) -> dict[str, dict[str, Any]]:
    """lane -> {file, ret, params, static, line}; only real definitions count."""
    found: dict[str, dict[str, Any]] = {}
    pattern = re.compile(
        r"(?m)^[ \t]*(?P<static>static\s+)?(?P<ret>[A-Za-z_][\w \t\*]*?)\s+"
        r"(?P<name>d2r_register_(?:%s))\s*\((?P<params>[^)]*)\)\s*\{" % "|".join(LANES))
    for root in roots:
        files = [root] if root.is_file() else sorted(root.rglob("*.c"))
        for f in files:
            if f.name.endswith("_test.c"):
                continue
            try:
                text = strip_comments(f.read_text(errors="replace"))
            except OSError:
                continue
            for m in pattern.finditer(text):
                lane = m["name"][len("d2r_register_"):]
                found.setdefault(lane, {
                    "file": f, "ret": m["ret"].strip(), "params": m["params"].strip(),
                    "static": bool(m["static"]), "line": text.count("\n", 0, m.start()) + 1})
    return found


def lint_sources(files: list[Path]) -> list[dict[str, str]]:
    out = []
    glob = re.compile(r"(?m)^(?!\s)(?P<decl>static\s+(?!_Thread_local|__thread)[^\n;(]*\bd2r_cpu\b[^\n;(]*);")
    for f in files:
        try:
            text = strip_comments(f.read_text(errors="replace"))
        except OSError:
            continue
        for m in glob.finditer(text):
            out.append(finding("CPU_GLOBAL", "defect",
                               f"{f.name}:{text.count(chr(10), 0, m.start()) + 1}: file-scope "
                               f"`{m['decl'].strip()}` is shared by every guest thread",
                               subject=f.name))
    return out


# ---------------------------------------------------------------------------
# synthetic PE (independently authored; imports only)
# ---------------------------------------------------------------------------

def build_pe(imports: list[tuple[str, str | int]], base: int = 0x00400000) -> bytes:
    """PE32/i386 with an import directory for `imports` ((dll, name|ordinal))."""
    groups: dict[str, list[str | int]] = {}
    for dll, ident in imports:
        groups.setdefault(dll, [])
        if ident not in groups[dll]:
            groups[dll].append(ident)
    rd = bytearray((len(groups) + 1) * 20)
    desc = {}
    for dll, idents in groups.items():
        int_off = len(rd)
        rd += b"\0" * (4 * (len(idents) + 1))
        iat_off = len(rd)
        rd += b"\0" * (4 * (len(idents) + 1))
        name_off = len(rd)
        rd += dll.encode() + b"\0"
        if len(rd) % 2:
            rd += b"\0"
        desc[dll] = (int_off, iat_off, name_off)
        for i, ident in enumerate(idents):
            if isinstance(ident, int):
                val = 0x80000000 | ident
            else:
                val = 0x2000 + len(rd)
                rd += b"\0\0" + ident.encode() + b"\0"
                if len(rd) % 2:
                    rd += b"\0"
            struct.pack_into("<I", rd, int_off + 4 * i, val)
            struct.pack_into("<I", rd, iat_off + 4 * i, val)
    for n, (dll, (int_off, iat_off, name_off)) in enumerate(desc.items()):
        struct.pack_into("<IIIII", rd, 20 * n, 0x2000 + int_off, 0, 0, 0x2000 + name_off,
                         0x2000 + iat_off)
    raw_rd = (len(rd) + 0x1FF) & ~0x1FF
    size_of_image = 0x2000 + ((len(rd) + 0xFFF) & ~0xFFF)
    f = bytearray(0x600 + raw_rd)
    f[0:2] = b"MZ"
    struct.pack_into("<I", f, 0x3C, 0x40)
    f[0x40:0x44] = b"PE\0\0"
    coff, opt = 0x44, 0x58
    struct.pack_into("<HHIIIHH", f, coff, 0x014C, 2, 0, 0, 0, 224, 0x0102)
    struct.pack_into("<H", f, opt, 0x010B)
    struct.pack_into("<I", f, opt + 16, 0x1000)         # entry RVA
    struct.pack_into("<I", f, opt + 28, base)
    struct.pack_into("<II", f, opt + 32, 0x1000, 0x200)
    struct.pack_into("<H", f, opt + 40, 4)
    struct.pack_into("<H", f, opt + 48, 4)
    struct.pack_into("<II", f, opt + 56, size_of_image, 0x400)
    struct.pack_into("<H", f, opt + 68, 3)
    struct.pack_into("<I", f, opt + 92, 16)
    struct.pack_into("<II", f, opt + 96 + 8, 0x2000, (len(groups) + 1) * 20)
    sect = opt + 224
    for i, (name, va, vsize, raw, ptr, ch) in enumerate([
            (b".text", 0x1000, 0x1000, 0x200, 0x400, 0x60000020),
            (b".rdata", 0x2000, len(rd), raw_rd, 0x600, 0x40000040)]):
        o = sect + 40 * i
        f[o:o + len(name)] = name
        struct.pack_into("<IIIIII", f, o + 8, vsize, va, raw, ptr, 0, 0)
        struct.pack_into("<I", f, o + 36, ch)
    f[0x400] = 0xC3
    f[0x600:0x600 + len(rd)] = rd
    return bytes(f)


# ---------------------------------------------------------------------------
# guest-pointer layout cases (independently authored facts)
# ---------------------------------------------------------------------------
# Each case: id, dll, name, args, pre, ret, chk. Arg forms: ("imm", v),
# ("out", size), ("cstr", text), ("bytes", hex). Checks (arg, off, len, kind):
# written | z | eq:HEX | u16in:lo:hi | u32in:lo:hi | cstr:TEXT | cstrlen_ret.
# Every guest buffer is placed twice (guard page after it, then before it) and
# canary slack around it must stay untouched.

def LE(*vals: int) -> str:
    return b"".join(struct.pack("<I", v & 0xFFFFFFFF) for v in vals).hex()


def _case(cid, dll, name, args, ret="any", chk=(), pre=()):
    return {"id": cid, "dll": dll, "name": name, "args": list(args), "ret": ret,
            "chk": list(chk), "pre": list(pre)}


K, U = "kernel32.dll", "user32.dll"
RECT_0_0_10_10 = LE(0, 0, 10, 10)
OUT_CASES = [
    _case("GetSystemInfo", K, "GetSystemInfo", [("out", 36)],
          chk=[(0, 0, 2, "u16in:0:0"), (0, 4, 4, "u32in:4096:4096"),
               (0, 20, 4, "u32in:1:1024"), (0, 28, 4, "u32in:65536:65536")]),
    _case("GetVersionExA", K, "GetVersionExA", [("out", 148)], ret="nz",
          pre=[(0, 0, LE(148))],
          chk=[(0, 0, 4, "u32in:148:148"), (0, 4, 4, "u32in:4:10"), (0, 16, 4, "u32in:1:2")]),
    _case("GetStartupInfoA", K, "GetStartupInfoA", [("out", 68)],
          chk=[(0, 0, 4, "u32in:68:68")]),
    _case("GetSystemTimeAsFileTime", K, "GetSystemTimeAsFileTime", [("out", 8)],
          chk=[(0, 4, 4, "u32in:0x01B21DD2:0x7FFFFFFF")]),
    _case("QueryPerformanceFrequency", K, "QueryPerformanceFrequency", [("out", 8)],
          ret="nz", chk=[(0, 0, 8, "written")]),
    _case("QueryPerformanceCounter", K, "QueryPerformanceCounter", [("out", 8)],
          ret="nz", chk=[(0, 0, 8, "written")]),
    _case("GetLocalTime", K, "GetLocalTime", [("out", 16)],
          chk=[(0, 0, 2, "u16in:2000:2200"), (0, 2, 2, "u16in:1:12"), (0, 4, 2, "u16in:0:6"),
               (0, 6, 2, "u16in:1:31"), (0, 8, 2, "u16in:0:23"), (0, 10, 2, "u16in:0:59"),
               (0, 12, 2, "u16in:0:59"), (0, 14, 2, "u16in:0:999")]),
    _case("GetSystemTime", K, "GetSystemTime", [("out", 16)],
          chk=[(0, 0, 2, "u16in:2000:2200"), (0, 2, 2, "u16in:1:12"), (0, 6, 2, "u16in:1:31")]),
    _case("GlobalMemoryStatus", K, "GlobalMemoryStatus", [("out", 32)],
          pre=[(0, 0, LE(32))],
          chk=[(0, 0, 4, "u32in:32:32"), (0, 4, 4, "u32in:0:100"), (0, 8, 4, "written")]),
    _case("GetModuleFileNameA", K, "GetModuleFileNameA",
          [("imm", 0), ("out", 260), ("imm", 260)], ret="in:1:259",
          chk=[(1, 0, 260, "cstrlen_ret")]),
    _case("GetModuleFileNameA_truncated", K, "GetModuleFileNameA",
          [("imm", 0), ("out", 4), ("imm", 4)], ret="in:4:4"),
    _case("GetCurrentDirectoryA", K, "GetCurrentDirectoryA", [("imm", 260), ("out", 260)],
          ret="nz", chk=[(1, 0, 260, "cstrlen_ret")]),
    _case("GetWindowsDirectoryA", K, "GetWindowsDirectoryA", [("out", 260), ("imm", 260)],
          ret="nz", chk=[(0, 0, 260, "cstrlen_ret")]),
    _case("GetSystemDirectoryA", K, "GetSystemDirectoryA", [("out", 260), ("imm", 260)],
          ret="nz", chk=[(0, 0, 260, "cstrlen_ret")]),
    _case("lstrcpyA", K, "lstrcpyA", [("out", 6), ("cstr", "hello")], ret="nz",
          chk=[(0, 0, 6, "cstr:hello")]),
    _case("lstrcpynA", K, "lstrcpynA", [("out", 6), ("cstr", "hello world"), ("imm", 6)],
          ret="nz", chk=[(0, 0, 6, "cstr:hello")]),
    _case("lstrcatA", K, "lstrcatA", [("out", 7), ("cstr", "def")], ret="nz",
          pre=[(0, 0, "61626300")], chk=[(0, 0, 7, "cstr:abcdef")]),
    _case("lstrlenA", K, "lstrlenA", [("cstr", "hello")], ret="in:5:5"),
    _case("wsprintfA_cdecl_exact_buffer", U, "wsprintfA",
          [("out", 6), ("cstr", "%d-%s"), ("imm", 42), ("cstr", "xy")], ret="in:5:5",
          chk=[(0, 0, 6, "cstr:42-xy")]),
    _case("wsprintfA_flags", U, "wsprintfA",
          [("out", 18), ("cstr", "%04x|%5d|%-4d|%c"), ("imm", 0xBEEF), ("imm", 42),
           ("imm", 7), ("imm", ord("Z"))], ret="in:17:17",
          chk=[(0, 0, 18, "cstr:beef|   42|7   |Z")]),
    _case("wvsprintfA_va_list", U, "wvsprintfA",
          [("out", 4), ("cstr", "%d %d"), ("bytes", LE(7, 9))], ret="in:3:3",
          chk=[(0, 0, 4, "cstr:7 9")]),
    _case("MultiByteToWideChar", K, "MultiByteToWideChar",
          [("imm", 0), ("imm", 0), ("cstr", "AB"), ("imm", 0xFFFFFFFF), ("out", 6), ("imm", 3)],
          ret="in:3:3", chk=[(4, 0, 6, "eq:410042000000")]),
    _case("WideCharToMultiByte", K, "WideCharToMultiByte",
          [("imm", 0), ("imm", 0), ("bytes", "410042000000"), ("imm", 0xFFFFFFFF),
           ("out", 3), ("imm", 3), ("imm", 0), ("imm", 0)],
          ret="in:3:3", chk=[(4, 0, 3, "cstr:AB")]),
    _case("PtInRect_inside", U, "PtInRect", [("bytes", RECT_0_0_10_10), ("imm", 5), ("imm", 5)],
          ret="in:1:1"),
    _case("PtInRect_origin_included", U, "PtInRect",
          [("bytes", RECT_0_0_10_10), ("imm", 0), ("imm", 0)], ret="in:1:1"),
    _case("PtInRect_far_edge_excluded", U, "PtInRect",
          [("bytes", RECT_0_0_10_10), ("imm", 10), ("imm", 10)], ret="z"),
    _case("PtInRect_negative_x", U, "PtInRect",
          [("bytes", RECT_0_0_10_10), ("imm", 0xFFFFFFFF), ("imm", 5)], ret="z"),
    _case("GetCursorPos", U, "GetCursorPos", [("out", 8)], ret="nz", chk=[(0, 0, 8, "written")]),
    _case("SetRect", U, "SetRect",
          [("out", 16), ("imm", 1), ("imm", 2), ("imm", 3), ("imm", 4)], ret="nz",
          chk=[(0, 0, 16, "eq:" + LE(1, 2, 3, 4))]),
    _case("OffsetRect", U, "OffsetRect", [("out", 16), ("imm", 5), ("imm", 6)], ret="nz",
          pre=[(0, 0, LE(1, 2, 3, 4))], chk=[(0, 0, 16, "eq:" + LE(6, 8, 8, 10))]),
    _case("InflateRect", U, "InflateRect", [("out", 16), ("imm", 1), ("imm", 1)], ret="nz",
          pre=[(0, 0, LE(1, 2, 3, 4))], chk=[(0, 0, 16, "eq:" + LE(0, 1, 4, 5))]),
    _case("CopyRect", U, "CopyRect", [("out", 16), ("bytes", LE(1, 2, 3, 4))], ret="nz",
          chk=[(0, 0, 16, "eq:" + LE(1, 2, 3, 4))]),
    _case("VirtualQuery_main_stack", K, "VirtualQuery",
          [("imm", 0x002FF123), ("out", 28), ("imm", 28)], ret="in:28:28",
          chk=[(1, 0, 4, "u32in:0x2FF000:0x2FF000"), (1, 12, 4, "u32in:0x1000:0x100000"),
               (1, 16, 4, "u32in:0x1000:0x1000")]),
    _case("GetTimeZoneInformation", K, "GetTimeZoneInformation", [("out", 172)],
          ret="in:0:2", chk=[(0, 0, 4, "written")]),
    _case("WSAStartup", "ws2_32.dll", "WSAStartup", [("imm", 0x0202), ("out", 400)], ret="z",
          chk=[(1, 0, 2, "u16in:0x202:0x202"), (1, 2, 2, "u16in:0x101:0x202")]),
]


def render_cases(cases: list[dict], registered: set[tuple[str, str]]) -> tuple[str, list[str]]:
    lines, pending = [], []
    for c in cases:
        if (c["dll"].lower(), c["name"]) not in registered:
            pending.append(c["id"])
            continue
        lines.append(f"CASE\t{c['id']}\t{c['dll']}\t{c['name']}")
        for kind, val in c["args"]:
            lines.append(f"ARG\t{kind}\t{val}")
        for arg, off, hexv in c["pre"]:
            lines.append(f"PRE\t{arg}\t{off}\t{hexv}")
        lines.append(f"RET\t{c['ret']}")
        for arg, off, ln, kind in c["chk"]:
            lines.append(f"CHK\t{arg}\t{off}\t{ln}\t{kind}")
    return "\n".join(lines) + "\n", pending


# ---------------------------------------------------------------------------
# analysis (pure; unit tested without a compiler)
# ---------------------------------------------------------------------------

def reg_ident(r: dict) -> str:
    return f"#{r['ordinal']}" if r["by_ordinal"] else r["name"]


def reg_key(r: dict) -> tuple[str, str]:
    return r["dll"].lower(), reg_ident(r)


def analyze_registrations(regs: list[dict], cat: Catalogue, *, require_replay: bool = False) -> list[dict]:
    """regs: pass-0 and pass-1 records ({pass,lane,dll,name,ordinal,by_ordinal,
    conv(0 stdcall/1 cdecl),nargs,late,rc,fn}). Findings only; no I/O."""
    out: list[dict] = []
    first = [r for r in regs if r["pass"] == 0]
    for r in first:
        lane, ident = r["lane"], f"{r['dll']}!{reg_ident(r)}"
        conv = "cdecl" if r["conv"] == 1 else "stdcall"
        if r["rc"] != 0:
            out.append(finding("REG_REJECTED", "defect", f"{ident} was rejected by d2r_register_shim",
                               lane=lane, subject=ident))
            continue
        if r["late"]:
            out.append(finding("REG_LATE", "defect",
                               f"{ident} registered after setup / off the main thread",
                               lane=lane, subject=ident))
        if not re.fullmatch(r"[A-Za-z0-9_.-]+\.[Dd][Ll][Ll]", r["dll"]):
            out.append(finding("BAD_DLL_NAME", "defect",
                               f"DLL name {r['dll']!r} lacks the .dll suffix, so it never matches an import "
                               f"descriptor (registered {r['name'] or '#' + str(r['ordinal'])})",
                               lane=lane, subject=ident))
            continue
        allowed = LANES.get(lane)
        if allowed is not None and r["dll"].lower() not in allowed:
            out.append(finding("LANE_DLL", "warn",
                               f"lane {lane} binds {r['dll']} (expected {sorted(allowed)})",
                               lane=lane, subject=ident))
        contract = cat.lookup(r["dll"], r["name"], r["ordinal"], bool(r["by_ordinal"]))
        if contract is None:
            near = None
            if not r["by_ordinal"]:
                for cand in cat.names_by_dll.get(r["dll"].lower(), []):
                    d = lev(cand, r["name"])
                    if cand.lower() == r["name"].lower() or d <= 2:
                        near = cand
                        break
            if near:
                out.append(finding("NEAR_MISS_NAME", "defect",
                                   f"{ident} is not an import, but {near!r} is: the registration can "
                                   "never bind and the real import stays unbound", lane=lane, subject=ident))
            else:
                out.append(finding("UNKNOWN_IMPORT", "warn",
                                   f"{ident} has no catalogue contract (not an import of the observed "
                                   "1.14b image); a different image importing it would trap",
                                   lane=lane, subject=ident))
            continue
        out += check_against_contract(r, contract, lane, ident, conv)
        anchor = ANCHORS.get((r["dll"].lower(), r["name"]))
        if anchor and not r["by_ordinal"]:
            a_conv, a_bytes = anchor
            ccv = contract.get("calling_convention")
            csb = contract.get("stack_bytes")
            if ccv != a_conv or (a_conv == "stdcall" and csb != a_bytes):
                out.append(finding("ANCHOR_CATALOGUE_CONFLICT", "defect",
                                   f"catalogue says {ccv}/{csb} bytes for {ident}; independent documentation "
                                   f"says {a_conv}/{a_bytes}", lane=lane, subject=ident))
            if conv != a_conv or (a_conv == "stdcall" and 4 * r["nargs"] != a_bytes) or \
                    (a_conv == "cdecl" and r["conv"] != 1):
                out.append(finding("ANCHOR_REG_MISMATCH", "defect",
                                   f"{ident} registered {conv}/{r['nargs']} dwords; documented "
                                   f"{a_conv}/{a_bytes} bytes", lane=lane, subject=ident))
    # duplicates (the dispatcher silently lets the last registration win)
    groups: dict[tuple[str, str], list[dict]] = {}
    for r in first:
        if r["rc"] == 0:
            groups.setdefault(reg_key(r), []).append(r)
    for key, rs in sorted(groups.items()):
        if len(rs) < 2:
            continue
        lanes = sorted({r["lane"] for r in rs})
        same_body = len({r["fn"] for r in rs}) == 1
        detail = ("identical body registered repeatedly" if same_body
                  else "DIFFERENT bodies: the last registration silently wins")
        code = "DUP_BINDING_SAME_LANE" if len(lanes) == 1 else "DUP_BINDING_CROSS_LANE"
        out.append(finding(code, "defect", f"{key[0]}!{key[1]} registered {len(rs)}x by {lanes}: {detail}",
                           lane=lanes[0], subject=f"{key[0]}!{key[1]}"))
    # Preserve order, multiplicity, ownership and function identity. Both passes
    # share a process, so function pointers are directly comparable despite ASLR.
    identity = lambda r: tuple(r[k] for k in
        ("lane", "dll", "name", "ordinal", "by_ordinal", "conv", "nargs", "late", "rc", "fn"))
    second = [identity(r) for r in regs if r["pass"] == 1]
    firstseq = [identity(r) for r in first]
    if (require_replay or any(r["pass"] == 1 for r in regs)) and second != firstseq:
        mismatch = next((i for i, pair in enumerate(zip(firstseq, second))
                         if pair[0] != pair[1]), min(len(firstseq), len(second)))
        out.append(finding("REG_UNSTABLE", "defect",
                           f"replay after d2r_shim_reset differs at record {mismatch}; "
                           f"pass counts {len(firstseq)}/{len(second)}; "
                           f"before={firstseq[mismatch:mismatch+1]} after={second[mismatch:mismatch+1]}"))
    return out


def check_against_contract(r: dict, contract: dict, lane: str, ident: str, conv: str) -> list[dict]:
    """Mirror of dispatch.c contract_pop(), plus fixed-part checks."""
    out = []
    cconv = contract.get("calling_convention")
    sb = contract.get("stack_bytes")
    if cconv not in ("stdcall", "cdecl"):
        return [finding("UNBINDABLE_UNKNOWN_CONV", "defect",
                        f"{ident} registered {conv}/{r['nargs']} but the contract convention is "
                        f"{cconv!r} (never guess)", lane=lane, subject=ident)]
    if contract.get("status") != "verified":
        out.append(finding("PARTIAL_CONTRACT", "warn",
                           f"{ident} contract is {contract.get('status')}", lane=lane, subject=ident))
    if cconv == "cdecl":
        if r["conv"] != 1:
            out.append(finding("CONV_MISMATCH", "defect",
                               f"{ident} is cdecl (caller pops) but registered stdcall/{r['nargs']}: the "
                               f"dispatcher would pop {4 * r['nargs']} bytes",
                               lane=lane, subject=ident))
        elif contract.get("argument_count") == "variable":
            fixed = contract.get("fixed_argument_count")
            if r["nargs"] != fixed:
                out.append(finding("CDECL_FIXED_ARGS", "defect",
                                   f"{ident} registered with nargs={r['nargs']}, fixed part is {fixed}",
                                   lane=lane, subject=ident))
        elif isinstance(sb, int) and 4 * r["nargs"] != sb:
            out.append(finding("NARGS_MISMATCH", "defect",
                               f"{ident} cdecl reads {r['nargs']} dwords, contract has {sb} bytes",
                               lane=lane, subject=ident))
        return out
    if not isinstance(sb, int) or sb < 0:
        out.append(finding("UNBINDABLE_NO_STACK_BYTES", "defect",
                           f"{ident} stdcall contract has no fixed stack_bytes", lane=lane, subject=ident))
    elif r["conv"] != 0:
        out.append(finding("CONV_MISMATCH", "defect",
                           f"{ident} is stdcall/{sb} bytes but registered cdecl: the callee would pop 0",
                           lane=lane, subject=ident))
    elif 4 * r["nargs"] != sb:
        out.append(finding("NARGS_MISMATCH", "defect",
                           f"{ident} contract is {sb} bytes = {sb // 4} dwords but registered "
                           f"{r['nargs']} dwords", lane=lane, subject=ident))
    return out


def analyze_lane_lines(lanes_out: list[list[str]]) -> list[dict]:
    out = []
    for pas, lane, rc, nregs, t0, t1 in lanes_out:
        if int(rc) < 0:
            out.append(finding("LANE_FAILED", "defect", f"d2r_register_{lane}() returned {rc}", lane=lane))
        if int(nregs) == 0:
            out.append(finding("LANE_EMPTY", "defect", f"d2r_register_{lane}() registered nothing", lane=lane))
        if t0 != t1:
            out.append(finding("LANE_SPAWNED_THREAD", "defect",
                               f"thread count {t0} -> {t1} across d2r_register_{lane}()", lane=lane))
    return out


def coverage_report(regs: list[dict], cat: Catalogue, core_rows: list[tuple[str, str, str]],
                    declared: set[str], defined: set[str],
                    bindable: set[tuple[str, str]] | None = None) -> dict:
    """Core-import coverage in tiers that never conflate declaration with
    registration or registration with a binding the dispatcher accepts.
    `bindable` = imports whose probe through the real dispatcher succeeded
    (None = unknown, then registration alone is reported as `registered`)."""
    registered = {reg_key(r) for r in regs if r["pass"] == 0 and r["rc"] == 0 and not r["late"]}
    bucket = {"bound": [], "registered_unbindable": [], "defined_not_registered": [],
              "declared_only": [], "no_body": [], "no_verified_contract": []}
    core_bound = core_unbindable = 0
    for dll, name, kind in core_rows:
        ordinal = re.fullmatch(r"Ordinal_(\d+)", name)
        key = (dll.lower() + ".dll", f"#{ordinal[1]}" if ordinal else name)
        row = cat.lookup(key[0], name, int(ordinal[1]) if ordinal else 0, bool(ordinal))
        entry = f"{dll}!{name} [{kind}]"
        if row is None or row.get("status") != "verified" or row.get("calling_convention") == "unknown":
            bucket["no_verified_contract"].append(entry)
        if key in registered:
            if bindable is None or key in bindable:
                bucket["bound"].append(entry)
                core_bound += kind == "core"
            else:
                bucket["registered_unbindable"].append(entry)
                core_unbindable += kind == "core"
        elif name in defined:
            bucket["defined_not_registered"].append(entry)
        elif name in declared:
            bucket["declared_only"].append(entry)
        else:
            bucket["no_body"].append(entry)
    return {"core_total": sum(1 for r in core_rows if r[2] == "core"), "core_bound": core_bound,
            "core_registered_unbindable": core_unbindable,
            "all_registered_total": len(registered), **{k: sorted(v) for k, v in bucket.items()}}


def read_core_rows(path: Path = REQUIRED_IMPORTS) -> list[tuple[str, str, str]]:
    rows = []
    if not path.exists():
        return rows
    for line in path.read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        parts = line.split("\t")
        if len(parts) >= 3 and "!" in parts[0]:
            dll, name = parts[0].split("!", 1)
            rows.append((dll, name, parts[2]))
    return rows


def scan_bodies(cat: Catalogue) -> tuple[set[str], set[str]]:
    """Names with a d2r_<Name> declaration in headers / definition in sources.
    Evidence of work, NOT of registration."""
    names = {n for (_, n) in cat.by_name}
    declared, defined = set(), set()
    for h in sorted((ROOT / "runtime/include/d2r").glob("*.h")):
        for m in re.finditer(r"\bd2r_([A-Za-z_]\w*)\s*\(", strip_comments(h.read_text(errors="replace"))):
            if m[1] in names:
                declared.add(m[1])
    for c in sorted((ROOT / "runtime/src").glob("*.c")):
        if c.name.endswith("_test.c"):
            continue
        text = strip_comments(c.read_text(errors="replace"))
        for m in re.finditer(r"(?m)^[A-Za-z_][\w \t\*]*?\bd2r_([A-Za-z_]\w*)\s*\([^;{]*\)\s*\{", text):
            if m[1] in names:
                defined.add(m[1])
    return declared, defined


# ---------------------------------------------------------------------------
# harness build and run
# ---------------------------------------------------------------------------

def find_cc() -> str | None:
    for cand in (os.environ.get("CC"), "cc", "gcc", "clang"):
        if cand and shlex.split(cand) and shutil.which(shlex.split(cand)[0]):
            return cand
    return None


CORE_SOURCES = ["dispatch.c", "cpu.c", "address_space.c", "pe_image.c", "winshim.c"]


def gen_probes(n: int = 2048) -> str:
    rows = ['#include "d2r/dispatch.h"',
            "extern uint32_t acc_probe_hit(unsigned idx, d2r_cpu *c, const uint32_t *a);"]
    rows += [f"static uint32_t pr{i}(d2r_cpu *c, const uint32_t *a) {{ return acc_probe_hit({i}u, c, a); }}"
             for i in range(n)]
    rows.append("const d2r_shim_fn g_acc_probes[] = {" + ",".join(f"pr{i}" for i in range(n)) + "};")
    rows.append(f"const unsigned g_acc_probe_count = {n}u;")
    return "\n".join(rows) + "\n"


# What each lane says it registers: (header, getter that must exist in the lane
# source, C body). Declarations only — the audit compares them with what the
# lane ACTUALLY registered. A body that no longer compiles (API drift) yields an
# INVENTORY_UNCHECKED warning, never a silent pass.
def _tab(getter: str, count_t: str, dll: str, name: str = "t[i].name", nargs: str = "t[i].nargs",
         ordinal: str = "0") -> str:
    return (f"{count_t} n = 0; const __auto_type t = {getter}(&n); "
            f"for ({count_t} i = 0; i < n; i++) ACC_DECL({dll}, {name}, {nargs}, {ordinal});")


INVENTORY: dict[str, tuple[str, str, str]] = {
    "kernel32_memory": ("d2r/kernel32_memory_adapters.h", "d2r_kernel32_memory_table",
                        _tab("d2r_kernel32_memory_table", "uint32_t", "t[i].dll")),
    "kernel32_process": ("d2r/kernel32_process_adapters.h", "d2r_kernel32_process_entries",
                         _tab("d2r_kernel32_process_entries", "uint32_t", "t[i].dll")),
    "kernel32_files": ("d2r/kernel32_files_adapters.h", "d2r_kernel32_files_bindings",
                       _tab("d2r_kernel32_files_bindings", "uint32_t", '"KERNEL32.dll"')),
    "kernel32_sync": ("d2r/kernel32_sync_adapters.h", "d2r_kernel32_sync_table",
                      _tab("d2r_kernel32_sync_table", "uint32_t", '"KERNEL32.dll"')),
    "kernel32_text": ("d2r/kernel32_text_adapters.h", "d2r_kernel32_text_describe",
                      'for (uint32_t i = 0, n = d2r_kernel32_text_count(); i < n; i++) { const char *nm = ""; '
                      'uint32_t na = 0; d2r_conv cv; if (d2r_kernel32_text_describe(i, &nm, &na, &cv) == 0) '
                      'ACC_DECL("KERNEL32.dll", nm, na, 0); }'),
    "kernel32_boot": ("d2r/kernel32_boot_adapters.h", "d2r_kernel32_boot_entries",
                      _tab("d2r_kernel32_boot_entries", "uint32_t", "t[i].dll")),
    "advapi": ("d2r/advapi_adapters.h", "d2r_advapi_entries",
               _tab("d2r_advapi_entries", "size_t", '"ADVAPI32.dll"', nargs="t[i].stack_bytes / 4u")),
    "user32": ("d2r/user32_adapters.h", "d2r_user32_adapter_table",
               _tab("d2r_user32_adapter_table", "uint32_t", '"USER32.dll"')),
    "gdi32": ("d2r/gdi32_adapters.h", "d2r_gdi32_adapter_at",
              'for (uint32_t i = 0, n = d2r_gdi32_adapter_count(); i < n; i++) { const __auto_type e = '
              'd2r_gdi32_adapter_at(i); ACC_DECL(e->dll, e->name, e->nargs, 0); }'),
    "misc": ("d2r/misc_adapters.h", "d2r_misc_inventory",
             _tab("d2r_misc_inventory", "size_t", "t[i].dll")),
    "audio_stubs": ("d2r/audio_stub_adapters.h", "d2r_audio_stub_info_at",
                    'for (uint32_t i = 0, n = d2r_audio_stub_count(); i < n; i++) { const __auto_type e = '
                    'd2r_audio_stub_info_at(i); ACC_DECL(e->dll, e->name, e->stack_bytes / 4u, 0); }'),
    "socket_stubs": ("d2r/socket_stub_adapters.h", "d2r_socket_stub_table",
                     _tab("d2r_socket_stub_table", "uint32_t", '"WS2_32.dll"', name='""',
                          ordinal="t[i].ordinal")),
}


def gen_inventory(present: dict[str, dict]) -> tuple[str, list[str]]:
    lanes = []
    for lane, info in sorted(present.items()):
        spec = INVENTORY.get(lane)
        if spec and re.search(r"\b%s\s*\(" % spec[1], strip_comments(info["file"].read_text(errors="replace"))):
            lanes.append(lane)
    rows = ["#include <stdio.h>", "#include <stdint.h>", "#include <stddef.h>"]
    rows += [f'#include "{INVENTORY[l][0]}"' for l in lanes]
    rows.append('#define ACC_DECL(d, n, a, o) do { printf("DECL\\t%s\\t%s\\t%s\\t%u\\t%u\\n", LANE_NAME, (d), (n), '
                '(unsigned)(a), (unsigned)(o)); ++count; } while (0)')
    for lane in lanes:
        rows.append(f'#define LANE_NAME "{lane}"')
        rows.append(f"static size_t inv_{lane}(void) {{ size_t count = 0; {INVENTORY[lane][2]} return count; }}")
        rows.append("#undef LANE_NAME")
    rows.append("void acc_inventory(void) { "
                + " ".join(f"size_t count_{l} = inv_{l}();" for l in lanes)
                + " ".join(f'printf("INVENTORY_LANE\\t{l}\\t%zu\\n", count_{l});' for l in lanes) + " }")
    return "\n".join(rows) + "\n", lanes


def gen_lanes(present: dict[str, dict]) -> str:
    rows = ["#include <stdint.h>"]
    run_rows = []
    for lane, info in sorted(present.items()):
        void = info["ret"] == "void"
        rows.append(f"extern {'void' if void else 'int'} d2r_register_{lane}(void);")
        body = (f"d2r_register_{lane}(); return 0;" if void
                else f"return (int)d2r_register_{lane}();")
        rows.append(f"static int run_{lane}(void) {{ {body} }}")
        run_rows.append(f'{{"{lane}", run_{lane}}},')
    rows.append("#define ACC_LANE_ROWS " + " ".join(run_rows))
    return "\n".join(rows) + "\n"


class Harness:
    def __init__(self, workdir: Path, cat: Catalogue, cc: str, runtime_sources: list[Path],
                 adapter_sources: list[Path], present: dict[str, dict], inventory: bool = False):
        self.dir = confined(workdir)
        self.inventory = inventory
        self.inventory_lanes: list[str] = []
        self.cat, self.cc = cat, cc
        self.cflags = shlex.split(os.environ.get("D2R_ADAPTER_ACCEPTANCE_CFLAGS", ""))
        self.runtime_sources, self.adapter_sources, self.present = runtime_sources, adapter_sources, present
        self.exe = self.dir / "harness"
        self.build_log = ""

    def build(self) -> bool:
        shutil.rmtree(self.dir, ignore_errors=True)
        self.dir.mkdir(parents=True)
        (self.dir / "lanes.h").write_text(gen_lanes(self.present))
        (self.dir / "probes.c").write_text(gen_probes())
        (self.dir / "contracts.tsv").write_text(self.cat.contracts_tsv())
        (self.dir / "isolation.exe").write_bytes(build_pe([("MOCK.dll", "EnumThing")]))
        sources = [HARNESS_C, self.dir / "probes.c", *self.runtime_sources, *self.adapter_sources]
        if self.inventory:
            text, self.inventory_lanes = gen_inventory(self.present)
            if self.inventory_lanes:
                (self.dir / "inventory.c").write_text(text)
                sources.append(self.dir / "inventory.c")
        seen, uniq = set(), []
        for s in sources:
            if s.resolve() not in seen:
                seen.add(s.resolve())
                uniq.append(s)
        cmd = shlex.split(self.cc) + ["-std=c11", "-O0", "-g", "-Wall", "-Wextra", *self.cflags,
                                 "-I", str(ROOT / "runtime/include"),
                                 "-I", str(self.dir), "-I", str(FIXTURES / "common"), "-Wl,--wrap=d2r_register_shim",
                                 "-Wl,--wrap=d2r_register_shim_ordinal", "-Wl,--wrap=d2r_register_shim_ex",
                                 "-Wl,--wrap=d2r_register_shim_ordinal_ex", "-o", str(self.exe),
                                 *map(str, uniq), "-pthread", "-lm"]
        if any(s.name == "mpq.c" for s in uniq):
            cmd += ["-lz", "-lbz2"]
        p = subprocess.run(cmd, capture_output=True, text=True, cwd=ROOT)
        self.build_log = p.stderr + p.stdout
        return p.returncode == 0

    def run(self, mode: str, timeout: int = 180, env: dict[str, str] | None = None
            ) -> tuple[int, list[list[str]], str]:
        try:
            p = subprocess.run([str(self.exe), mode, str(self.dir)], capture_output=True, text=True,
                               timeout=timeout, cwd=ROOT, env={**os.environ, **(env or {})})
        except subprocess.TimeoutExpired as exc:
            return -999, [], f"timeout after {timeout}s: {exc.stderr or ''}"
        rows = [line.split("\t") for line in p.stdout.splitlines() if "\t" in line]
        return p.returncode, rows, p.stderr


def parse_regs(rows: list[list[str]]) -> list[dict]:
    regs = []
    for r in rows:
        if r[0] != "REG" or len(r) < 12:
            continue
        regs.append({"pass": int(r[1]), "lane": r[2], "dll": r[3], "name": r[4], "ordinal": int(r[5]),
                     "by_ordinal": bool(int(r[6])), "conv": int(r[7]), "nargs": int(r[8]),
                     "late": int(r[9]), "rc": int(r[10]), "fn": r[11]})
    return regs


def compile_warnings(log: str, adapter_sources: list[Path]) -> list[dict]:
    names = {s.name for s in adapter_sources}
    out = []
    for line in log.splitlines():
        m = re.match(r"(?P<f>[^:\s]+):(?P<l>\d+):\d+: warning: (?P<m>.*)", line)
        if m and Path(m["f"]).name in names:
            out.append(finding("COMPILE_WARNING", "defect", f"{Path(m['f']).name}:{m['l']}: {m['m']}",
                               subject=Path(m["f"]).name))
    return out


def prepare_probe_inputs(cat: Catalogue, regs: list[dict]) -> tuple[list[tuple[str, str | int]], set[tuple[str, str]]]:
    """Imports worth driving through the dispatcher: registered, on time and
    present in the catalogue (others are static findings; they can never bind)."""
    imports, named = [], set()
    for r in regs:
        if r["pass"] == 0 and r["rc"] == 0 and not r["late"] and r["dll"] and len(r["dll"]) < 24 \
                and len(r["name"]) < 64 \
                and cat.lookup(r["dll"], r["name"], r["ordinal"], r["by_ordinal"]) is not None:
            imp = (r["dll"], r["ordinal"] if r["by_ordinal"] else r["name"])
            if imp not in imports:
                imports.append(imp)
            if not r["by_ordinal"]:
                named.add((r["dll"].lower(), r["name"]))
    return imports, named


def lane_of(regs: list[dict], dll: str, ident: str) -> str:
    for r in reversed(regs):
        if r["pass"] == 0 and reg_key(r) == (dll.lower(), ident):
            return r["lane"]
    return ""


def analyze_inventory(decls: list[list[str]], regs: list[dict], lanes: list[str]) -> list[dict]:
    """decls: DECL rows [lane, dll, name, nargs, ordinal] each lane DECLARES it
    registers; regs: what the wrapped d2r_register_shim saw (pass 0)."""
    out = []
    for lane in lanes:
        declared = {}
        for d_lane, dll, name, nargs, ordinal in decls:
            if d_lane != lane:
                continue
            key = (dll.lower(), f"#{ordinal}" if not name else name)
            declared[key] = int(nargs)
        actual = {reg_key(r): r["nargs"] for r in regs if r["pass"] == 0 and r["lane"] == lane and r["rc"] == 0}
        for key in sorted(set(declared) - set(actual)):
            out.append(finding("DECLARED_NOT_REGISTERED", "defect",
                               f"{lane} declares {key[0]}!{key[1]} but d2r_register_{lane}() never registered it "
                               "(declaration is not coverage)", lane=lane, subject=f"{key[0]}!{key[1]}"))
        for key in sorted(set(actual) - set(declared)):
            out.append(finding("REGISTERED_NOT_DECLARED", "warn",
                               f"{lane} registers {key[0]}!{key[1]} but its own inventory omits it",
                               lane=lane, subject=f"{key[0]}!{key[1]}"))
        for key in sorted(set(actual) & set(declared)):
            if actual[key] != declared[key]:
                out.append(finding("DECLARED_NARGS_DIFFER", "defect",
                                   f"{lane}: {key[0]}!{key[1]} inventory says {declared[key]} dwords, "
                                   f"registered {actual[key]}", lane=lane, subject=f"{key[0]}!{key[1]}"))
        if not declared:
            out.append(finding("INVENTORY_EMPTY", "warn", f"{lane}'s inventory is empty", lane=lane))
    return out


def protocol_findings(mode: str, rows: list[list[str]], lanes=(), *,
                      imports=(), case_ids=()) -> list[dict]:
    """Validate completed, typed evidence before any row can count as success.

    Expectations come from the driven lane list, captured registrations and
    generated PE/cases, never from a header as proof of execution.
    """
    def reject(message):
        return [finding("HARNESS_PROTOCOL", "defect", f"{mode}: {message}")]

    version = "2" if mode == "inventory" else "1"
    if not rows or rows[-1] != ["DONE", mode, version]:
        return reject(f"missing final DONE/version {version}; harness may have exited early")
    widths = {"LANE": 7, "REG": 12, "PROBE": 5, "CONCURRENT": 6,
              "CASE": 4, "DECL": 6, "INVENTORY_LANE": 3, "ISOLATION": 7}
    stages = {"record": ["LANE", "REG"],
              "probe": ["LANE", "PROBE", "CONCURRENT", "REG"],
              "outcases": ["LANE", "CASE", "REG"],
              "inventory": ["DECL", "INVENTORY_LANE"], "isolation": ["ISOLATION"]}[mode]
    integer_fields = {"LANE": (1, 3, 4, 5, 6), "REG": (1, 5, 6, 7, 8, 9, 10),
                      "CONCURRENT": (2, 3, 4), "DECL": (4, 5), "INVENTORY_LANE": (2,),
                      "ISOLATION": (2, 3, 4, 5)}
    phase = -1
    try:
        for row in rows[:-1]:
            tag = row[0]
            if tag not in stages or len(row) != widths[tag]:
                return reject(f"unexpected/truncated row {row!r}")
            if stages.index(tag) < phase:
                return reject(f"out-of-order {tag} row")
            phase = stages.index(tag)
            for i in integer_fields.get(tag, ()):
                int(row[i])
            if tag == "REG" and (row[6] not in ("0", "1") or row[9] not in ("0", "1")
                                 or not re.fullmatch(r"(?:0x[0-9a-fA-F]+|\(nil\))", row[11])):
                return reject(f"invalid registration identity/flags {row!r}")
            status_at = {"PROBE": 1, "CONCURRENT": 1, "CASE": 2, "ISOLATION": 1}.get(tag)
            if status_at is not None:
                allowed = {"PROBE": {"OK", "FAIL", "TRAP", "NOREG"},
                           "CASE": {"OK", "FAIL", "NOTHUNK"}}.get(tag, {"OK", "FAIL"})
                if row[status_at] not in allowed:
                    return reject(f"invalid {tag} status {row[status_at]!r}")
        if mode == "inventory":
            completions = [r for r in rows if r[0] == "INVENTORY_LANE"]
            if [r[1] for r in completions] != sorted(lanes):
                return reject(f"expected inventory lane sequence {sorted(lanes)}; got {completions}")
            decls = [r for r in rows if r[0] == "DECL"]
            counts = {lane: 0 for lane in lanes}
            seen = set()
            owners = []
            for _, lane, dll, name, nargs, ordinal in decls:
                if lane not in counts:
                    return reject(f"unexpected inventory owner {lane!r}")
                if int(nargs) < 0 or not 0 <= int(ordinal) <= 65535:
                    return reject("invalid inventory arity/ordinal")
                key = (lane, dll.lower(), name if name else f"#{int(ordinal)}")
                if key in seen:
                    return reject(f"duplicate inventory identity {key}")
                seen.add(key)
                counts[lane] += 1
                owners.append(lane)
            if owners != sorted(owners):
                return reject("inventory rows are out of lane order")
            for _, lane, count in completions:
                if int(count) < 0 or int(count) != counts[lane]:
                    return reject(f"inventory {lane}: completed count {count} disagrees with {counts[lane]} DECL rows")
        if mode in ("record", "probe", "outcases"):
            regs = parse_regs(rows)
            lrows = [r for r in rows if r[0] == "LANE"]
            expected = [(pas, lane) for pas in (range(2) if mode == "record" else range(1))
                        for lane in sorted(lanes)]
            if [(int(r[1]), r[2]) for r in lrows] != expected:
                return reject(f"expected completed lane/pass sequence {expected}; got {lrows}")
            reg_sequence = []
            for row in lrows:
                count = int(row[4])
                if count < 0:
                    return reject("negative registration count")
                reg_sequence.extend([(int(row[1]), row[2])] * count)
            setup = [r for r in regs if not r["late"]]
            # A late registration is a separate defect, but is still counted in
            # a lane's registration total when made during that lane call.
            during = [r for r in regs if r["lane"]]
            if [(r["pass"], r["lane"]) for r in during] != reg_sequence:
                return reject("REG rows do not reconcile with completed LANE counts/order")
            if any(r["lane"] not in lanes for r in setup):
                return reject("registration belongs to an unexpected lane")
            for r in regs:
                if r["pass"] not in (range(2) if mode == "record" else range(1)):
                    return reject("invalid registration pass")
        if mode == "probe":
            probes = [r for r in rows if r[0] == "PROBE"]
            wanted = sorted((dll.lower(), f"#{name}" if isinstance(name, int) else name)
                            for dll, name in imports)
            actual = sorted((r[2].lower(), r[3]) for r in probes)
            if actual != wanted:
                return reject(f"expected one PROBE per import {wanted}; got {actual}")
            concurrent = [r for r in rows if r[0] == "CONCURRENT"]
            if len(concurrent) != 1:
                return reject("expected exactly one CONCURRENT result")
            c = concurrent[0]
            if c[1] == "OK" and (int(c[2]) != 4 or int(c[3]) != 100 * sum(r[1] == "OK" for r in probes)
                                 or int(c[4]) != 0):
                return reject("CONCURRENT success counts disagree with successful probes (4 threads x 25)")
        if mode == "outcases":
            actual = [r[1] for r in rows if r[0] == "CASE"]
            if actual != list(case_ids):
                return reject(f"expected CASE sequence {list(case_ids)}; got {actual}")
        if mode == "isolation":
            iso = [r for r in rows if r[0] == "ISOLATION"]
            if len(iso) != 1:
                return reject("expected exactly one ISOLATION result")
            r = iso[0]
            if r[1] == "OK" and [int(v) for v in r[2:6]] != [4, 10000, 10000, 0]:
                return reject("ISOLATION success lacks 4-thread/10000-call evidence")
    except (ValueError, IndexError) as exc:
        return reject(f"malformed numeric/record field: {exc}")
    return []


def audit_harness(h: Harness, report: dict) -> list[dict]:
    """Run record/probe/outcases against the built harness; return findings."""
    out: list[dict] = []
    rc, rows, err = h.run("record")
    if rc != 0:
        return [finding("HARNESS_CRASH", "defect", f"record mode rc={rc}: {err[-400:]}")]
    invalid = protocol_findings("record", rows, h.present)
    if invalid:
        return invalid
    regs = parse_regs(rows)
    out += analyze_lane_lines([r[1:] for r in rows if r[0] == "LANE"])
    out += analyze_registrations(regs, h.cat, require_replay=True)
    report["registrations"] = [r for r in regs if r["pass"] == 0]
    if h.inventory_lanes:
        irc, irows, ierr = h.run("inventory")
        if irc != 0:
            out.append(finding("HARNESS_CRASH", "defect", f"inventory mode rc={irc}: {ierr[-300:]}"))
        elif protocol_findings("inventory", irows, h.inventory_lanes):
            out += protocol_findings("inventory", irows, h.inventory_lanes)
        else:
            decls = [r[1:] for r in irows if r[0] == "DECL"]
            report["inventory"] = {"lanes": h.inventory_lanes, "declared": len(decls)}
            out += analyze_inventory(decls, regs, h.inventory_lanes)
    imports, _ = prepare_probe_inputs(h.cat, regs)
    if not imports:
        return out
    (h.dir / "synthetic.exe").write_bytes(build_pe(imports))
    rc, rows, err = h.run("probe")
    if rc != 0:
        out.append(finding("HARNESS_CRASH", "defect", f"probe mode rc={rc}: {err[-400:]}"))
    elif protocol_findings("probe", rows, h.present, imports=imports):
        out += protocol_findings("probe", rows, h.present, imports=imports)
    else:
        out += analyze_lane_lines([r[1:] for r in rows if r[0] == "LANE"])
        report["probe"] = [r[1:] for r in rows if r[0] == "PROBE"]
        for r in rows:
            if r[0] == "PROBE" and r[1] in ("TRAP", "FAIL", "NOREG"):
                code = "PROBE_TRAP" if r[1] == "TRAP" else "PROBE_MISMATCH"
                out.append(finding(code, "defect", f"{r[2]}!{r[3]}: {r[4] or r[1]}",
                                   lane=lane_of(regs, r[2], r[3]), subject=f"{r[2]}!{r[3]}"))
            if r[0] == "CONCURRENT" and r[1] != "OK":
                out.append(finding("CONCURRENT_FAIL", "defect", f"{r[4]} failing call(s): {r[5]}"))
    # Layout cases run once PER LANE with only that lane registered, so a
    # duplicate binding cannot hide a defective body behind the winning one.
    ran: set[str] = set()
    report["out_cases"] = []
    late: set[tuple[str, str]] = set()
    for lane in sorted({r["lane"] for r in regs if r["pass"] == 0}):
        lane_regs = [r for r in regs if r["lane"] == lane]
        lane_imports, lane_named = prepare_probe_inputs(h.cat, lane_regs)
        text, _ = render_cases(OUT_CASES, lane_named)
        if "CASE\t" not in text:
            continue
        (h.dir / "synthetic.exe").write_bytes(build_pe(lane_imports))
        (h.dir / "out_cases.txt").write_text(text)
        rc, rows, err = h.run("outcases", env={"ACC_ONLY_LANE": lane})
        if rc != 0:
            out.append(finding("HARNESS_CRASH", "defect", f"outcases mode ({lane}) rc={rc}: {err[-400:]}",
                               lane=lane))
            continue
        invalid = protocol_findings("outcases", rows, [lane],
                                    case_ids=[line.split("\t")[1] for line in text.splitlines()
                                              if line.startswith("CASE\t")])
        if invalid:
            out += invalid
            continue
        out += analyze_lane_lines([r[1:] for r in rows if r[0] == "LANE"])
        for r in rows:
            if r[0] != "CASE":
                continue
            ran.add(r[1])
            report["out_cases"].append([lane, *r[1:]])
            if r[2] != "OK":
                out.append(finding("OUT_LAYOUT", "defect", f"case {r[1]}: {r[3] or r[2]}",
                                   lane=lane, subject=r[1]))
        late |= {(r["dll"].lower(), reg_ident(r)) for r in parse_regs(rows) if r["late"]}
    report["out_cases_pending"] = [c["id"] for c in OUT_CASES if c["id"] not in ran]
    for dll, ident in sorted(late):
        out.append(finding("REG_LATE", "defect",
                           f"{dll}!{ident} was registered from a shim body while guest code ran",
                           subject=f"{dll}!{ident}"))
    return out


def run_isolation(h: Harness, report: dict) -> list[dict]:
    rc, rows, err = h.run("isolation")
    if rc != 0:
        return [finding("HARNESS_CRASH", "defect", f"isolation mode rc={rc}: {err[-400:]}")]
    invalid = protocol_findings("isolation", rows)
    if invalid:
        return invalid
    for r in rows:
        if r[0] == "ISOLATION":
            report["isolation"] = r[1:]
            if r[1] != "OK":
                return [finding("ISOLATION_FAIL", "defect", f"{r[5]} error(s): {r[6]}")]
            return []
    return [finding("HARNESS_CRASH", "defect", "isolation mode printed no result")]


# ---------------------------------------------------------------------------
# orchestration
# ---------------------------------------------------------------------------

def default_runtime_sources() -> list[Path]:
    return sorted(p for p in (ROOT / "runtime/src").glob("*.c") if not p.name.endswith("_test.c"))


def audit(source_roots: list[Path], outdir: Path, *, runtime_sources: list[Path] | None = None,
          catalogue: Catalogue | None = None, with_coverage: bool = True) -> dict:
    cat = catalogue or Catalogue.load()
    present = discover(source_roots)
    report: dict[str, Any] = {"lanes": {}, "findings": [], "scope": SCOPE}
    findings: list[dict] = []
    adapter_sources: list[Path] = []
    runnable: dict[str, dict] = {}
    for lane in LANES:
        info = present.get(lane)
        if not info:
            report["lanes"][lane] = {"status": "PENDING", "reason": f"d2r_register_{lane}() is not defined"}
            findings.append(finding("LANE_PENDING", "pending", f"d2r_register_{lane}() is not defined anywhere "
                                    "under the audited roots", lane=lane))
        elif info["static"] or info["params"] not in ("void", ""):
            report["lanes"][lane] = {"status": "FAIL", "file": str(info["file"])}
            findings.append(finding("LANE_SIGNATURE", "defect",
                                    f"{info['file'].name}:{info['line']}: `{info['ret']} d2r_register_{lane}"
                                    f"({info['params']})` cannot be driven", lane=lane))
        else:
            runnable[lane] = info
            report["lanes"][lane] = {"status": "CHECKING", "file": str(info["file"])}
            if info["file"] not in adapter_sources:
                adapter_sources.append(info["file"])
    cc = find_cc()
    runtime_sources = runtime_sources if runtime_sources is not None else default_runtime_sources()
    if cc is None:
        findings.append(finding("BUILD_FAILED", "defect", "no C compiler found; nothing was executed"))
    else:
        rt = [s for s in runtime_sources if s not in adapter_sources]
        h = Harness(outdir, cat, cc, rt, adapter_sources, runnable, inventory=True)
        report["compiler"] = shlex.split(cc)
        report["extra_cflags"] = h.cflags
        built = h.build()
        if not built and h.inventory_lanes:
            first_log = h.build_log
            h = Harness(outdir, cat, cc, rt, adapter_sources, runnable, inventory=False)
            if h.build():
                built = True
                findings.append(finding("INVENTORY_UNCHECKED", "warn",
                                        "declared inventories could not be compiled (API drift?): "
                                        + first_log[-400:]))
        if not built:
            findings.append(finding("BUILD_FAILED", "defect", h.build_log[-1500:]))
            report["build_log"] = h.build_log
        else:
            findings += compile_warnings(h.build_log, adapter_sources)
            findings += lint_sources(adapter_sources)
            if runnable:
                findings += audit_harness(h, report)
            findings += run_isolation(h, report)
        if with_coverage:
            declared, defined = scan_bodies(cat)
            ok = {(p[1].lower(), p[2]) for p in report.get("probe", []) if p[0] == "OK"}
            report["coverage"] = coverage_report(report.get("registrations", []), cat, read_core_rows(),
                                                 declared, defined, ok if "probe" in report else None)
    for lane in runnable:
        mine = [f for f in findings if f["lane"] in (lane, "")]
        report["lanes"][lane]["status"] = "FAIL" if any(f["severity"] == "defect" for f in mine) else "PASS"
    report["findings"] = findings
    report["summary"] = summarize(report)
    out = confined(outdir)
    out.mkdir(parents=True, exist_ok=True)
    (out / "report.json").write_text(json.dumps(report, indent=1, sort_keys=True, default=str))
    return report


SCOPE = ("PASS means only: the lane's actual registrations satisfied the checks in "
         "docs/reversing/ADAPTER_ACCEPTANCE.md against the synthetic PE and the real dispatcher. It is not "
         "behavioral completeness, not CRT->menu, and not original-game full boot (external criterion).")


def summarize(report: dict) -> dict:
    lanes = report["lanes"]
    count = lambda s: sum(1 for v in lanes.values() if v["status"] == s)  # noqa: E731
    sev = {}
    for f in report["findings"]:
        sev[f["severity"]] = sev.get(f["severity"], 0) + 1
    return {"lanes_pass": count("PASS"), "lanes_fail": count("FAIL"), "lanes_pending": count("PENDING"),
            "findings": sev}


def print_report(report: dict) -> None:
    for lane, v in report["lanes"].items():
        print(f"  {v['status']:<8} {lane}" + (f"  ({v['reason']})" if v.get("reason") else ""))
    shown: dict[tuple[str, str, str], int] = {}
    for f in report["findings"]:
        if f["severity"] not in ("defect", "warn"):
            continue
        key = (f["severity"], f["code"], f["lane"])
        shown[key] = shown.get(key, 0) + 1
        if shown[key] <= 3:
            print(f"  {f['severity'].upper():<6} {f['code']}: {f['message'][:230]}  [{f['lane'] or 'global'}]")
    for (sev, code, lane), n in sorted(shown.items()):
        if n > 3:
            print(f"  ... {n - 3} more {sev} {code} [{lane or 'global'}] (see report.json)")
    cov = report.get("coverage")
    if cov:
        print(f"  coverage (static boot slice, NOT game boot): core imports bound through the dispatcher "
              f"{cov['core_bound']}/{cov['core_total']} (+{cov['core_registered_unbindable']} registered but "
              f"unbindable); declared-only {len(cov['declared_only'])}, defined-not-registered "
              f"{len(cov['defined_not_registered'])}, no body {len(cov['no_body'])}, "
              f"no verified contract {len(cov['no_verified_contract'])}")
    iso = report.get("isolation")
    if iso:
        print(f"  isolation: {iso[0]} ({iso[1]} threads, {iso[2]} shim calls)")
    print(f"  summary: {report['summary']}")
    print(f"  scope: {SCOPE}")


# ---------------------------------------------------------------------------
# self-tests
# ---------------------------------------------------------------------------

CAT = Catalogue.load()


def _catalogue_with_unknown_dsound1() -> Catalogue:
    """Copy of the live catalogue with DSOUND #1 set to unknown/None.

    The live catalogue has 0 unknown rows after a29ae850 upgraded DSOUND #1
    to stdcall/12; unknown-convention tests use this synthetic catalogue
    while keeping all real-catalogue anchor and contract tests intact.
    """
    doc = json.loads(CATALOGUE.read_text())
    for r in doc["contracts"]:
        if r["dll"].lower() == "dsound.dll" and r.get("ordinal") == 1:
            r.update(calling_convention="unknown", stack_bytes=None, status="unknown")
            break
    return Catalogue(doc)


def R(lane, dll, name, nargs, conv=0, *, pas=0, late=0, rc=0, fn="0x1", ordinal=0, by_ordinal=False):
    return {"pass": pas, "lane": lane, "dll": dll, "name": name, "ordinal": ordinal,
            "by_ordinal": by_ordinal, "conv": conv, "nargs": nargs, "late": late, "rc": rc, "fn": fn}


def codes(findings):
    return sorted({f["code"] for f in findings if f["severity"] in ("defect",)})


class CatalogueAnchors(unittest.TestCase):
    def test_independent_anchors_agree_with_catalogue(self):
        checked = 0
        for (dll, name), (conv, nbytes) in sorted(ANCHORS.items()):
            row = CAT.by_name.get((dll, name))
            if row is None:
                continue
            checked += 1
            self.assertEqual(row["calling_convention"], conv, f"{dll}!{name}")
            if conv == "stdcall":
                self.assertEqual(row["stack_bytes"], nbytes, f"{dll}!{name}")
        self.assertGreater(checked, 40, "anchors should overlap the real catalogue meaningfully")

    def test_known_special_shapes(self):
        pt = CAT.by_name[("user32.dll", "PtInRect")]
        self.assertEqual((pt["stack_bytes"], pt["argument_count"]), (12, 2))
        ws = CAT.by_name[("user32.dll", "wsprintfA")]
        self.assertEqual((ws["calling_convention"], ws["argument_count"], ws["fixed_argument_count"]),
                         ("cdecl", "variable", 2))
        self.assertIsNone(ws["stack_bytes"])
        self.assertEqual(CAT.by_name[("user32.dll", "wvsprintfA")]["stack_bytes"], 12)
        self.assertEqual(CAT.by_name[("kernel32.dll", "CreateFileA")]["stack_bytes"], 28)


class AnalyzerTests(unittest.TestCase):
    def test_artifacts_cannot_replace_shared_build_root(self):
        with self.assertRaises(SystemExit):
            confined(ROOT / "build")
        with self.assertRaises(SystemExit):
            confined(ROOT / "runtime")
        self.assertEqual(confined(ROOT / "build" / "adapter-audit"),
                         (ROOT / "build" / "adapter-audit").resolve())

    def test_clean_registrations_have_no_defects(self):
        regs = [R("user32", "USER32.dll", "PtInRect", 3), R("user32", "USER32.dll", "wsprintfA", 2, 1),
                R("user32", "USER32.dll", "wvsprintfA", 3), R("kernel32_files", "KERNEL32.dll", "CreateFileA", 7),
                R("kernel32_files", "KERNEL32.dll", "ReadFile", 5), R("kernel32_memory", "KERNEL32.dll", "GetProcessHeap", 0)]
        regs += [dict(r, **{"pass": 1}) for r in regs]
        self.assertEqual(codes(analyze_registrations(regs, CAT)), [])

    def test_ptinrect_with_two_dwords_is_a_defect(self):
        f = analyze_registrations([R("user32", "USER32.dll", "PtInRect", 2)], CAT)
        self.assertIn("NARGS_MISMATCH", codes(f))
        self.assertIn("ANCHOR_REG_MISMATCH", codes(f))

    def test_wsprintf_registered_stdcall_is_a_defect(self):
        f = analyze_registrations([R("user32", "USER32.dll", "wsprintfA", 2, 0)], CAT)
        self.assertIn("CONV_MISMATCH", codes(f))

    def test_wsprintf_must_register_the_fixed_part_only(self):
        f = analyze_registrations([R("user32", "USER32.dll", "wsprintfA", 5, 1)], CAT)
        self.assertIn("CDECL_FIXED_ARGS", codes(f))

    def test_stdcall_registered_cdecl(self):
        f = analyze_registrations([R("kernel32_files", "KERNEL32.dll", "ReadFile", 5, 1)], CAT)
        self.assertIn("CONV_MISMATCH", codes(f))

    def test_duplicates_same_and_cross_lane(self):
        same = analyze_registrations([R("misc", "KERNEL32.dll", "Sleep", 1), R("misc", "kernel32.DLL", "Sleep", 1, fn="0x2")], CAT)
        self.assertIn("DUP_BINDING_SAME_LANE", codes(same))
        cross = analyze_registrations([R("kernel32_process", "KERNEL32.dll", "Sleep", 1), R("misc", "KERNEL32.dll", "Sleep", 1, fn="0x2")], CAT)
        self.assertIn("DUP_BINDING_CROSS_LANE", codes(cross))
        self.assertIn("DIFFERENT bodies", [f for f in cross if f["code"] == "DUP_BINDING_CROSS_LANE"][0]["message"])

    def test_unknown_convention_registration_is_a_defect_not_a_guess(self):
        # Construct a synthetic unknown/None row (live catalogue has 0 unknown
        # rows after a29ae850 upgraded DSOUND #1 to stdcall/12).
        unknown_cat = _catalogue_with_unknown_dsound1()
        row = unknown_cat.by_ord[("dsound.dll", 1)]
        self.assertEqual((row["calling_convention"], row["stack_bytes"]), ("unknown", None))
        f = analyze_registrations([R("audio_stubs", "DSOUND.dll", "", 1, ordinal=1, by_ordinal=True)], unknown_cat)
        self.assertIn("UNBINDABLE_UNKNOWN_CONV", codes(f))
        self.assertEqual([x["subject"] for x in f if x["code"] == "UNBINDABLE_UNKNOWN_CONV"],
                         ["DSOUND.dll!#1"])

    def test_unknown_convention_detector_reads_the_contract_content(self):
        """The same registration shape is clean once its row is verified, so
        the detector keys on the catalogue content, not on ordinals or DLLs."""
        unknown_cat = _catalogue_with_unknown_dsound1()
        doc = json.loads(CATALOGUE.read_text())
        for r in doc["contracts"]:
            if r["dll"].lower() == "dsound.dll" and r.get("ordinal") == 1:
                r.update(calling_convention="stdcall", stack_bytes=4, status="verified")
        reg = [R("audio_stubs", "DSOUND.dll", "", 1, ordinal=1, by_ordinal=True)]
        self.assertEqual(codes(analyze_registrations(reg, Catalogue(doc))), [])
        self.assertIn("UNBINDABLE_UNKNOWN_CONV", codes(analyze_registrations(reg, unknown_cat)))
        # rows the ABI work upgraded from `unknown` are now ordinary contracts
        for key, nbytes in ((("kernel32.dll", "InterlockedIncrement"), 4),):
            self.assertEqual((CAT.by_name[key]["calling_convention"], CAT.by_name[key]["stack_bytes"]),
                             ("stdcall", nbytes))
        self.assertEqual((CAT.by_ord[("dsound.dll", 1)]["calling_convention"],
                          CAT.by_ord[("dsound.dll", 1)]["stack_bytes"]),
                         ("stdcall", 12))
        self.assertEqual(codes(analyze_registrations(
            [R("misc", "KERNEL32.dll", "InterlockedIncrement", 1),
             R("socket_stubs", "WS2_32.dll", "", 1, ordinal=9, by_ordinal=True)], CAT)), [])

    def test_unreachable_spellings(self):
        f = analyze_registrations([R("kernel32_process", "KERNEL32.dll", "GetTickcount", 0),
                                   R("kernel32_process", "KERNEL32.dll", "getTickCount", 0),
                                   R("kernel32_process", "KERNEL32", "Sleep", 1)], CAT)
        self.assertEqual([x["code"] for x in f if x["code"] == "NEAR_MISS_NAME"], ["NEAR_MISS_NAME"] * 2)
        self.assertIn("BAD_DLL_NAME", codes(f))

    def test_unknown_but_far_import_is_only_a_warning(self):
        f = analyze_registrations([R("misc", "KERNEL32.dll", "TotallyMadeUpApiName", 1)], CAT)
        self.assertEqual(codes(f), [])
        self.assertIn("UNKNOWN_IMPORT", {x["code"] for x in f})

    def test_late_rejected_unstable_and_lane_dll(self):
        f = analyze_registrations([R("kernel32_text", "USER32.dll", "PtInRect", 3, late=1),
                                   R("misc", "KERNEL32.dll", "Sleep", 1, rc=-1)], CAT)
        self.assertTrue({"REG_LATE", "REG_REJECTED"} <= set(codes(f)))
        self.assertIn("LANE_DLL", {x["code"] for x in f})
        unstable = analyze_registrations([R("misc", "KERNEL32.dll", "Sleep", 1),
                                          R("misc", "KERNEL32.dll", "Sleep", 2, pas=1)], CAT)
        self.assertIn("REG_UNSTABLE", codes(unstable))

    def test_catalogue_anchor_conflict_is_reported(self):
        bad = json.loads(CATALOGUE.read_text())
        for row in bad["contracts"]:
            if row.get("symbol") == "PtInRect":
                row["stack_bytes"] = 8
        f = analyze_registrations([R("user32", "USER32.dll", "PtInRect", 2)], Catalogue(bad))
        self.assertIn("ANCHOR_CATALOGUE_CONFLICT", codes(f))

    def test_lane_lines(self):
        f = analyze_lane_lines([["0", "misc", "-1", "0", "1", "2"]])
        self.assertEqual(codes(f), ["LANE_EMPTY", "LANE_FAILED", "LANE_SPAWNED_THREAD"])

    def test_coverage_keeps_declared_apart_from_registered_and_bound(self):
        unknown_cat = _catalogue_with_unknown_dsound1()
        regs = [R("kernel32_process", "KERNEL32.dll", "Sleep", 1),
                R("socket_stubs", "WS2_32.dll", "", 1, ordinal=9, by_ordinal=True),
                R("misc", "KERNEL32.dll", "HeapAlloc", 3)]
        rows = [("KERNEL32", "Sleep", "core"), ("KERNEL32", "GetTickCount", "core"),
                ("KERNEL32", "HeapAlloc", "core"), ("KERNEL32", "MulDiv", "diag"),
                ("DSOUND", "Ordinal_1", "core"), ("WS2_32", "Ordinal_9", "core")]
        bound = {("kernel32.dll", "Sleep")}
        cov = coverage_report(regs, unknown_cat, rows, {"GetTickCount"}, {"MulDiv"}, bound)
        self.assertEqual((cov["core_total"], cov["core_bound"], cov["core_registered_unbindable"]), (5, 1, 2))
        self.assertEqual(cov["bound"], ["KERNEL32!Sleep [core]"])
        self.assertEqual(cov["registered_unbindable"], ["KERNEL32!HeapAlloc [core]", "WS2_32!Ordinal_9 [core]"])
        self.assertEqual(cov["declared_only"], ["KERNEL32!GetTickCount [core]"])
        self.assertEqual(cov["defined_not_registered"], ["KERNEL32!MulDiv [diag]"])
        self.assertEqual(cov["no_body"], ["DSOUND!Ordinal_1 [core]"])
        # the synthetic unknown ordinal and the non-import MulDiv lack a verified
        # contract; the upgraded WS2_32 #9 row no longer does
        self.assertEqual(cov["no_verified_contract"], ["DSOUND!Ordinal_1 [core]", "KERNEL32!MulDiv [diag]"])
        # without probe results registration alone is all we can say
        self.assertEqual(coverage_report(regs, unknown_cat, rows, set(), set())["core_bound"], 3)

    def test_lint_catches_global_cpu_but_not_locals_or_thread_locals(self):
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "a.c"
            f.write_text("static d2r_cpu *g_c;\nstatic _Thread_local d2r_cpu *t_c;\n"
                         "// static d2r_cpu *commented;\nint x(void){ static d2r_cpu *local; return 0; }\n")
            self.assertEqual(len(lint_sources([f])), 1)

    def test_discovery_requires_a_real_definition(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "a.c").write_text(
                "/* void d2r_register_user32(void) {} */\nextern void d2r_register_gdi32(void);\n"
                "void d2r_register_advapi(void) {\n}\nstatic void d2r_register_misc(void) {}\n"
                "int d2r_register_audio_stubs(int x) { return x; }\n")
            found = discover([Path(d)])
            self.assertEqual(sorted(found), ["advapi", "audio_stubs", "misc"])
            self.assertTrue(found["misc"]["static"])
            self.assertEqual(found["audio_stubs"]["params"], "int x")


class PeBuilderTests(unittest.TestCase):
    def test_pe_py_reads_what_we_write(self):
        import import_contracts
        from pe import PEImage
        imports = [("KERNEL32.dll", "Sleep"), ("USER32.dll", "wsprintfA"), ("WS2_32.dll", 9),
                   ("KERNEL32.dll", "GetTickCount")]
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "x.exe"
            path.write_bytes(build_pe(imports))
            got = {(dll.lower(), sym) for dll, sym, *_ in import_contracts.image_imports(PEImage.from_file(str(path)))}
        self.assertEqual(got, {("kernel32.dll", "Sleep"), ("user32.dll", "wsprintfA"),
                               ("ws2_32.dll", 9), ("kernel32.dll", "GetTickCount")})


@unittest.skipIf(find_cc() is None, "no C compiler: fixture builds not executed (NOT a pass)")
class FixtureAdapters(unittest.TestCase):
    """Build each fixture against the REAL dispatcher and require the exact set
    of defect codes it was authored to produce."""

    @classmethod
    def setUpClass(cls):
        cls.base = [ROOT / "runtime/src" / n for n in CORE_SOURCES]

    def run_fixture(self, name: str, *, catalogue: Catalogue | None = None) -> dict:
        d = FIXTURES / name
        return audit([d], OUT_ROOT / "selftest" / name, runtime_sources=self.base,
                     catalogue=catalogue, with_coverage=False)

    def check(self, name: str, *, catalogue: Catalogue | None = None):
        report = self.run_fixture(name, catalogue=catalogue)
        expect = json.loads((FIXTURES / name / "expect.json").read_text())
        got = {f["code"] for f in report["findings"] if f["severity"] == "defect"}
        detail = json.dumps([f for f in report["findings"] if f["severity"] in ("defect", "warn")], indent=1)
        self.assertEqual(got, set(expect["defects"]), detail)
        if "failing_cases" in expect:
            failing = {c[1] for c in report.get("out_cases", []) if c[2] != "OK"}
            self.assertEqual(failing, set(expect["failing_cases"]), detail)
        for code in expect.get("warnings", []):
            self.assertIn(code, {f["code"] for f in report["findings"] if f["severity"] == "warn"}, detail)
        return report

    def test_good_adapter_passes_everything_and_unfilled_lanes_stay_pending(self):
        report = self.check("good")
        lanes = report["lanes"]
        self.assertEqual({k: v["status"] for k, v in lanes.items() if v["status"] != "PENDING"},
                         {"kernel32_memory": "PASS", "kernel32_files": "PASS", "user32": "PASS"})
        self.assertGreaterEqual(sum(1 for v in lanes.values() if v["status"] == "PENDING"), 6)
        pending = {f["lane"] for f in report["findings"] if f["code"] == "LANE_PENDING"}
        self.assertIn("socket_stubs", pending)
        self.assertEqual(report["isolation"][0], "OK")
        self.assertEqual(report["inventory"]["lanes"], ["kernel32_files"])
        cases = {c[1]: c[2] for c in report["out_cases"]}
        self.assertEqual(cases["PtInRect_far_edge_excluded"], "OK")
        self.assertEqual(cases["wsprintfA_cdecl_exact_buffer"], "OK")
        self.assertGreaterEqual(len(cases), 12)
        # every executed registration reached a probe through the real dispatcher
        self.assertTrue(all(p[0] == "OK" for p in report["probe"]))

    def test_bad_ptinrect_nargs(self): self.check("bad_ptinrect_nargs")
    def test_bad_wsprintf_conv(self): self.check("bad_wsprintf_conv")
    def test_bad_duplicates(self): self.check("bad_duplicates")

    def test_bad_duplicate_hides_body(self):
        report = self.check("bad_duplicate_hides_body")
        lanes = {c[0]: c[2] for c in report["out_cases"] if c[1] == "GetSystemInfo"}
        self.assertEqual(lanes, {"kernel32_memory": "FAIL", "kernel32_process": "OK"})
    def test_bad_unreachable_names(self): self.check("bad_unreachable_names")
    def test_bad_unknown_conv(self):
        """DSOUND #1 (synthetic unknown row) must be refused; WS2_32 #9 registered
        the same way is verified and must stay clean in the same build."""
        report = self.check("bad_unknown_conv", catalogue=_catalogue_with_unknown_dsound1())
        defects = {(f["code"], f["subject"]) for f in report["findings"] if f["severity"] == "defect"}
        self.assertEqual(defects, {("UNBINDABLE_UNKNOWN_CONV", "DSOUND.dll!#1"),
                                   ("PROBE_TRAP", "DSOUND.dll!#1")})
        self.assertEqual((report["lanes"]["misc"]["status"], report["lanes"]["socket_stubs"]["status"]),
                         ("FAIL", "PASS"))
        self.assertIn(["OK", "WS2_32.dll", "#9"], [p[:3] for p in report["probe"]])
    def test_bad_late_register(self): self.check("bad_late_register")
    def test_bad_out_layouts(self): self.check("bad_out_layouts")
    def test_bad_lane_hygiene(self): self.check("bad_lane_hygiene")
    def test_bad_globals_and_warnings(self): self.check("bad_globals_and_warnings")
    def test_bad_signature_and_failure(self): self.check("bad_signature_and_failure")
    def test_bad_inventory_drift(self): self.check("bad_inventory_drift")

    def test_build_failure_is_a_defect_not_a_skip(self):
        report = self.check("bad_build")
        self.assertEqual(report["lanes"]["user32"]["status"], "FAIL")

    def mutated_audit(self, name: str, old: str, new: str) -> dict:
        src = (ROOT / "runtime/src/dispatch.c").read_text()
        self.assertEqual(src.count(old), 1, f"mutation anchor {old!r} drifted; update the test")
        scratch = confined(OUT_ROOT / "selftest" / name)
        scratch.mkdir(parents=True, exist_ok=True)
        mutated = scratch / "dispatch_mut.c"
        mutated.write_text(src.replace(old, new))
        base = [mutated] + [ROOT / "runtime/src" / n for n in CORE_SOURCES if n != "dispatch.c"]
        return audit([FIXTURES / "good"], OUT_ROOT / "selftest" / (name + "_run"), runtime_sources=base,
                     with_coverage=False)

    def test_dispatcher_popping_cdecl_arguments_is_detected(self):
        """A dispatcher that pops cdecl args (instead of 0) must fail the
        varargs/cdecl check: wsprintfA leaves the guest 8 bytes short."""
        report = self.mutated_audit("mut_cdecl_pop", "        return 0;\n    }\n    if (e->conv != D2R_CONV_STDCALL",
                                    "        return (int)(4u * e->nargs);\n    }\n    if (e->conv != D2R_CONV_STDCALL")
        bad = [f for f in report["findings"] if f["code"] == "PROBE_MISMATCH" and "wsprintfA" in f["message"]]
        self.assertTrue(bad, report["findings"])
        self.assertIn("ESP after return", bad[0]["message"])

    def test_dispatcher_ignoring_stdcall_contract_bytes_is_detected(self):
        """PtInRect pops 12 bytes; a dispatcher that pops nargs*4-4 is caught."""
        report = self.mutated_audit("mut_stdcall_pop", "    return k->stack_bytes;\n}",
                                    "    return k->stack_bytes - (k->stack_bytes == 12 ? 4 : 0);\n}")
        msgs = [f["message"] for f in report["findings"] if f["code"] == "PROBE_MISMATCH"]
        self.assertTrue(any("PtInRect" in m or "wvsprintfA" in m for m in msgs), msgs)

    def test_broken_dispatcher_isolation_is_detected(self):
        """Mutate a copy of the dispatcher so t_cur is process-global; the
        isolation mode must then fail (proves the check can fail)."""
        with tempfile.TemporaryDirectory(dir=confined(OUT_ROOT / "selftest") if (OUT_ROOT / "selftest").exists() else None) as d:
            mutated = Path(d) / "dispatch.c"
            src = (ROOT / "runtime/src/dispatch.c").read_text()
            self.assertIn("static _Thread_local d2r_cpu *t_cur;", src)
            mutated.write_text(src.replace("static _Thread_local d2r_cpu *t_cur;", "static d2r_cpu *t_cur;"))
            base = [mutated] + [ROOT / "runtime/src" / n for n in CORE_SOURCES if n != "dispatch.c"]
            report = audit([FIXTURES / "good"], OUT_ROOT / "selftest" / "mutated_dispatch",
                           runtime_sources=base, with_coverage=False)
        self.assertIn("ISOLATION_FAIL", {f["code"] for f in report["findings"]})


def main(argv: list[str] | None = None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if not argv or argv[0] != "audit":
        if find_cc() is None:
            print("BUILD_FAILED: no C compiler; self-test cannot establish acceptance", file=sys.stderr)
            return 1
        # default: hermetic self-test; remaining args go to unittest
        unittest.main(argv=[sys.argv[0], *(argv[1:] if argv and argv[0] == "selftest" else argv)],
                      verbosity=2)
        return 0
    ap = argparse.ArgumentParser(prog="test_adapter_contracts.py audit",
                                 description="audit adapter sources in the tree (or --source-root)")
    ap.add_argument("--source-root", action="append", type=Path,
                    help="directory/file to scan for d2r_register_* (default runtime/src and platform)")
    ap.add_argument("--outdir", type=Path, default=OUT_ROOT / "live")
    ap.add_argument("--strict-pending", action="store_true", help="exit 1 while any lane is PENDING")
    ap.add_argument("--json", action="store_true")
    ns = ap.parse_args(argv[1:])
    roots = ns.source_root or [ROOT / "runtime/src", ROOT / "platform"]
    report = audit([r.resolve() for r in roots], ns.outdir)
    if ns.json:
        print(json.dumps(report, indent=1, default=str))
    else:
        print_report(report)
    bad = report["summary"]["lanes_fail"] or any(f["severity"] == "defect" for f in report["findings"])
    pend = report["summary"]["lanes_pending"]
    return 1 if bad or (ns.strict_pending and pend) else 0


if __name__ == "__main__":
    sys.exit(main())
