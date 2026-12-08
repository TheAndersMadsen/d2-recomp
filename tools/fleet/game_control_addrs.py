#!/usr/bin/env python3
"""Versioned Diablo II LoD game-control address tables (1.14b and 1.14d).

Single source of truth for virtual addresses consumed by host probes
(platform/host/boot_probe.c CTL_* defines) and fleet drivers
(tools/fleet/gamectl.py, wp_claim.py, wp_probe53.py, wp_coldplains.py).

Every 1.14d entry in this module was derived and body-verified against the
analyzed 1.14d Game.exe (SHA-256 631066c1...) in read-only Ghidra MCP.
Entries with status RULE-CANDIDATE are refused by default unless the caller
explicitly opts in with allow_unverified=True (see docs/fleet/GAME_CONTROL_API_114D.md).

Stdlib-only.
"""

from __future__ import annotations

import argparse
import json
import sys
from dataclasses import dataclass
from typing import Iterable

SUPPORTED_VERSIONS: tuple[str, ...] = ("1.14b", "1.14d")

STATUS_KNOWN = "KNOWN"
STATUS_BODY_VERIFIED = "BODY-VERIFIED"
STATUS_LIVE_VERIFIED = "LIVE-VERIFIED"
STATUS_RULE_CANDIDATE = "RULE-CANDIDATE"

TRUSTED_STATUSES: frozenset[str] = frozenset(
    {STATUS_KNOWN, STATUS_BODY_VERIFIED, STATUS_LIVE_VERIFIED}
)
VALID_STATUSES: frozenset[str] = TRUSTED_STATUSES | frozenset({STATUS_RULE_CANDIDATE})

KIND_CODE = "code"
KIND_DATA = "data"
KIND_RDATA = "rdata"
VALID_KINDS: frozenset[str] = frozenset({KIND_CODE, KIND_DATA, KIND_RDATA})
KIND_TO_SECTION: dict[str, str] = {
    KIND_CODE: ".text",
    KIND_DATA: ".data",
    KIND_RDATA: ".rdata",
}

# Boot-probe CTL_* emission order (Y before X per the Y-first viewport lesson, R8).
BOOT_PROBE_CTL_KEYS: tuple[str, ...] = (
    "click_map",
    "map_to_abs_screen",
    "viewport_y",
    "viewport_x",
    "mouse_x",
    "mouse_y",
    "always_run",
)


class UnverifiedAddressError(ValueError):
    """Raised when looking up an address whose status is not trusted."""


@dataclass(frozen=True)
class BinaryIdentity:
    version: str
    sha256: str
    md5: str
    size_bytes: int
    image_base: int
    entry_va: int
    size_of_image: int
    sections: dict[str, tuple[int, int]]  # section name -> [va_start, va_end)


@dataclass(frozen=True)
class AddrEntry:
    key: str
    va: int
    kind: str
    status: str
    symbol: str
    group: str
    evidence: str
    callconv: str | None = None
    c_define: str | None = None

    def __post_init__(self) -> None:
        if self.kind not in VALID_KINDS:
            raise ValueError(f"invalid kind {self.kind!r} for {self.key!r}")
        if self.status not in VALID_STATUSES:
            raise ValueError(f"invalid status {self.status!r} for {self.key!r}")
        if not (0 <= self.va <= 0xFFFFFFFF):
            raise ValueError(f"VA out of 32-bit range for {self.key!r}: {self.va:#x}")

    @property
    def is_trusted(self) -> bool:
        return self.status in TRUSTED_STATUSES

    @property
    def section(self) -> str:
        return KIND_TO_SECTION[self.kind]

    def to_dict(self) -> dict[str, object]:
        return {
            "key": self.key,
            "va": f"0x{self.va:08x}",
            "va_int": self.va,
            "kind": self.kind,
            "section": self.section,
            "status": self.status,
            "trusted": self.is_trusted,
            "symbol": self.symbol,
            "group": self.group,
            "callconv": self.callconv,
            "c_define": self.c_define,
            "evidence": self.evidence,
        }


