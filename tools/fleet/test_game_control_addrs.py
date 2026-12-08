#!/usr/bin/env python3
"""Unit tests for tools/fleet/game_control_addrs.py."""

from __future__ import annotations

import ast
import hashlib
import io
import json
import os
import re
import struct
import sys
import unittest
from contextlib import redirect_stdout
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))

import game_control_addrs as gca  # noqa: E402

GAME_114D_PATH = REPO_ROOT / "priv" / "game" / "1.14d" / "Game.exe"
BOOT_PROBE_C = REPO_ROOT / "platform" / "host" / "boot_probe.c"
GAMECTL_PY = REPO_ROOT / "tools" / "fleet" / "gamectl.py"
WP_CLAIM_PY = REPO_ROOT / "tools" / "fleet" / "wp_claim.py"
WP_PROBE53_PY = REPO_ROOT / "tools" / "fleet" / "wp_probe53.py"
WP_COLDPLAINS_PY = REPO_ROOT / "tools" / "fleet" / "wp_coldplains.py"


def _parse_pe(path: Path) -> dict[str, object]:
    """Minimal stdlib PE32 header/section parser."""
    data = path.read_bytes()
    if data[:2] != b"MZ":
        raise ValueError(f"{path} missing MZ signature")
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    if data[e_lfanew : e_lfanew + 4] != b"PE\x00\x00":
        raise ValueError(f"{path} missing PE signature")
    nsect = struct.unpack_from("<H", data, e_lfanew + 6)[0]
    opt_sz = struct.unpack_from("<H", data, e_lfanew + 20)[0]
    opt = e_lfanew + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    if magic != 0x10B:
        raise ValueError(f"{path} expected PE32 magic 0x10b, got {magic:#x}")
    entry_rva = struct.unpack_from("<I", data, opt + 16)[0]
    image_base = struct.unpack_from("<I", data, opt + 28)[0]
    size_of_image = struct.unpack_from("<I", data, opt + 56)[0]
    sections: dict[str, dict[str, int]] = {}
    soff = opt + opt_sz
    for i in range(nsect):
        o = soff + i * 40
        name = data[o : o + 8].rstrip(b"\x00").decode("ascii", "replace")
        vsz, rva, raw_sz, raw_ptr = struct.unpack_from("<IIII", data, o + 8)
        sections[name] = {
            "va_start": image_base + rva,
            "va_end": image_base + rva + vsz,
            "rva": rva,
            "vsz": vsz,
            "raw_sz": raw_sz,
            "raw_ptr": raw_ptr,
        }
    return {
        "data": data,
        "sha256": hashlib.sha256(data).hexdigest(),
        "size_bytes": len(data),
        "image_base": image_base,
        "entry_va": image_base + entry_rva,
        "size_of_image": size_of_image,
        "sections": sections,
    }


def _extract_top_level_int_assigns(path: Path) -> dict[str, int]:
    """Extract top-level NAME = 0x... integer constants from a Python module."""
    tree = ast.parse(path.read_text(encoding="utf-8"), filename=str(path))
    found: dict[str, int] = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1:
            target = node.targets[0]
            if (
                isinstance(target, ast.Name)
                and isinstance(node.value, ast.Constant)
                and isinstance(node.value.value, int)
                and not isinstance(node.value.value, bool)
            ):
                found[target.id] = node.value.value
    return found


