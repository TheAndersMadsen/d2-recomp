#!/usr/bin/env python3
"""Self-test for tools/import_census.py.

Two layers, mirroring tools/recomp/test_pe.py's synthetic-PE pattern:

  1. Pure classification tests against a synthetic mini-PE with known
     imports (one bound name, one missing) and synthetic bound/stub tables:
     BOUND / STUB-KNOWN / MISSING precedence, DLL-aware stub matching,
     macro-alias mechanism notes, ordinal thunks via stub tables.
  2. A self-consistency check on the REAL 1.14d Game.exe, run through the
     actual tool binary: totals add up, known facts hold, output is
     deterministic, and the run finishes well under the 30 s budget.
     SKIPPED (never failed) when priv/ is absent on this machine.

Run:  python3 tests/glm_wave2/test_import_census.py
"""
from __future__ import annotations

import json
import os
import struct
import subprocess
import sys
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "recomp"))

import import_census as ic  # noqa: E402
from pe import PEImage  # noqa: E402

GAME_EXE = Path(os.environ.get(
    "D2R_CENSUS_GAME_EXE",
    str(ROOT / "priv" / "game" / "1.14d" / "Game.exe")))
TOOL = ROOT / "tools" / "import_census.py"


def build_pe(imports: list[tuple[str, list]]) -> bytes:
    """Synthetic PE32 image whose import table is exactly `imports`: a list
    of (dll_name, thunks) where each thunk is a name (str) or an ordinal
    (int). Same header pattern as tools/recomp/test_pe.py; no export or
    reloc directories."""
    sec_vaddr, sec_rawptr, sec_span = 0x1000, 0x400, 0x1000
    body = bytearray(sec_span)

    def put(rva: int, blob: bytes) -> None:
        off = rva - sec_vaddr
        assert 0 <= off and off + len(blob) <= sec_span, "layout overflow"
        body[off:off + len(blob)] = blob

    cur = 0x1100
    descriptors = []
    for dll, thunks in imports:
        cur = (cur + 1) & ~1
        name_rva = cur
        put(cur, dll.encode("latin-1") + b"\x00")
        cur += len(dll) + 1
        entries = b""
        for thunk in thunks:
            if isinstance(thunk, int):
                entries += struct.pack("<I", 0x80000000 | thunk)
            else:
                hint_rva = cur
                put(cur, struct.pack("<H", 0) + thunk.encode("latin-1")
                    + b"\x00")
                cur += 2 + len(thunk) + 1
                entries += struct.pack("<I", hint_rva)
        entries += struct.pack("<I", 0)
        oft_rva = cur
        put(cur, entries)
        cur += len(entries)
        ft_rva = cur
        put(cur, entries)
        cur += len(entries)
        descriptors.append(struct.pack("<IIIII", oft_rva, 0, 0,
                                       name_rva, ft_rva))
    descriptors.append(b"\x00" * 20)  # terminator
    desc_rva = cur
    put(cur, b"".join(descriptors))

    dos = bytearray(0x40)
    dos[0:2] = b"MZ"
    struct.pack_into("<I", dos, 0x3C, 0x40)
    coff = struct.pack("<HHIIIHH",
                       0x014C, 1, 0x5F000000, 0, 0, 224, 0x0102)
    optional = bytearray()
    optional += struct.pack("<HBB", 0x010B, 1, 0)
    optional += struct.pack("<III", 0x10, 0, 0)
    optional += struct.pack("<III", 0x1000, 0x1000, 0x1000)
    optional += struct.pack("<II", 0x00400000, 0x1000)
    optional += struct.pack("<I", 0x200)
    optional += struct.pack("<HHHHHH", 4, 0, 0, 0, 4, 0)
    optional += struct.pack("<I", 0)
    optional += struct.pack("<I", 0x2000)
    optional += struct.pack("<I", 0x400)
    optional += struct.pack("<IHH", 0, 3, 0)
    optional += struct.pack("<IIII", 0x100000, 0x1000, 0x100000, 0x1000)
    optional += struct.pack("<II", 0, 16)
    optional += struct.pack("<II", 0, 0)             # [0] export (absent)
    optional += struct.pack("<II", desc_rva, 0x100)  # [1] import
    optional += b"\x00" * (14 * 8)
    assert len(optional) == 224
    sect = struct.pack("<8sIIIIIIHHI",
                       b".text", sec_span, sec_vaddr, sec_span, sec_rawptr,
                       0, 0, 0, 0, 0x60000020)
    pe = b"PE\x00\x00" + coff + bytes(optional) + sect
    pad = b"\x00" * (sec_rawptr - len(dos) - len(pe))
    return bytes(dos) + pe + pad + bytes(body)