class AddressTable:
    """Versioned table of game-control VAs with mandatory status enforcement."""

    def __init__(self, identity: BinaryIdentity, entries: Iterable[AddrEntry]) -> None:
        self.identity = identity
        by_key: dict[str, AddrEntry] = {}
        seen_vas: dict[int, str] = {}
        for entry in entries:
            if entry.key in by_key:
                raise ValueError(f"duplicate key {entry.key!r} in {identity.version}")
            if entry.va in seen_vas:
                raise ValueError(
                    f"duplicate VA 0x{entry.va:08x} for {entry.key!r} and "
                    f"{seen_vas[entry.va]!r} in {identity.version}"
                )
            by_key[entry.key] = entry
            seen_vas[entry.va] = entry.key
        self._entries = by_key

    @property
    def version(self) -> str:
        return self.identity.version

    def keys(self) -> tuple[str, ...]:
        return tuple(self._entries.keys())

    def __len__(self) -> int:
        return len(self._entries)

    def __contains__(self, key: object) -> bool:
        return key in self._entries

    def get_entry(self, key: str, *, allow_unverified: bool = False) -> AddrEntry:
        try:
            entry = self._entries[key]
        except KeyError as exc:
            raise KeyError(f"unknown address key {key!r} for {self.version}") from exc
        if not allow_unverified and not entry.is_trusted:
            raise UnverifiedAddressError(
                f"refusing unverified address {key!r} (0x{entry.va:08x}, "
                f"status={entry.status}) in {self.version}; pass "
                "allow_unverified=True only for exploratory verification"
            )
        return entry

    def get(self, key: str, *, allow_unverified: bool = False) -> int:
        return self.get_entry(key, allow_unverified=allow_unverified).va

    def __getitem__(self, key: str) -> int:
        return self.get(key, allow_unverified=False)

    def entries(
        self,
        *,
        include_unverified: bool = False,
        kind: str | None = None,
        group: str | None = None,
    ) -> tuple[AddrEntry, ...]:
        if kind is not None and kind not in VALID_KINDS:
            raise ValueError(f"invalid kind filter {kind!r}")
        out = []
        for entry in self._entries.values():
            if not include_unverified and not entry.is_trusted:
                continue
            if kind is not None and entry.kind != kind:
                continue
            if group is not None and entry.group != group:
                continue
            out.append(entry)
        return tuple(out)

    def emit_c_defines(
        self,
        *,
        scope: str = "boot_probe",
        prefix: str = "CTL_",
        allow_unverified: bool = False,
    ) -> str:
        """Emit C #define lines for boot_probe.c or full-table host builds."""
        if scope == "boot_probe":
            selected = [
                self.get_entry(k, allow_unverified=allow_unverified)
                for k in BOOT_PROBE_CTL_KEYS
            ]
        elif scope == "all":
            selected = [
                self.get_entry(k, allow_unverified=allow_unverified)
                for k in self._entries
            ]
        else:
            raise ValueError(f"invalid scope {scope!r}; expected 'boot_probe' or 'all'")

        lines = [
            f"/* Generated by tools/fleet/game_control_addrs.py for LoD {self.version} "
            f"(Game.exe {self.identity.sha256[:8]}...) */",
            f"/* Viewport memory order: +0 = ViewportY, +4 = ViewportX (Y FIRST). */",
        ]
        width = 0
        rows: list[tuple[str, AddrEntry]] = []
        for entry in selected:
            if scope == "boot_probe" and entry.c_define is not None:
                macro = entry.c_define
                if prefix != "CTL_" and macro.startswith("CTL_"):
                    macro = prefix + macro[4:]
            else:
                macro = f"{prefix}{entry.key.upper()}"
            width = max(width, len(macro))
            rows.append((macro, entry))

        for macro, entry in rows:
            note = f" /* {entry.symbol} [{entry.status}] */"
            if entry.key == "viewport_y":
                note = f" /* {entry.symbol} (Y FIRST in memory: +0=Y, +4=X) [{entry.status}] */"
            lines.append(f"#define {macro.ljust(width)} 0x{entry.va:08x}u{note}")
        return "\n".join(lines) + "\n"

    def to_dict(self, *, include_unverified: bool = True) -> dict[str, object]:
        return {
            "version": self.version,
            "identity": {
                "sha256": self.identity.sha256,
                "md5": self.identity.md5,
                "size_bytes": self.identity.size_bytes,
                "image_base": f"0x{self.identity.image_base:08x}",
                "entry_va": f"0x{self.identity.entry_va:08x}",
                "size_of_image": f"0x{self.identity.size_of_image:08x}",
                "sections": {
                    name: [f"0x{lo:08x}", f"0x{hi:08x}"]
                    for name, (lo, hi) in self.identity.sections.items()
                },
            },
            "entries": {
                e.key: e.to_dict()
                for e in self.entries(include_unverified=include_unverified)
            },
        }


# Structural offsets verified identical across LoD 1.14b and LoD 1.14d bodies.
STRUCT_OFFSETS: dict[str, dict[str, int]] = {
    "unit_any": {
        "type": 0x00,
        "classid": 0x04,
        "unit_id": 0x0C,
        "mode": 0x10,
        "client_struct": 0x14,
        "path": 0x2C,
        "statlist": 0x5C,
        "flags": 0xC4,       # bit 1 (0x02) = operable
        "flags2": 0xC8,      # bit 7 (0x80) = selectable
        "hash_next": 0xE4,
    },
    "path": {
        "dyn_x_u16": 0x02,
        "dyn_y_u16": 0x06,
        "static_x_u32": 0x0C,
        "static_y_u32": 0x10,
    },
    "deferred_interact_queue": {
        "base_in_client": 0x150,
        "queued": 0x150,
        "kind": 0x154,       # 0x13 = interact-with-unit
        "unit_type": 0x158,  # 2 = object
        "unit_id": 0x15C,
    },
    "hover_state_block": {
        "unit_id": 0x00,
        "unit_type": 0x14,
        "active_flag": 0x1C,
        "lock_flag": 0x20,
    },
    "object_class_desc": {
        "array_ptr": 0x00,
        "count": 0x04,
        "stride": 0x1C0,
    },
    "statlist": {
        "flags": 0x10,       # bit 0x80000000 = extended (full array)
        "base_array": 0x24,  # {ptr, u16 count}
        "full_array": 0x48,  # {ptr, u16 count}
        "record_stride": 0x08,
    },
    "game_registry": {
        "hash_table": 0x1C,
        "hash_mask": 0x24,
        "critsec": 0x50,
        "bucket_stride": 0x0C,
        "game_critsec_off": 0x18,
    },
    "server_unit_hash": {
        "type0_player": 0x1120,
        "type1_monster": 0x1320,
        "type2_object": 0x1520,
        "type3_item": 0x1920,
        "type4_tile": 0x1720,
        "type5_direct": 0x1B20,
        "buckets_per_type": 0x80,
    },
}


IDENTITY_114B = BinaryIdentity(
    version="1.14b",
    sha256="0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178",
    md5="32731819241e947dbf9d9eb7d74cc71c",
    size_bytes=3590120,
    image_base=0x00400000,
    entry_va=0x006854F2,
    size_of_image=0x005A6000,
    sections={
        ".text": (0x00401000, 0x006CC8F1),
        ".rdata": (0x006CD000, 0x00706000),
        ".data": (0x00706000, 0x00983440),
    },
)

IDENTITY_114D = BinaryIdentity(
    version="1.14d",
    sha256="631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf",
    md5="2b3600c10ee0d6387675a2f6cf0ebed2",
    size_bytes=3618792,
    image_base=0x00400000,
    entry_va=0x00682985,
    size_of_image=0x005BA000,
    sections={
        ".text": (0x00401000, 0x006CB5A1),
        ".rdata": (0x006CC000, 0x00704A10),
        ".data": (0x00705000, 0x00994CA4),
        ".rsrc": (0x00995000, 0x00996988),
        ".reloc": (0x00997000, 0x009B94FE),
    },
)