class TestTableIntegrity(unittest.TestCase):
    def test_version_key_and_metadata_parity(self) -> None:
        t14b = gca.get_table("1.14b")
        t14d = gca.get_table("1.14d")
        self.assertEqual(set(t14b.keys()), set(t14d.keys()))
        self.assertGreaterEqual(len(t14d), 45)
        for key in t14b.keys():
            eb = t14b.get_entry(key)
            ed = t14d.get_entry(key)
            self.assertEqual(eb.kind, ed.kind, f"kind mismatch for {key}")
            self.assertEqual(eb.group, ed.group, f"group mismatch for {key}")
            self.assertEqual(eb.c_define, ed.c_define, f"c_define mismatch for {key}")
            self.assertIn(eb.status, gca.TRUSTED_STATUSES)
            self.assertIn(ed.status, gca.TRUSTED_STATUSES)

    def test_no_duplicates_or_collisions(self) -> None:
        for ver in gca.SUPPORTED_VERSIONS:
            tbl = gca.get_table(ver)
            entries = tbl.entries(include_unverified=True)
            keys = [e.key for e in entries]
            vas = [e.va for e in entries]
            self.assertEqual(len(keys), len(set(keys)), f"duplicate keys in {ver}")
            self.assertEqual(len(vas), len(set(vas)), f"duplicate VAs in {ver}")

        # Verify AddressTable constructor actively rejects duplicates/collisions.
        e1 = gca.AddrEntry("a", 0x00401000, gca.KIND_CODE, gca.STATUS_BODY_VERIFIED, "A", "core", "ev")
        e2 = gca.AddrEntry("a", 0x00401010, gca.KIND_CODE, gca.STATUS_BODY_VERIFIED, "A2", "core", "ev")
        e3 = gca.AddrEntry("b", 0x00401000, gca.KIND_CODE, gca.STATUS_BODY_VERIFIED, "B", "core", "ev")
        with self.assertRaises(ValueError):
            gca.AddressTable(gca.IDENTITY_114D, [e1, e2])
        with self.assertRaises(ValueError):
            gca.AddressTable(gca.IDENTITY_114D, [e1, e3])

    def test_structural_va_invariants(self) -> None:
        for ver in gca.SUPPORTED_VERSIONS:
            t = gca.get_table(ver)
            # Viewport pair: Y FIRST in memory (+0 = Y, +4 = X).
            self.assertEqual(t["viewport_y"] + 4, t["viewport_x"], f"{ver} viewport Y/X order")
            # Camera Z sits at ViewportY + 0x0C.
            self.assertEqual(t["viewport_y"] + 0x0C, t["camera_z"], f"{ver} camera_z offset")
            # Mouse pair: Y at +0, X at +4.
            self.assertEqual(t["mouse_y"] + 4, t["mouse_x"], f"{ver} mouse Y/X order")
            # GetPlayerUnit twin layout (+0x10).
            self.assertEqual(t["get_player_unit_internal"] + 0x10, t["get_player_unit"])
            # 1024-dword server handle slot table immediately precedes registry pointer.
            self.assertEqual(t["server_game_slot_table"] + 0x1000, t["server_game_registry_ptr"])
            # Process entry matches binary identity.
            self.assertEqual(t["process_entry"], t.identity.entry_va)

    def test_114d_non_uniform_deltas_and_stage1_corrections(self) -> None:
        t14b = gca.get_table("1.14b")
        t14d = gca.get_table("1.14d")

        # Code deltas must be non-uniform across bands (REPOINT_114D_PLAN R3).
        code_deltas = {
            t14d[e.key] - t14b[e.key] for e in t14d.entries(kind=gca.KIND_CODE)
        }
        self.assertGreater(len(code_deltas), 5)

        # D2Client 0x79xxxx .data band obeys +0x7f78.
        for key in (
            "viewport_y",
            "viewport_x",
            "camera_z",
            "mouse_x",
            "mouse_y",
            "always_run",
            "click_map_blocked",
            "player_unit_ptr",
            "click_mode_table",
            "client_unit_hash_base",
            "hover_state_block",
            "server_game_registry_obj",
        ):
            self.assertEqual(t14d[key] - t14b[key], 0x7F78, f"expected +0x7f78 for {key}")

        # Higher .data bands (D2Game 0x87xxxx & D2Common 0x96xxxx) obey +0x7fc0, NOT +0x7f78.
        for key in (
            "object_class_desc_array",
            "server_game_slot_table",
            "server_game_registry_ptr",
        ):
            self.assertEqual(t14d[key] - t14b[key], 0x7FC0, f"expected +0x7fc0 for {key}")

        # Explicit regression guards against stage-1/2 typos / wrong rule candidates.
        self.assertEqual(t14d["client_unit_hash_base"], 0x007A5E70)
        self.assertNotEqual(t14d["client_unit_hash_base"], 0x007A6E70)
        self.assertEqual(t14d["object_class_desc_array"], 0x0096D470)
        self.assertNotEqual(t14d["object_class_desc_array"], 0x0096D428)

        # .rdata offset table shifts by -0x12f8.
        self.assertEqual(
            t14d["server_unit_hash_offsets"] - t14b["server_unit_hash_offsets"],
            -0x12F8,
        )