def classify(imports: list[tuple[str, list]],
             bound: dict[str, set[str]] | None = None,
             stub_names: dict[str, set[str]] | None = None,
             stub_ordinals: dict[tuple[str, int], str] | None = None,
             contracts: dict[tuple[str, str], str] | None = None) -> ic.Census:
    bound_tables = ic.BoundTables()
    for name, mechs in (bound or {}).items():
        for mech in mechs:
            bound_tables.add(name, mech)
    stubs = ic.StubTables()
    for name, dlls in (stub_names or {}).items():
        stubs.names[name] = set(dlls)
    stubs.ordinals.update(stub_ordinals or {})
    census = ic.classify_imports(PEImage(build_pe(imports)), bound_tables,
                                 stubs, contracts or {})
    census.image = "synthetic"
    return census


class ClassificationTest(unittest.TestCase):
    """Layer 1: classification rules on the synthetic mini-PE."""

    def test_bound_and_missing(self):
        census = classify(
            [("FAKE.DLL", ["HeapAlloc", "TotallyMissingApi"])],
            bound={"HeapAlloc": {"impl"}},
        )
        self.assertEqual(len(census.records), 2)
        by_name = {r.name: r for r in census.records}
        self.assertEqual(by_name["HeapAlloc"].classification, ic.BOUND)
        self.assertEqual(by_name["HeapAlloc"].mechanisms, ["impl"])
        self.assertEqual(by_name["TotallyMissingApi"].classification,
                         ic.MISSING)

    def test_stub_is_dll_aware(self):
        census = classify(
            [("WS2_32.dll", ["accept"]), ("FAKE.DLL", ["accept"])],
            stub_names={"accept": {"ws2_32.dll"}},
        )
        by_dll = {r.dll: r for r in census.records}
        self.assertEqual(by_dll["WS2_32.dll"].classification, ic.STUB)
        # same name from another DLL is NOT stub-covered there
        self.assertEqual(by_dll["FAKE.DLL"].classification, ic.MISSING)

    def test_dll_matching_is_case_insensitive(self):
        census = classify([("WS2_32.DLL", ["accept"])],
                          stub_names={"accept": {"WS2_32.dll"}})
        self.assertEqual(census.records[0].classification, ic.STUB)

    def test_alias_only_name_is_bound_with_mechanism_note(self):
        # Macro-surface name: exists only via a winshim.h #define alias.
        census = classify([("KERNEL32.dll", ["GetEnvironmentStrings"])],
                          bound={"GetEnvironmentStrings": {"alias"}})
        rec = census.records[0]
        self.assertEqual(rec.classification, ic.BOUND)
        self.assertEqual(rec.mechanisms, ["alias"])

    def test_bound_wins_over_stub(self):
        census = classify([("WS2_32.dll", ["recv"])],
                          bound={"recv": {"registered"}},
                          stub_names={"recv": {"ws2_32.dll"}})
        rec = census.records[0]
        self.assertEqual(rec.classification, ic.BOUND)

    def test_registrar_mechanism_binds(self):
        # A name contributed by a registrar module (REGISTRAR_MODULES) is
        # BOUND via its own mechanism, alongside the adapter layers.
        census = classify([("KERNEL32.dll", ["FakeRegistrarApi"])],
                          bound={"FakeRegistrarApi": {"registrar"}})
        rec = census.records[0]
        self.assertEqual(rec.classification, ic.BOUND)
        self.assertEqual(rec.mechanisms, ["registrar"])

    def test_ordinal_stub_with_name_hint(self):
        census = classify([("WS2_32.dll", [115])],
                          stub_ordinals={("ws2_32.dll", 115): "WSAStartup"})
        rec = census.records[0]
        self.assertEqual(rec.classification, ic.STUB)
        self.assertIsNone(rec.name)
        self.assertEqual(rec.stub_name_hint, "WSAStartup")

    def test_unmatched_ordinal_is_missing_with_contract_note(self):
        census = classify([("ijl11.dll", [7])],
                          stub_ordinals={("ijl11.dll", 2): ""},
                          contracts={("ijl11.dll", "#7"): "unverified"})
        rec = census.records[0]
        self.assertEqual(rec.classification, ic.MISSING)
        self.assertEqual(rec.mechanisms, ["ordinal-unmatched"])
        self.assertEqual(rec.contract_status, "unverified")

    def test_totals_add_up(self):
        census = classify(
            [("A.dll", ["Bound1", "Gone1"]),
             ("B.dll", [5, "Bound2"])],
            bound={"Bound1": {"impl"}, "Bound2": {"alias"}},
            stub_ordinals={("b.dll", 5): ""},
        )
        totals = census.totals()
        self.assertEqual(totals["imports"], 4)
        self.assertEqual(totals["bound"], 2)
        self.assertEqual(totals["stub_known"], 1)
        self.assertEqual(totals["missing"], 1)
        self.assertEqual(
            totals["bound"] + totals["stub_known"] + totals["missing"],
            totals["imports"])
        self.assertAlmostEqual(totals["bound_pct"], 50.0)
        self.assertAlmostEqual(totals["known_pct"], 75.0)