_ENTRIES_114B: tuple[AddrEntry, ...] = (
    # --- Core click / coordinate / viewport / unit functions ---
    AddrEntry(
        key="click_map",
        va=0x0045E4A0,
        kind=KIND_CODE,
        status=STATUS_LIVE_VERIFIED,
        symbol="D2CLIENT_ClickMap",
        group="core",
        callconv="__fastcall(flag ECX, x EDX, y, type) RET 8",
        c_define="CTL_CLICKMAP",
        evidence="Pinned 1.14b Game.exe (/Game.exe-11e940); 6-case click dispatcher, runs 28-31",
    ),
    AddrEntry(
        key="click_map_adjust_coords",
        va=0x00456730,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_ClickMapAdjustCoords",
        group="core",
        callconv="__fastcall(int *px ECX, int *py EDX)",
        evidence="Called first inside ClickMap 0x45e4a0; adds ViewportY and ViewportX-cameraZ, calls AbsScreenToMap",
    ),
    AddrEntry(
        key="map_to_abs_screen",
        va=0x006446C0,
        kind=KIND_CODE,
        status=STATUS_LIVE_VERIFIED,
        symbol="D2COMMON_MapToAbsScreen",
        group="core",
        callconv="__stdcall(int *px, int *py) RET 8",
        c_define="CTL_MAPTOABSSCREEN",
        evidence="Body x'=(x-y)*16, y'=(x+y)*8; live-verified walkto runs 35-80",
    ),
    AddrEntry(
        key="abs_screen_to_map",
        va=0x00644960,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_AbsScreenToMap",
        group="core",
        callconv="__stdcall(int *px, int *py) RET 8",
        evidence="Called by 0x456730; body x'=(2*y+x)>>5, y'=(2*y-x)>>5",
    ),
    AddrEntry(
        key="get_mouse_x_offset",
        va=0x00456700,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetMouseXOffset",
        group="core",
        callconv="no-arg RET -> EAX",
        evidence="Returns ViewportX (0x79d294) - cameraZ (0x79d29c)",
    ),
    AddrEntry(
        key="get_mouse_y_offset",
        va=0x004566F0,
        kind=KIND_CODE,
        status=STATUS_LIVE_VERIFIED,
        symbol="D2CLIENT_GetMouseYOffset",
        group="core",
        callconv="no-arg RET -> EAX",
        evidence="Returns ViewportY (0x79d290); live-verified gamectl --demo",
    ),
    AddrEntry(
        key="get_player_unit_internal",
        va=0x0045F5E0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetPlayerUnit_Internal",
        group="core",
        callconv="no-arg RET -> EAX",
        evidence="Returns pPlayerUnit (0x79eaf8); called by ClickMap, frame loop, ticker, far-interact",
    ),
    AddrEntry(
        key="get_player_unit",
        va=0x0045F5F0,
        kind=KIND_CODE,
        status=STATUS_LIVE_VERIFIED,
        symbol="D2CLIENT_GetPlayerUnit",
        group="core",
        callconv="no-arg RET -> EAX",
        evidence="Returns pPlayerUnit (0x79eaf8); live-verified runs 35-80",
    ),
    AddrEntry(
        key="get_unit_x",
        va=0x00456530,
        kind=KIND_CODE,
        status=STATUS_LIVE_VERIFIED,
        symbol="D2CLIENT_GetUnitX",
        group="core",
        callconv="__fastcall(UnitAny *pUnit ECX)",
        evidence="Reads path+0x0c (static types 2/4/5) or dynamic getter 0x649c80 (path+2); runs 35-80",
    ),
    AddrEntry(
        key="get_unit_y",
        va=0x00456560,
        kind=KIND_CODE,
        status=STATUS_LIVE_VERIFIED,
        symbol="D2CLIENT_GetUnitY",
        group="core",
        callconv="__fastcall(UnitAny *pUnit ECX)",
        evidence="Reads path+0x10 (static types 2/4/5) or dynamic getter 0x649cb0 (path+6); runs 35-80",
    ),
    AddrEntry(
        key="get_unit_by_type_and_id",
        va=0x0045F190,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetUnitByTypeAndId",
        group="core",
        callconv="__fastcall(uint32 id ECX, uint32 type EDX)",
        evidence="Walks client unit hash 0x79def8, bucket (id&0x7f)+type*0x80; called by drainer & hover",
    ),
    # --- Interact queue, frame loop, click-mode, hover, object descriptors ---
    AddrEntry(
        key="deferred_interact_arm",
        va=0x0045BF40,
        kind=KIND_CODE,
        status=STATUS_LIVE_VERIFIED,
        symbol="D2CLIENT_DeferredInteractArm",
        group="interact",
        callconv="__fastcall(kind ECX, pPlayer EDX, type, uid) RET 8",
        evidence="Writes {1,kind,type,uid} to *(pPlayer+0x14)+0x150..0x15c; live-verified runs 50-54",
    ),
    AddrEntry(
        key="deferred_interact_drain",
        va=0x0047D470,
        kind=KIND_CODE,
        status=STATUS_LIVE_VERIFIED,
        symbol="D2CLIENT_DeferredInteractDrain",
        group="interact",
        callconv="__fastcall(pPlayer ECX)",
        evidence="Drains client+0x150..0x15c, resolves unit via 0x45f190, dispatches type 2 to 0x47d410",
    ),
    AddrEntry(
        key="unit_mode_ticker",
        va=0x0045EB90,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_UnitModeTicker",
        group="interact",
        callconv="__fastcall(UnitAny *pUnit ECX)",
        evidence="Called from 0x47c640 case 0; re-arms client+0x150 during interact walk",
    ),
    AddrEntry(
        key="frame_loop",
        va=0x0044A6D0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_FrameLoop",
        group="interact",
        callconv="no-arg RET -> EAX",
        evidence="Main client tick loop; calls drainer 0x47d470 (at 0x44a855), server loop 0x52d660, clearer 0x45e0c0",
    ),
    AddrEntry(
        key="frame_loop_drain_callsite",
        va=0x0044A855,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_FrameLoop_DrainCallSite",
        group="interact",
        callconv="call site inside frame_loop",
        evidence="CALL 0x0047d470 inside 0x44a6d0",
    ),
    AddrEntry(
        key="get_click_mode",
        va=0x0044EEF0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetClickMode",
        group="interact",
        callconv="__fastcall(uint32 flag ECX)",
        evidence="Bounds-checks flag <= 0x25 and returns click_mode_table[flag] (0x79a848)",
    ),
    AddrEntry(
        key="clear_click_map_blocked",
        va=0x0045E0C0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_ClearClickMapBlocked",
        group="interact",
        callconv="no-arg RET",
        evidence="Clears ClickMap blocked-flag (0x79d2ec = 0) once per frame from 0x44a6d0",
    ),
    AddrEntry(
        key="hover_set_unit",
        va=0x00462620,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_HoverSetUnit",
        group="interact",
        callconv="custom(UnitAny *pUnit EAX)",
        evidence="Writes hover identity block 0x79eb00 (+0x00 id, +0x14 type, +0x1c active)",
    ),
    AddrEntry(
        key="hover_update_cursor",
        va=0x00462960,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_HoverUpdateCursor",
        group="interact",
        callconv="custom(EAX, ESI)",
        evidence="Reads mouse getters 0x463f50/0x463f60 and calls hover_set_unit 0x462620",
    ),
    AddrEntry(
        key="far_interact_dispatch",
        va=0x0045D520,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_FarInteractDispatch",
        group="interact",
        callconv="custom(ctx EAX, stack type, uid)",
        evidence="6-case unit-type far-interact dispatcher; calls 0x642220, 0x45d4c0, 0x45bf40",
    ),
    AddrEntry(
        key="far_interact_is_queued",
        va=0x0045D4C0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_FarInteractIsQueued",
        group="interact",
        callconv="cdecl/stdcall(type, uid)",
        evidence="Checks if client+0x154..0x15c already matches {0x13, type, uid}",
    ),
    AddrEntry(
        key="interact_exec_object_gate",
        va=0x0047D410,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_InteractExecObjectGate",
        group="interact",
        callconv="custom(unit EAX, kind ESI, stack pPlayer, type)",
        evidence="Called by drainer 0x47d470 for type 2; gates on unit+0xc4 bit 1 (operable), calls 0x47d110",
    ),
    AddrEntry(
        key="interact_exec_send",
        va=0x0047D110,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_InteractExecSend",
        group="interact",
        callconv="custom(pPlayer EAX, uid EBX, stack kind, type)",
        evidence="Called by 0x47d410; executes interact send and clears/re-arms client+0x150..0x15c",
    ),
    AddrEntry(
        key="get_object_class_desc",
        va=0x00642220,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_GetObjectClassDesc",
        group="interact",
        callconv="stdcall(int classId)",
        evidence="Bounds-checks against *(0x9654b4) and returns *(0x9654b0) + classId * 0x1c0",
    ),
    # --- Statlist getters ---
    AddrEntry(
        key="statlist_get_stat_inner",
        va=0x006251D0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_StatListGetStatInner",
        group="statlist",
        callconv="custom(statlist EBX, stack desc)",
        evidence="Selects full (+0x48) vs base (+0x24) via flags+0x10 bit 31; calls bsearch 0x624e10",
    ),
    AddrEntry(
        key="get_unit_stat",
        va=0x006256E0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_GetUnitStat",
        group="statlist",
        callconv="stdcall(UnitAny *pUnit, int statId, int layer)",
        evidence="Reads *(pUnit+0x5c) statlist, indexes ItemStatCost stride 0x144, calls 0x6251d0",
    ),
    AddrEntry(
        key="statlist_bsearch",
        va=0x00624E10,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_StatListBSearch",
        group="statlist",
        callconv="custom(array_hdr EAX, packed_key EDI)",
        evidence="Binary-searches sorted 8-byte {key,val} records with 16-bit count at hdr+4",
    ),
    # --- CRT / boot entry ---
    AddrEntry(
        key="process_entry",
        va=0x006854F2,
        kind=KIND_CODE,
        status=STATUS_KNOWN,
        symbol="entry",
        group="crt",
        callconv="PE AddressOfEntryPoint",
        evidence="1.14b PE header RVA 0x2854f2 + base 0x400000; calls ___security_init_cookie + ___tmainCRTStartup",
    ),
    AddrEntry(
        key="security_init_cookie",
        va=0x0068E662,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="___security_init_cookie",
        group="crt",
        callconv="__cdecl(void)",
        evidence="VS2005 CRT cookie initializer called first from entry 0x6854f2",
    ),
    # --- Server-unit registry / Game hash chain (wp_coldplains.py v21+) ---
    AddrEntry(
        key="server_game_loop",
        va=0x0052D660,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2GAME_LoopGames",
        group="server_unit",
        callconv="stdcall/cdecl(int flag)",
        evidence="Called from frame loop 0x44a6d0; iterates GAME_SLOT_TABLE 0x87ad78..0x87bd77, calls 0x52c290",
    ),
    AddrEntry(
        key="server_lock_game_by_handle",
        va=0x0052C290,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2GAME_LockGameByHandle",
        group="server_unit",
        callconv="__fastcall(uint32 handle ECX)",
        evidence="Loads GAME_REGISTRY *(0x87bd78), enters critsec +0x50, calls 0x52c090(this=reg, handle)",
    ),
    AddrEntry(
        key="server_registry_find_handle",
        va=0x0052C090,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2GAME_RegistryFindByHandle",
        group="server_unit",
        callconv="__thiscall(void *reg ECX, uint32 handle) RET 8",
        evidence="Hashes handle & *(reg+0x24) into 12-byte buckets at *(reg+0x1c); node+0 == handle is Game*",
    ),
    AddrEntry(
        key="server_get_unit_by_type_and_id",
        va=0x00550FC0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2GAME_GetUnitByTypeAndId",
        group="server_unit",
        callconv="__fastcall(Game *pGame ECX, uint32 type EDX, uint32 uid) RET 4",
        evidence="Walks per-Game hash pGame + hashOffset[type] (0x6e23d8) + (uid&0x7f)*4; +0xc id, +0xe4 next",
    ),
    # --- Data globals (.data) & read-only tables (.rdata) ---
    AddrEntry(
        key="viewport_y",
        va=0x0079D290,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="ViewportY",
        group="core",
        c_define="CTL_VIEWPORT_Y",
        evidence="Y FIRST in memory (+0=Y, +4=X); read by 0x4566f0 & 0x456730; live-verified runs 35-80",
    ),
    AddrEntry(
        key="viewport_x",
        va=0x0079D294,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="ViewportX",
        group="core",
        c_define="CTL_VIEWPORT_X",
        evidence="Read by 0x456700 & 0x456730; live-verified runs 35-80",
    ),
    AddrEntry(
        key="camera_z",
        va=0x0079D29C,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="CameraZ",
        group="core",
        evidence="Subtracted from ViewportX in 0x456700 & 0x456730",
    ),
    AddrEntry(
        key="mouse_x",
        va=0x0079EB38,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="MouseX",
        group="core",
        c_define="CTL_MOUSE_X",
        evidence="IngameMousePositionX; read by 0x463f50; mir + live-verified runs 28-40",
    ),
    AddrEntry(
        key="mouse_y",
        va=0x0079EB34,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="MouseY",
        group="core",
        c_define="CTL_MOUSE_Y",
        evidence="IngameMousePositionY; read by 0x463f60; mir + live-verified runs 28-40",
    ),
    AddrEntry(
        key="always_run",
        va=0x007986E8,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="AlwaysRun",
        group="core",
        c_define="CTL_ALWAYS_RUN",
        evidence="Options run/walk toggle; written by 0x447330, read by 0x447340/0x447370/0x447750; live-verified",
    ),
    AddrEntry(
        key="click_map_blocked",
        va=0x0079D2EC,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="ClickMapBlocked",
        group="interact",
        evidence="ClickMap guard flag (0x45e4a0 sets, 0x45e0c0 clears per frame); live-verified runs 28-31",
    ),
    AddrEntry(
        key="player_unit_ptr",
        va=0x0079EAF8,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="pPlayerUnit",
        group="core",
        evidence="Backing global of GetPlayerUnit 0x45f5e0/0x45f5f0; live-verified runs 35-80",
    ),
    AddrEntry(
        key="click_mode_table",
        va=0x0079A848,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="ClickModeTable",
        group="interact",
        evidence="Indexed by 0x44eef0; live-verified run31 (table[0]=1, table[1..5]=0)",
    ),
    AddrEntry(
        key="client_unit_hash_base",
        va=0x0079DEF8,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="ClientUnitHashBase",
        group="core",
        evidence="Base of 0x45f190 client unit hash (128 buckets/type); live-verified runs 44-80",
    ),
    AddrEntry(
        key="hover_state_block",
        va=0x0079EB00,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="HoverStateBlock",
        group="interact",
        evidence="Hover block (+0x00 id, +0x14 type, +0x1c active) written by 0x462620/0x462960; runs 42-80",
    ),
    AddrEntry(
        key="object_class_desc_array",
        va=0x009654B0,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="ObjectClassDescArray",
        group="interact",
        evidence="*(+0)=base ptr, *(+4)=count (573), stride 0x1c0; read by 0x642220; live-verified run41",
    ),
    AddrEntry(
        key="server_game_registry_obj",
        va=0x00798718,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="ServerGameRegistryObj",
        group="server_unit",
        evidence="Static registry object passed at 0x44718b to 0x529a80 (stored into 0x87bd78); run78",
    ),
    AddrEntry(
        key="server_game_slot_table",
        va=0x0087AD78,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="ServerGameSlotTable",
        group="server_unit",
        evidence="1024-dword active game handle table iterated by 0x52d660; live-verified runs 78-79",
    ),
    AddrEntry(
        key="server_game_registry_ptr",
        va=0x0087BD78,
        kind=KIND_DATA,
        status=STATUS_LIVE_VERIFIED,
        symbol="ServerGameRegistryPtr",
        group="server_unit",
        evidence="Pointer to registry object (0x798718 in SP) loaded by 0x52c290; live-verified runs 78-79",
    ),
    AddrEntry(
        key="server_unit_hash_offsets",
        va=0x006E23D8,
        kind=KIND_RDATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ServerUnitHashOffsets",
        group="server_unit",
        evidence="5-dword .rdata table {0x1120,0x1320,0x1520,0x1920,0x1720} indexed by 0x550fc0",
    ),
)