class TestStatusGate(unittest.TestCase):
    def _synthetic_table(self) -> gca.AddressTable:
        entries = [
            gca.AddrEntry("click_map", 0x00462D00, gca.KIND_CODE, gca.STATUS_BODY_VERIFIED, "ClickMap", "core", "ev", c_define="CTL_CLICKMAP"),
            gca.AddrEntry("map_to_abs_screen", 0x00643260, gca.KIND_CODE, gca.STATUS_BODY_VERIFIED, "MapToAbsScreen", "core", "ev", c_define="CTL_MAPTOABSSCREEN"),
            gca.AddrEntry("viewport_y", 0x007A5208, gca.KIND_DATA, gca.STATUS_KNOWN, "ViewportY", "core", "ev", c_define="CTL_VIEWPORT_Y"),
            gca.AddrEntry("viewport_x", 0x007A520C, gca.KIND_DATA, gca.STATUS_KNOWN, "ViewportX", "core", "ev", c_define="CTL_VIEWPORT_X"),
            gca.AddrEntry("mouse_x", 0x007A6AB0, gca.KIND_DATA, gca.STATUS_KNOWN, "MouseX", "core", "ev", c_define="CTL_MOUSE_X"),
            gca.AddrEntry("mouse_y", 0x007A6AAC, gca.KIND_DATA, gca.STATUS_KNOWN, "MouseY", "core", "ev", c_define="CTL_MOUSE_Y"),
            gca.AddrEntry("always_run", 0x007A0660, gca.KIND_DATA, gca.STATUS_RULE_CANDIDATE, "AlwaysRun", "core", "rule-only", c_define="CTL_ALWAYS_RUN"),
            gca.AddrEntry("unverified_probe", 0x0096D428, gca.KIND_DATA, gca.STATUS_RULE_CANDIDATE, "Probe", "interact", "rule-only"),
        ]
        return gca.AddressTable(gca.IDENTITY_114D, entries)

    def test_refuses_rule_candidate_by_default(self) -> None:
        tbl = self._synthetic_table()
        # Trusted lookups succeed.
        self.assertEqual(tbl["click_map"], 0x00462D00)
        self.assertEqual(tbl.get("viewport_y"), 0x007A5208)

        # RULE-CANDIDATE lookups fail unless explicitly opted in.
        with self.assertRaises(gca.UnverifiedAddressError):
            _ = tbl["unverified_probe"]
        with self.assertRaises(gca.UnverifiedAddressError):
            tbl.get("unverified_probe")
        with self.assertRaises(gca.UnverifiedAddressError):
            tbl.get_entry("unverified_probe")
        with self.assertRaises(gca.UnverifiedAddressError):
            tbl.emit_c_defines(scope="boot_probe")

        # Default entries() excludes RULE-CANDIDATE.
        trusted_keys = {e.key for e in tbl.entries()}
        self.assertNotIn("unverified_probe", trusted_keys)
        self.assertNotIn("always_run", trusted_keys)

        # Explicit opt-in succeeds.
        self.assertEqual(tbl.get("unverified_probe", allow_unverified=True), 0x0096D428)
        all_keys = {e.key for e in tbl.entries(include_unverified=True)}
        self.assertIn("unverified_probe", all_keys)
        c_out = tbl.emit_c_defines(scope="boot_probe", allow_unverified=True)
        self.assertIn("#define CTL_ALWAYS_RUN", c_out)

    def test_unknown_version_and_key_errors(self) -> None:
        with self.assertRaises(ValueError):
            gca.get_table("1.13c")
        with self.assertRaises(KeyError):
            gca.get_addr("1.14d", "no_such_symbol")