class ExtractionTest(unittest.TestCase):
    """Layer 1b: source-extraction helpers on synthetic snippets."""

    ALIAS_SAMPLE = """
    #ifndef D2R_NO_WIN32_ALIASES
    #define HeapAlloc               d2r_HeapAlloc
    #define InitializeCriticalSectionAndSpinCount \\
                                     d2r_InitializeCriticalSectionAndSpinCount
    #define MEM_COMMIT              D2R_MEM_COMMIT
    #define GetEnvironmentStrings   d2r_GetEnvironmentStringsA
    #endif /* D2R_NO_WIN32_ALIASES */
    """

    def test_alias_extraction(self):
        aliases = ic.extract_aliases_text(self.ALIAS_SAMPLE)
        self.assertEqual(aliases["HeapAlloc"], "HeapAlloc")
        self.assertEqual(aliases["GetEnvironmentStrings"],
                         "GetEnvironmentStringsA")  # renamed macro target
        self.assertEqual(
            aliases["InitializeCriticalSectionAndSpinCount"],
            "InitializeCriticalSectionAndSpinCount")  # continuation line
        self.assertNotIn("MEM_COMMIT", aliases)  # constant, not d2r_*

    def test_alias_extraction_requires_section(self):
        with self.assertRaises(ValueError):
            ic.extract_aliases_text("#define HeapAlloc d2r_HeapAlloc\n")

    def test_stub_extraction(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            tmpdir = Path(tmp)
            (tmpdir / "socket_stub_adapters.c").write_text(
                'static const d2r_socket_stub_adapter k_table[] = {\n'
                '    {1,   "accept",          sk_invalid_socket, 3, X},\n'
                '    {115, "WSAStartup",      sk_wsastartup,     2, X},\n'
                '};\n')
            (tmpdir / "audio_stub_adapters.c").write_text(
                '#define OPAQUE_LIST(X) \\\n'
                '    X(BINK_OPEN, "binkw32.dll", "_BinkOpen@8", 8, BINK) \\\n'
                '    X(SMACK_WAIT, "smackw32.dll", "_SmackWait@4", 4, SMACK)\n'
                'static const stub_row g_rows[] = {\n'
                '    {"ddraw.dll", "DirectDrawCreate", 12, S, f},\n'
                '};\n'
                'static const d2r_audio_stub_deferred g_deferred[] = {\n'
                '    {"dsound.dll", 1, D2R_AUDIO_SCOPE_DSOUND, "note"},\n'
                '    {"ijl11.dll", 5, D2R_AUDIO_SCOPE_JPEG, "note"},\n'
                '};\n')
            stubs = ic.extract_stubs(tmpdir)
        self.assertEqual(stubs.names["accept"], {"ws2_32.dll"})
        self.assertEqual(stubs.ordinals[("ws2_32.dll", 115)], "WSAStartup")
        self.assertEqual(stubs.names["_BinkOpen@8"], {"binkw32.dll"})
        self.assertEqual(stubs.names["DirectDrawCreate"], {"ddraw.dll"})
        self.assertEqual(stubs.ordinals[("dsound.dll", 1)], "")
        self.assertEqual(stubs.ordinals[("ijl11.dll", 5)], "")

    def test_literal_extraction_survives_escaped_quotes(self):
        # A "\\1"-style printf literal must not shift quote pairing.
        text = r'snprintf(buf, n, "\\%s", v);' "\n" \
               '{"GetStartupInfoA", sh_gsi, 1},' "\n"
        lits = ic.c_literals(text)
        self.assertIn("GetStartupInfoA", lits)

    REGISTRAR_SAMPLE = """\
#define K32PM_ROWS(E) \\
    E("KERNEL32.dll", "RegistrarApiA",   10, sh_RegistrarApiA) \\
    E("KERNEL32.dll", "RegistrarApiB",    3, sh_RegistrarApiB)
#define E(dll, name, nargs, fn) {{dll, name, nargs, D2R_CONV_STDCALL}, fn},
static const k32pm_reg g_reg[] = {K32PM_ROWS(E)};
#undef E
#define E(dll, name, nargs, fn) {dll, name, nargs, D2R_CONV_STDCALL},
static const d2r_reg_pub g_pub[] = {K32PM_ROWS(E)};
#undef E
static uint32_t sh_RegistrarApiA(d2r_cpu *c, const uint32_t *a) { return 0; }
/* deliberately NOT registered: same file, deferred/inventory row shape */
static const d2r_reg_deferred g_deferred[] = {
    {"KERNEL32.dll", "DeferredApiA",
     "no ABI contract row; the A twin carries the policy"},
    {"KERNEL32.dll", "DeferredApiB", "single ownership"},
};
"""

    def test_registrar_module_fixture_counts_registrations_only(self):
        # Registrar-module fixture (kernel32_process_min.c row shape): the
        # registration rows count as BOUND names; the deferred/inventory
        # rows in the same file ({"dll", "Name", "reason"} — string third
        # field, no dword count) must NOT.
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            fixture = Path(tmp) / "kernel32_process_min.c"
            fixture.write_text(self.REGISTRAR_SAMPLE)
            names = ic.extract_registrar_names([fixture])
        self.assertEqual(names, {"RegistrarApiA", "RegistrarApiB"})
        self.assertNotIn("DeferredApiA", names)
        self.assertNotIn("DeferredApiB", names)
        # the d2r_ helper stays an impl-layer fact, untouched by the
        # registrar scan (impl extraction keeps working on the same file)
        with tempfile.TemporaryDirectory() as tmp:
            fixture = Path(tmp) / "kernel32_process_min.c"
            fixture.write_text(
                "static uint32_t sh_X(const uint32_t *a);\n"
                "void d2r_RegistrarHelper(void);\n")
            self.assertEqual(ic.extract_impl_names(Path(tmp)),
                             {"RegistrarHelper"})

    def test_registrar_missing_module_is_skipped(self):
        # A registrar that has not landed yet must not fail the census.
        self.assertEqual(
            ic.extract_registrar_names(["runtime/src/not_landed_yet.c"]),
            set())


@unittest.skipUnless(GAME_EXE.exists(),
                     "SKIP: priv/game/1.14d/Game.exe not present on this "
                     "machine (priv/ is read-only and optional); real-image "
                     "self-consistency check not run")
class RealImageTest(unittest.TestCase):
    """Layer 2: the tool, as a binary, against the real 1.14d Game.exe."""

    @classmethod
    def setUpClass(cls):
        started = time.monotonic()
        cls.proc1 = subprocess.run(
            [sys.executable, str(TOOL), "--json"],
            capture_output=True, text=True, cwd=str(ROOT), timeout=60)
        cls.elapsed = time.monotonic() - started
        cls.proc2 = subprocess.run(
            [sys.executable, str(TOOL), "--json"],
            capture_output=True, text=True, cwd=str(ROOT), timeout=60)

    def test_tool_runs_clean_and_fast(self):
        self.assertEqual(self.proc1.returncode, 0, self.proc1.stderr)
        self.assertLess(self.elapsed, 30.0,
                        f"census took {self.elapsed:.2f}s (budget 30s)")

    def test_output_is_deterministic(self):
        self.assertEqual(self.proc1.stdout, self.proc2.stdout)

    def test_totals_add_up(self):
        data = json.loads(self.proc1.stdout)
        t = data["totals"]
        self.assertEqual(t["bound"] + t["stub_known"] + t["missing"],
                         t["imports"])
        per_dll_sum = sum(row["imported"] for row in data["per_dll"])
        self.assertEqual(per_dll_sum, t["imports"])
        self.assertEqual(data["totals"]["imports"], 371)  # 1.14d surface

    def test_known_facts_hold(self):
        data = json.loads(self.proc1.stdout)
        per_dll = {row["dll"]: row for row in data["per_dll"]}
        self.assertIn("KERNEL32.dll", per_dll)
        self.assertEqual(per_dll["USER32.dll"]["missing"], 0)
        self.assertEqual(per_dll["USER32.dll"]["bound"], 61)
        self.assertEqual(per_dll["GDI32.dll"]["bound"], 23)
        self.assertEqual(per_dll["WS2_32.dll"]["stub_known"], 24)
        self.assertEqual(per_dll["binkw32.dll"]["stub_known"], 9)
        self.assertEqual(per_dll["DDRAW.dll"]["stub_known"], 2)
        # ordinal imports carry the stub table's name as an honest hint
        wsa = [s for s in data["stub_known"]
               if s["dll"] == "WS2_32.dll" and s["ordinal"] == 115]
        self.assertEqual(wsa[0]["name_hint"], "WSAStartup")
        # a name aliased in winshim.h is BOUND (macro-surface mechanism)
        kernel32_missing = {m["name"] for m in data["missing"]
                            if m["dll"] == "KERNEL32.dll"}
        self.assertNotIn("HeapAlloc", kernel32_missing)
        self.assertNotIn("lstrlenA", kernel32_missing)

    def test_process_min_registrar_names_bound(self):
        # The kernel32_process_min.c registrar table (REGISTRAR_MODULES)
        # binds the four process-family names: BOUND on the real image and
        # carrying the 'registrar' mechanism. The module's deferred rows
        # (OpenProcess, WriteProcessMemory, CreateToolhelp32Snapshot, …)
        # are deliberate non-registrations: none may enter the registrar
        # set, and the ones 1.14d imports stay non-BOUND.
        census = ic.run_census(GAME_EXE)
        by_name = {r.name: r for r in census.records if r.name}
        for name in ("CreateProcessA", "FatalAppExitA",
                     "FlushInstructionCache", "ReadProcessMemory"):
            rec = by_name[name]
            self.assertEqual(rec.classification, ic.BOUND, name)
            self.assertIn("registrar", rec.mechanisms, name)
        registrar_names = ic.extract_registrar_names()
        for deferred in ("OpenProcess", "WriteProcessMemory",
                         "CreateProcessW", "GetProcessId",
                         "CreateToolhelp32Snapshot", "SetConsoleCtrlHandler"):
            self.assertNotIn(deferred, registrar_names, deferred)
        # Sibling lanes may bind some deferred names via their own layers;
        # what must never happen is THIS module's deferred rows claiming
        # them as registrar bindings.
        for deferred in ("OpenProcess", "CreateProcessW", "GetProcessId",
                         "CreateToolhelp32Snapshot", "SetConsoleCtrlHandler"):
            rec = by_name.get(deferred)
            if rec is not None:
                self.assertNotIn("registrar", rec.mechanisms, deferred)


if __name__ == "__main__":
    unittest.main(verbosity=2)