_ENTRIES_114D: tuple[AddrEntry, ...] = (
    # --- Core click / coordinate / viewport / unit functions ---
    AddrEntry(
        key="click_map",
        va=0x00462D00,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_ClickMap",
        group="core",
        callconv="__fastcall(flag ECX, x EDX, y, type) RET 8",
        c_define="CTL_CLICKMAP",
        evidence="Body-verified in /Game114d.exe-af0ea9 (matches KNOWN d2bs 0x462d00; +0x4860 vs 1.14b); calls 0x4538d0, 0x45aff0, 0x463dd0, 0x45adf0, 0x45ae20, 0x625480",
    ),
    AddrEntry(
        key="click_map_adjust_coords",
        va=0x0045AFF0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_ClickMapAdjustCoords",
        group="core",
        callconv="__fastcall(int *px ECX, int *py EDX)",
        evidence="Body-verified first coordinate callee of 0x462d00 (+0x48c0 vs 1.14b); reads 0x7a5208/0x7a520c/0x7a5214, calls 0x643510",
    ),
    AddrEntry(
        key="map_to_abs_screen",
        va=0x00643260,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_MapToAbsScreen",
        group="core",
        callconv="__stdcall(int *px, int *py) RET 8",
        c_define="CTL_MAPTOABSSCREEN",
        evidence="Body-verified in /Game114d.exe-af0ea9 (matches KNOWN d2bs 0x643260; -0x1460 vs 1.14b); identical x'=(x-y)*16, y'=(x+y)*8",
    ),
    AddrEntry(
        key="abs_screen_to_map",
        va=0x00643510,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_AbsScreenToMap",
        group="core",
        callconv="__stdcall(int *px, int *py) RET 8",
        evidence="Body-verified callee of 0x45aff0 (-0x1450 vs 1.14b); identical x'=(2*y+x)>>5, y'=(2*y-x)>>5",
    ),
    AddrEntry(
        key="get_mouse_x_offset",
        va=0x0045AFC0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetMouseXOffset",
        group="core",
        callconv="no-arg RET -> EAX",
        evidence="Body-verified in /Game114d.exe-af0ea9 (matches KNOWN d2bs 0x45afc0; +0x48c0 vs 1.14b); returns [0x7a520c]-[0x7a5214]",
    ),
    AddrEntry(
        key="get_mouse_y_offset",
        va=0x0045AFB0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetMouseYOffset",
        group="core",
        callconv="no-arg RET -> EAX",
        evidence="Body-verified in /Game114d.exe-af0ea9 (matches KNOWN d2bs 0x45afb0; +0x48c0 vs 1.14b); returns [0x7a5208]",
    ),
    AddrEntry(
        key="get_player_unit_internal",
        va=0x00463DD0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetPlayerUnit_Internal",
        group="core",
        callconv="no-arg RET -> EAX",
        evidence="Body-verified (+0x47f0 vs 1.14b); returns [0x7a6a70]; called by ClickMap 0x462d00, frame loop 0x44efa0, ticker 0x463390",
    ),
    AddrEntry(
        key="get_player_unit",
        va=0x00463DE0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetPlayerUnit",
        group="core",
        callconv="no-arg RET -> EAX",
        evidence="Body-verified twin (+0x47f0 vs 1.14b); returns [0x7a6a70], +0x10 after 0x463dd0 (44 xrefs)",
    ),
    AddrEntry(
        key="get_unit_x",
        va=0x0045ADF0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetUnitX",
        group="core",
        callconv="__fastcall(UnitAny *pUnit ECX)",
        evidence="Body-verified callee of 0x462d00 (+0x48c0 vs 1.14b); static path+0x0c or dynamic getter 0x6488c0 (path+2)",
    ),
    AddrEntry(
        key="get_unit_y",
        va=0x0045AE20,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetUnitY",
        group="core",
        callconv="__fastcall(UnitAny *pUnit ECX)",
        evidence="Body-verified callee of 0x462d00 (+0x48c0 vs 1.14b); static path+0x10 or dynamic getter 0x648900 (path+6)",
    ),
    AddrEntry(
        key="get_unit_by_type_and_id",
        va=0x00463990,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetUnitByTypeAndId",
        group="core",
        callconv="__fastcall(uint32 id ECX, uint32 type EDX)",
        evidence="Body-verified (+0x4800 vs 1.14b); indexes 0x7a5e70 + (type<<9) + (id&0x7f)*4 via shared walker 0x463940",
    ),
    # --- Interact queue, frame loop, click-mode, hover, object descriptors ---
    AddrEntry(
        key="deferred_interact_arm",
        va=0x00460780,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_DeferredInteractArm",
        group="interact",
        callconv="__fastcall(kind ECX, pPlayer EDX, type, uid) RET 8",
        evidence="Body+disassembly verified (+0x4840 vs 1.14b); called by 0x461dc0; writes {1,kind,type,uid} to client+0x150..0x15c",
    ),
    AddrEntry(
        key="deferred_interact_drain",
        va=0x00481600,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_DeferredInteractDrain",
        group="interact",
        callconv="__fastcall(pPlayer ECX)",
        evidence="Body-verified callee of frame loop 0x44efa0 at 0x44f126 (+0x4190 vs 1.14b); calls 0x463990 & 0x4815a0",
    ),
    AddrEntry(
        key="unit_mode_ticker",
        va=0x00463390,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_UnitModeTicker",
        group="interact",
        callconv="__fastcall(UnitAny *pUnit ECX)",
        evidence="Body-verified (+0x4800 vs 1.14b); called from 0x480810 case 0; re-arms client+0x150 when +0x154 != 0",
    ),
    AddrEntry(
        key="frame_loop",
        va=0x0044EFA0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_FrameLoop",
        group="interact",
        callconv="no-arg RET -> EAX",
        evidence="Body-verified (+0x48d0 vs 1.14b); calls drainer 0x481600 (0x44f126), server loop 0x52fc20, clearer 0x462920",
    ),
    AddrEntry(
        key="frame_loop_drain_callsite",
        va=0x0044F126,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_FrameLoop_DrainCallSite",
        group="interact",
        callconv="call site inside frame_loop",
        evidence="Disassembly-verified CALL 0x00481600 inside 0x44efa0 (+0x48d1 vs 1.14b)",
    ),
    AddrEntry(
        key="get_click_mode",
        va=0x004538D0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_GetClickMode",
        group="interact",
        callconv="__fastcall(uint32 flag ECX)",
        evidence="Body-verified first callee of ClickMap 0x462d00 (+0x49e0 vs 1.14b); reads click_mode_table 0x7a27c0",
    ),
    AddrEntry(
        key="clear_click_map_blocked",
        va=0x00462920,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_ClearClickMapBlocked",
        group="interact",
        callconv="no-arg RET",
        evidence="Body-verified (+0x4860 vs 1.14b); clears 0x7a5264 = 0; sole caller is frame loop 0x44efa0 (0x44f24c)",
    ),
    AddrEntry(
        key="hover_set_unit",
        va=0x00466DE0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_HoverSetUnit",
        group="interact",
        callconv="custom(UnitAny *pUnit EAX)",
        evidence="Body-verified (+0x47c0 vs 1.14b); writes hover block 0x7a6a78 (+0x00 id, +0x14 type, +0x1c active)",
    ),
    AddrEntry(
        key="hover_update_cursor",
        va=0x00467130,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_HoverUpdateCursor",
        group="interact",
        callconv="custom(EAX, ESI)",
        evidence="Body-verified (+0x47d0 vs 1.14b); reads mouse getters 0x468730/0x468740 and calls 0x466de0",
    ),
    AddrEntry(
        key="far_interact_dispatch",
        va=0x00461DC0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_FarInteractDispatch",
        group="interact",
        callconv="custom(ctx EAX, stack type, uid)",
        evidence="Body-verified (+0x48a0 vs 1.14b); called by 0x4625b0; calls 0x640e90, 0x461d60, 0x460780",
    ),
    AddrEntry(
        key="far_interact_is_queued",
        va=0x00461D60,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_FarInteractIsQueued",
        group="interact",
        callconv="cdecl/stdcall(type, uid)",
        evidence="Body-verified callee of 0x461dc0 (+0x48a0 vs 1.14b); matches client+0x154..0x15c against {0x13, type, uid}",
    ),
    AddrEntry(
        key="interact_exec_object_gate",
        va=0x004815A0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_InteractExecObjectGate",
        group="interact",
        callconv="custom(unit EAX, kind ESI, stack pPlayer, type)",
        evidence="Body-verified callee of drainer 0x481600 (+0x4190 vs 1.14b); gates on unit+0xc4 bit 1, calls 0x4812e0",
    ),
    AddrEntry(
        key="interact_exec_send",
        va=0x004812E0,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2CLIENT_InteractExecSend",
        group="interact",
        callconv="custom(pPlayer EAX, uid EBX, stack kind, type)",
        evidence="Body-verified callee of 0x4815a0 (+0x41d0 vs 1.14b); checks AlwaysRun flags 0x44bec0, clears/re-arms queue",
    ),
    AddrEntry(
        key="get_object_class_desc",
        va=0x00640E90,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_GetObjectClassDesc",
        group="interact",
        callconv="stdcall(int classId)",
        evidence="Body-verified callee of 0x461dc0 (-0x1390 vs 1.14b); reads 0x96d470 (base) & 0x96d474 (count), stride 0x1c0",
    ),
    # --- Statlist getters ---
    AddrEntry(
        key="statlist_get_stat_inner",
        va=0x00624F60,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_StatListGetStatInner",
        group="statlist",
        callconv="custom(statlist EBX, stack desc)",
        evidence="Body-verified callee of 0x625480 (-0x270 vs 1.14b); flags+0x10 bit 31 -> +0x48/+0x24; calls bsearch 0x624b90",
    ),
    AddrEntry(
        key="get_unit_stat",
        va=0x00625480,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_GetUnitStat",
        group="statlist",
        callconv="stdcall(UnitAny *pUnit, int statId, int layer)",
        evidence="Body-verified callee of ClickMap 0x462d00 (-0x260 vs 1.14b); checks *(pUnit+0x5c), calls 0x624f60",
    ),
    AddrEntry(
        key="statlist_bsearch",
        va=0x00624B90,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2COMMON_StatListBSearch",
        group="statlist",
        callconv="custom(array_hdr EAX, packed_key EDI)",
        evidence="Body-verified callee of 0x624f60 (-0x280 vs 1.14b); identical sorted 8-byte record binary search",
    ),
    # --- CRT / boot entry ---
    AddrEntry(
        key="process_entry",
        va=0x00682985,
        kind=KIND_CODE,
        status=STATUS_KNOWN,
        symbol="entry",
        group="crt",
        callconv="PE AddressOfEntryPoint",
        evidence="1.14d PE header RVA 0x282985 + base 0x400000 (-0x2b6d vs 1.14b); body-verified calling 0x68c8a5 + ___tmainCRTStartup",
    ),
    AddrEntry(
        key="security_init_cookie",
        va=0x0068C8A5,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="___security_init_cookie",
        group="crt",
        callconv="__cdecl(void)",
        evidence="Body-verified VS2005 single-match callee of entry 0x682985 (-0x1dbd vs 1.14b); initializes cookie 0x749de0",
    ),
    # --- Server-unit registry / Game hash chain (wp_coldplains.py v21+) ---
    AddrEntry(
        key="server_game_loop",
        va=0x0052FC20,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2GAME_LoopGames",
        group="server_unit",
        callconv="stdcall/cdecl(int flag)",
        evidence="Body-verified callee of frame loop 0x44efa0 (+0x25c0 vs 1.14b); iterates 0x882d38..0x883d37, calls 0x52e860 & 0x52d870",
    ),
    AddrEntry(
        key="server_lock_game_by_handle",
        va=0x0052E860,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2GAME_LockGameByHandle",
        group="server_unit",
        callconv="__fastcall(uint32 handle ECX)",
        evidence="Body+disassembly verified (+0x25d0 vs 1.14b); loads [0x883d38], enters +0x50 critsec, calls 0x52e650(this=reg, handle)",
    ),
    AddrEntry(
        key="server_registry_find_handle",
        va=0x0052E650,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2GAME_RegistryFindByHandle",
        group="server_unit",
        callconv="__thiscall(void *reg ECX, uint32 handle) RET 8",
        evidence="Body+disassembly verified (+0x25c0 vs 1.14b); identical +0x1c table / +0x24 mask / 12-byte bucket walk",
    ),
    AddrEntry(
        key="server_get_unit_by_type_and_id",
        va=0x00552F60,
        kind=KIND_CODE,
        status=STATUS_BODY_VERIFIED,
        symbol="D2GAME_GetUnitByTypeAndId",
        group="server_unit",
        callconv="__fastcall(Game *pGame ECX, uint32 type EDX, uint32 uid) RET 4",
        evidence="Body+disassembly verified (+0x1fa0 vs 1.14b); uses 0x6e10e0 offset table, +0xc id, +0xe4 next",
    ),
    # --- Data globals (.data) & read-only tables (.rdata) ---
    AddrEntry(
        key="viewport_y",
        va=0x007A5208,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ViewportY",
        group="core",
        c_define="CTL_VIEWPORT_Y",
        evidence="Body-verified in 0x45afb0 & 0x45aff0 (matches KNOWN d2bs 0x7a5208; +0x7f78); Y FIRST in memory (+0=Y, +4=X)",
    ),
    AddrEntry(
        key="viewport_x",
        va=0x007A520C,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ViewportX",
        group="core",
        c_define="CTL_VIEWPORT_X",
        evidence="Body-verified in 0x45afc0 & 0x45aff0 (matches KNOWN d2bs 0x7a520c; +0x7f78)",
    ),
    AddrEntry(
        key="camera_z",
        va=0x007A5214,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="CameraZ",
        group="core",
        evidence="Body-verified in 0x45afc0 & 0x45aff0 (+0x7f78): ViewportX (0x7a520c) - CameraZ (0x7a5214)",
    ),
    AddrEntry(
        key="mouse_x",
        va=0x007A6AB0,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="MouseX",
        group="core",
        c_define="CTL_MOUSE_X",
        evidence="Body-verified in 0x468730 (called by hover 0x467130 & click 0x44c2c0; matches KNOWN mir/d2bs 0x7a6ab0; +0x7f78)",
    ),
    AddrEntry(
        key="mouse_y",
        va=0x007A6AAC,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="MouseY",
        group="core",
        c_define="CTL_MOUSE_Y",
        evidence="Body-verified in 0x468740 (called by hover 0x467130 & click 0x44c2c0; matches KNOWN mir/d2bs 0x7a6aac; +0x7f78)",
    ),
    AddrEntry(
        key="always_run",
        va=0x007A0660,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="AlwaysRun",
        group="core",
        c_define="CTL_ALWAYS_RUN",
        evidence="Body-verified in 0x44be80/0x44be90/0x44bec0/0x44c2c0 (matches KNOWN d2bs 0x7a0660; +0x7f78)",
    ),
    AddrEntry(
        key="click_map_blocked",
        va=0x007A5264,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ClickMapBlocked",
        group="interact",
        evidence="Body-verified in ClickMap 0x462d00 & clearer 0x462920 (matches KNOWN anchor 0x7a5264; +0x7f78)",
    ),
    AddrEntry(
        key="player_unit_ptr",
        va=0x007A6A70,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="pPlayerUnit",
        group="core",
        evidence="Body-verified in 0x463dd0/0x463de0/0x463df0 (matches KNOWN d2bs 0x7a6a70; +0x7f78)",
    ),
    AddrEntry(
        key="click_mode_table",
        va=0x007A27C0,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ClickModeTable",
        group="interact",
        evidence="Body-verified in 0x4538d0 (+0x7f78): bounds <= 0x25, returns (&DAT_007a27c0)[flag]",
    ),
    AddrEntry(
        key="client_unit_hash_base",
        va=0x007A5E70,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ClientUnitHashBase",
        group="core",
        evidence="Body-verified in 0x463990 (+0x7f78 from 0x79def8; corrects stage-1/2 arithmetic typo 0x7a6e70)",
    ),
    AddrEntry(
        key="hover_state_block",
        va=0x007A6A78,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="HoverStateBlock",
        group="interact",
        evidence="Body-verified in 0x466de0/0x467130 (+0x7f78): +0x00 id (0x7a6a78), +0x14 type (0x7a6a8c), +0x1c active (0x7a6a94)",
    ),
    AddrEntry(
        key="object_class_desc_array",
        va=0x0096D470,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ObjectClassDescArray",
        group="interact",
        evidence="Body-verified in 0x640e90 (+0x7fc0 from 0x9654b0, NOT +0x7f78! overrides rule candidate 0x96d428); count at 0x96d474",
    ),
    AddrEntry(
        key="server_game_registry_obj",
        va=0x007A0690,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ServerGameRegistryObj",
        group="server_unit",
        evidence="Body-verified at 0x44bcdb (+0x7f78 from 0x798718): pushed to 0x52c0a0 to populate 0x883d38",
    ),
    AddrEntry(
        key="server_game_slot_table",
        va=0x00882D38,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ServerGameSlotTable",
        group="server_unit",
        evidence="Body-verified in 0x52fc20 (+0x7fc0 from 0x87ad78, NOT +0x7f78!): 1024-dword handle slots 0x882d38..0x883d37",
    ),
    AddrEntry(
        key="server_game_registry_ptr",
        va=0x00883D38,
        kind=KIND_DATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ServerGameRegistryPtr",
        group="server_unit",
        evidence="Body-verified in 0x52e860 & 0x52c0a0 (+0x7fc0 from 0x87bd78, NOT +0x7f78!): holds ptr to 0x7a0690 in SP",
    ),
    AddrEntry(
        key="server_unit_hash_offsets",
        va=0x006E10E0,
        kind=KIND_RDATA,
        status=STATUS_BODY_VERIFIED,
        symbol="ServerUnitHashOffsets",
        group="server_unit",
        evidence="Body+bytes verified in 0x552f60 (-0x12f8 .rdata shift from 0x6e23d8): identical {0x1120,0x1320,0x1520,0x1920,0x1720}",
    ),
)