class TestMatchesExisting114bConsumers(unittest.TestCase):
    def test_matches_boot_probe_ctl_defines(self) -> None:
        text = BOOT_PROBE_C.read_text(encoding="utf-8")
        # Extract every #define CTL_* 0x...u in boot_probe.c, skipping host stack scratch constants.
        found: dict[str, int] = {}
        for m in re.finditer(r"^\s*#define\s+(CTL_[A-Z0-9_]+)\s+0x([0-9a-fA-F]+)u?\b", text, re.M):
            name, hexval = m.group(1), m.group(2)
            if name in ("CTL_SCRATCH", "CTL_SCRATCH_SPAN"):
                continue
            found[name] = int(hexval, 16)

        t14b = gca.get_table("1.14b")
        expected = {
            e.c_define: e.va
            for e in t14b.entries()
            if e.c_define is not None
        }
        self.assertEqual(found, expected, "boot_probe.c CTL_* defines drifted from 1.14b table")

        # Also verify emit_c_defines('1.14b') emits every single CTL_* macro with exact value
        # and puts CTL_VIEWPORT_Y before CTL_VIEWPORT_X.
        emitted = gca.emit_c_defines("1.14b", scope="boot_probe")
        emitted_map: dict[str, int] = {}
        for m in re.finditer(r"^#define\s+(CTL_[A-Z0-9_]+)\s+0x([0-9a-fA-F]+)u\b", emitted, re.M):
            emitted_map[m.group(1)] = int(m.group(2), 16)
        self.assertEqual(emitted_map, found)
        self.assertLess(emitted.index("CTL_VIEWPORT_Y"), emitted.index("CTL_VIEWPORT_X"))

    def test_matches_gamectl_114b_literals(self) -> None:
        text = GAMECTL_PY.read_text(encoding="utf-8")
        # Collect every executable guest VA literal passed to read/write/call/callf in gamectl.py.
        code_vas: set[int] = set()
        for line in text.splitlines():
            stripped = line.lstrip()
            if stripped.startswith("#"):
                continue
            for m in re.finditer(
                r'(?:read|write|callf?)\s+0x([0-9a-fA-F]{6,8})\b', line
            ):
                code_vas.add(int(m.group(1), 16))

        t14b = gca.get_table("1.14b")
        expected_gamectl_keys = {
            "always_run": 0x007986E8,
            "viewport_y": 0x0079D290,
            "mouse_x": 0x0079EB38,
            "get_mouse_y_offset": 0x004566F0,
            "click_mode_table": 0x0079A848,
            "click_map_blocked": 0x0079D2EC,
            "get_player_unit": 0x0045F5F0,
            "get_unit_x": 0x00456530,
            "get_unit_y": 0x00456560,
        }
        self.assertEqual(code_vas, set(expected_gamectl_keys.values()))
        for key, va in expected_gamectl_keys.items():
            self.assertEqual(t14b[key], va, f"gamectl.py literal mismatch for {key}")

    def test_matches_waypoint_drivers_114b_constants(self) -> None:
        t14b = gca.get_table("1.14b")

        wp_claim_consts = _extract_top_level_int_assigns(WP_CLAIM_PY)
        claim_map = {
            "GET_PLAYER_UNIT": "get_player_unit",
            "GET_UNIT_X": "get_unit_x",
            "GET_UNIT_Y": "get_unit_y",
            "QUEUE_ARM": "deferred_interact_arm",
            "QUEUE_DRAIN": "deferred_interact_drain",
            "VIEWPORT_Y": "viewport_y",
            "HOVER_STATE": "hover_state_block",
            "HASH_BASE": "client_unit_hash_base",
        }
        for const_name, key in claim_map.items():
            self.assertEqual(wp_claim_consts[const_name], t14b[key], f"wp_claim {const_name}")

        p53_text = WP_PROBE53_PY.read_text(encoding="utf-8")
        p53_vas = {
            int(m.group(1), 16)
            for m in re.finditer(r"callf\(0x([0-9a-fA-F]{6,8})\b", p53_text)
        }
        self.assertEqual(
            p53_vas,
            {
                t14b["get_player_unit"],
                t14b["deferred_interact_arm"],
                t14b["deferred_interact_drain"],
            },
        )

        cp_consts = _extract_top_level_int_assigns(WP_COLDPLAINS_PY)
        cp_map = {
            "GET_PLAYER_UNIT": "get_player_unit",
            "GET_UNIT_X": "get_unit_x",
            "GET_UNIT_Y": "get_unit_y",
            "QUEUE_ARM": "deferred_interact_arm",
            "QUEUE_DRAIN": "deferred_interact_drain",
            "VIEWPORT_Y": "viewport_y",
            "HOVER_STATE": "hover_state_block",
            "HASH_BASE": "client_unit_hash_base",
            "ALWAYSRUN": "always_run",
            "PPLAYER_GLOBAL": "player_unit_ptr",
            "GAME_SLOT_TABLE": "server_game_slot_table",
            "GAME_REGISTRY": "server_game_registry_ptr",
        }
        for const_name, key in cp_map.items():
            self.assertEqual(cp_consts[const_name], t14b[key], f"wp_coldplains {const_name}")