TABLES: dict[str, AddressTable] = {
    "1.14b": AddressTable(IDENTITY_114B, _ENTRIES_114B),
    "1.14d": AddressTable(IDENTITY_114D, _ENTRIES_114D),
}


def get_table(version: str) -> AddressTable:
    try:
        return TABLES[version]
    except KeyError as exc:
        raise ValueError(
            f"unsupported Game.exe version {version!r}; expected one of {SUPPORTED_VERSIONS}"
        ) from exc


def get_entry(version: str, key: str, *, allow_unverified: bool = False) -> AddrEntry:
    return get_table(version).get_entry(key, allow_unverified=allow_unverified)


def get_addr(version: str, key: str, *, allow_unverified: bool = False) -> int:
    return get_table(version).get(key, allow_unverified=allow_unverified)


def emit_c_defines(
    version: str,
    *,
    scope: str = "boot_probe",
    prefix: str = "CTL_",
    allow_unverified: bool = False,
) -> str:
    return get_table(version).emit_c_defines(
        scope=scope, prefix=prefix, allow_unverified=allow_unverified
    )


def emit_dual_c_header(
    *,
    scope: str = "boot_probe",
    prefix: str = "CTL_",
    guard_macro: str = "D2R_GAME_114D",
    allow_unverified: bool = False,
) -> str:
    """Emit a build-time selectable C snippet covering both 1.14d and 1.14b."""
    body_114d = emit_c_defines(
        "1.14d", scope=scope, prefix=prefix, allow_unverified=allow_unverified
    ).rstrip("\n")
    body_114b = emit_c_defines(
        "1.14b", scope=scope, prefix=prefix, allow_unverified=allow_unverified
    ).rstrip("\n")
    return (
        f"#ifdef {guard_macro}\n"
        f"{body_114d}\n"
        f"#else\n"
        f"{body_114b}\n"
        f"#endif\n"
    )


def _format_table(version: str) -> str:
    tbl = get_table(version)
    other = get_table("1.14b" if version == "1.14d" else "1.14d")
    lines = [
        f"LoD {version} Game.exe ({tbl.identity.sha256[:12]}...) — {len(tbl)} entries",
        f"{'KEY':30s} {'VA':10s} {'DELTA':10s} {'SEC':6s} {'STATUS':14s} SYMBOL",
        "-" * 96,
    ]
    for e in tbl.entries(include_unverified=True):
        delta = e.va - other.get_entry(e.key, allow_unverified=True).va
        sign = "+" if delta >= 0 else "-"
        dstr = f"{sign}0x{abs(delta):x}" if version == "1.14d" else "-"
        lines.append(
            f"{e.key:30s} 0x{e.va:08x} {dstr:10s} {e.section:6s} {e.status:14s} {e.symbol}"
        )
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="Inspect or emit versioned LoD 1.14b/1.14d game-control addresses."
    )
    ap.add_argument(
        "--version",
        choices=SUPPORTED_VERSIONS,
        default="1.14d",
        help="Game.exe version table to query (default: 1.14d)",
    )
    ap.add_argument(
        "--format",
        choices=("table", "json", "c-defines", "c-dual"),
        default="table",
        help="Output format",
    )
    ap.add_argument(
        "--scope",
        choices=("boot_probe", "all"),
        default="boot_probe",
        help="Scope for c-defines/c-dual output (default: boot_probe)",
    )
    ap.add_argument(
        "--allow-unverified",
        action="store_true",
        help="Permit RULE-CANDIDATE entries when emitting C defines",
    )
    args = ap.parse_args(argv)

    if args.format == "table":
        sys.stdout.write(_format_table(args.version))
    elif args.format == "json":
        payload = get_table(args.version).to_dict(include_unverified=True)
        sys.stdout.write(json.dumps(payload, indent=2) + "\n")
    elif args.format == "c-defines":
        sys.stdout.write(
            emit_c_defines(
                args.version, scope=args.scope, allow_unverified=args.allow_unverified
            )
        )
    elif args.format == "c-dual":
        sys.stdout.write(
            emit_dual_c_header(
                scope=args.scope, allow_unverified=args.allow_unverified
            )
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