@unittest.skipUnless(
    GAME_114D_PATH.is_file(),
    f"1.14d binary absent ({GAME_114D_PATH}); skipping live PE section checks",
)
class Test114dPESections(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.pe = _parse_pe(GAME_114D_PATH)

    def test_identity_matches_pe_header(self) -> None:
        ident = gca.IDENTITY_114D
        self.assertEqual(self.pe["sha256"], ident.sha256)
        self.assertEqual(self.pe["size_bytes"], ident.size_bytes)
        self.assertEqual(self.pe["image_base"], ident.image_base)
        self.assertEqual(self.pe["entry_va"], ident.entry_va)
        self.assertEqual(self.pe["size_of_image"], ident.size_of_image)
        self.assertEqual(gca.get_addr("1.14d", "process_entry"), self.pe["entry_va"])

        sections: dict[str, dict[str, int]] = self.pe["sections"]  # type: ignore[assignment]
        for sname, (lo, hi) in ident.sections.items():
            self.assertIn(sname, sections)
            self.assertEqual(sections[sname]["va_start"], lo, f"{sname} va_start")
            self.assertEqual(sections[sname]["va_end"], hi, f"{sname} va_end")

    def test_every_114d_va_in_expected_pe_section(self) -> None:
        sections: dict[str, dict[str, int]] = self.pe["sections"]  # type: ignore[assignment]
        t14d = gca.get_table("1.14d")
        for entry in t14d.entries(include_unverified=True):
            sec = sections[entry.section]
            self.assertTrue(
                sec["va_start"] <= entry.va < sec["va_end"],
                f"{entry.key} (0x{entry.va:08x}) outside {entry.section} "
                f"[0x{sec['va_start']:08x}, 0x{sec['va_end']:08x})",
            )

    def test_114d_server_unit_hash_offsets_table_values(self) -> None:
        sections: dict[str, dict[str, int]] = self.pe["sections"]  # type: ignore[assignment]
        rdata = sections[".rdata"]
        va = gca.get_addr("1.14d", "server_unit_hash_offsets")
        file_off = rdata["raw_ptr"] + (va - rdata["va_start"])
        data: bytes = self.pe["data"]  # type: ignore[assignment]
        offsets = struct.unpack_from("<5I", data, file_off)
        self.assertEqual(offsets, (0x1120, 0x1320, 0x1520, 0x1920, 0x1720))


class TestCLIAndEmitters(unittest.TestCase):
    def test_cli_formats(self) -> None:
        for fmt in ("table", "json", "c-defines", "c-dual"):
            buf = io.StringIO()
            with redirect_stdout(buf):
                rc = gca.main(["--version", "1.14d", "--format", fmt])
            self.assertEqual(rc, 0)
            out = buf.getvalue()
            self.assertTrue(out.strip(), f"empty output for --format {fmt}")
            if fmt == "json":
                parsed = json.loads(out)
                self.assertEqual(parsed["version"], "1.14d")
                self.assertEqual(len(parsed["entries"]), len(gca.get_table("1.14d")))
            elif fmt == "c-dual":
                self.assertIn("#ifdef D2R_GAME_114D", out)
                self.assertIn("0x00462d00u", out)
                self.assertIn("0x0045e4a0u", out)


if __name__ == "__main__":
    unittest.main()
