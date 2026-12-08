#!/usr/bin/env python3
r"""verify_cdkey_x86.py — read the files cdkey.py writes with the game's own x86.

The oracle is the retail Game.exe 1.14d itself, mapped into the Unicorn
emulator from the player's private copy (priv/game/1.14d/Game.exe by default;
never committed). No function of the codec is replaced: 0x5232b0 and every
callee (0x522bc0, 0x522e10, 0x522c30, the hash and IDEA routines, the CRT
rand/srand/memset/memcpy) run as the original bytes. Only four entries are
intercepted, each recorded:

    0x688e0d  __getptd          returns a scratch per-thread block, so the
                                CRT's own holdrand field is what rand uses
    0x6850e6  __time32          returns a fixed value (the code only uses it
                                to reseed; two different values are run)
    0x681e09  exit              stops the emulation (the fatal path)
    0x408a60  fatal logger      records the error code and returns

Every IAT slot is replaced by a stub address; a call to an import is answered
only for KERNEL32!SetLastError (Storm's assert handler calls it: recorded,
returns 0) and reported as a failure for anything else, so nothing outside
the image runs. Execution outside the codec, CRT and Storm ranges is
reported as well.

What is shown (each line is PASS or FAIL; exit 1 on any FAIL):

  table      0x522bc0's 20 bytes equal cdkey.build_table()
  state      after 0x522c30(table, mode) the three IDEA schedules and the
             three hash contexts in game memory equal cdkey's
  encode     0x523060's output equals cdkey.encode() byte for byte
  decode     0x5232b0 returns 1 and leaves the key string for files that
             cdkey.encode() wrote
  roundtrip  the x86 encoder's own output decodes under x86 and under Python
  rejects    the files the game's decoder refuses (returns 0 or exits)
  edges      what the decoder accepts at its limits, reported as observed

Synthetic keys only: fixed, generated from a seed, never a real key.

  build/<round>/venv/bin/python tools/bnet/verify_cdkey_x86.py [--game-exe P]
                                                            [--count N] [--json OUT]
"""

from __future__ import annotations

import argparse
import json
import os
import random
import struct
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "recomp"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import cdkey  # noqa: E402  (tools/bnet/cdkey.py)

try:
    import pe  # tools/recomp/pe.py
except ImportError as exc:  # pragma: no cover
    print(f"verify_cdkey_x86: {exc}", file=sys.stderr)
    raise

def _UC_PROT_RX():
    from unicorn import UC_PROT_READ, UC_PROT_EXEC
    return UC_PROT_READ | UC_PROT_EXEC


try:
    from unicorn import (UC_ARCH_X86, UC_HOOK_BLOCK, UC_HOOK_CODE, UC_HOOK_MEM_INVALID,
                         UC_MODE_32, Uc, UcError)
    from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EBX,
                                   UC_X86_REG_ECX, UC_X86_REG_EDI, UC_X86_REG_EDX,
                                   UC_X86_REG_EFLAGS, UC_X86_REG_EIP,
                                   UC_X86_REG_ESI, UC_X86_REG_ESP)
except ImportError:  # pragma: no cover
    UC_ARCH_X86 = None

DEFAULT_EXE = os.path.join(ROOT, "priv", "game", "1.14d", "Game.exe")
RETAIL_SHA256_PREFIX = "631066c1"     # priv/game/1.14d/Game.exe as pinned in RECOMP_STATE.md

STACK_BASE, STACK_SIZE, STACK_TOP = 0x00100000, 0x00100000, 0x001FF000
SCRATCH_BASE, SCRATCH_SIZE = 0x01000000, 0x00040000
PTD = SCRATCH_BASE                   # the per-thread block __getptd hands out
BUF = SCRATCH_BASE + 0x1000          # caller-owned buffers
IMPORT_SENTINEL_BASE = 0xE0000000   # never mapped: one address per import
TRAP_PAGE = 0xFFFFF000               # never mapped: the return address of every call

# Ranges the codec may execute in. Everything else is "unexpected code".
CODE_RANGES = (
    (0x51DA00, 0x524B000, "Battle.net key codecs (file, 16- and 26-character decoders)"),
    (0x408080, 0x408B00, "error code / fatal logger"),
    (0x413000, 0x414400, "Storm string helpers"),
    (0x41C340, 0x41C360, "Storm assert handler"),
    (0x681A00, 0x682C00, "CRT thunks"),
    (0x684000, 0x6B2000, "static CRT"),
)
HOOKED = {
    0x688E0D: "__getptd", 0x6850E6: "__time32", 0x681E09: "exit", 0x408A60: "fatal_log",
}
# The one import the chain reaches: Storm's assert handler (0x41c340) records
# its code with SetLastError. Emulated as "set, return 0"; every other import
# is a failure. (dll, name) -> (return value, dwords popped)
EMULATED_IMPORTS = {("KERNEL32.dll", "SetLastError"): (0, 1)}


class OracleError(RuntimeError):
    pass


class Result:
    def __init__(self) -> None:
        self.eax = 0
        self.status = "returned"
        self.fatal_codes: list[int] = []
        self.exit_code = None
        self.imports: list[str] = []      # imports that were called and refused
        self.emulated: list[str] = []     # imports answered by the table above
        self.unexpected: list[int] = []
        self.ran = 0            # basic blocks executed
        self.ptd_holdrand = 0
        self.returned = False   # the callee came back to the address we pushed


class Oracle:
    """The retail image under Unicorn with import sentinels."""

    def __init__(self, exe_path: str, fake_time: int = 0x50000000, insn_limit: int = 80_000_000):
        if UC_ARCH_X86 is None:
            raise OracleError("unicorn is not installed (build/<round>/venv)")
        with open(exe_path, "rb") as fh:
            self.data = fh.read()
        self.img = pe.PEImage(self.data)
        if self.img.optional_magic != 0x10B:
            raise OracleError("not a PE32 image")
        self.base = self.img.image_base
        self.fake_time = fake_time
        self.insn_limit = insn_limit
        self.uc = Uc(UC_ARCH_X86, UC_MODE_32)
        self.sentinel_to_import: dict[int, tuple[str, str]] = {}
        self._map_image()
        self._map_sentinels()
        self.uc.mem_map(STACK_BASE, STACK_SIZE)
        self.uc.mem_map(SCRATCH_BASE, SCRATCH_SIZE)
        self.res = Result()
        self._install_hooks()

    # ---- image ------------------------------------------------------------
    def _map_image(self) -> None:
        img, base = self.img, self.base
        size = (img.size_of_image + 0xFFF) & ~0xFFF
        self.uc.mem_map(base, size)
        self.uc.mem_write(base, self.data[:img.size_of_headers])
        for s in img.sections:
            self.uc.mem_write(base + s.vaddr, self.data[s.rawptr:s.rawptr + s.rawsize])

    def _imports(self):
        """(dll, name, iat slot VA) for every import, from the import directory."""
        d = self.data
        dirr = self.img.directory(1)
        out = []
        if not dirr:
            return out
        rva = dirr[0]
        while True:
            orig, _ts, _fwd, name_rva, first = struct.unpack("<IIIII", self.img.read(rva, 20))
            if orig == 0 and name_rva == 0 and first == 0:
                break
            dll = self.img._cstr(name_rva)
            names_rva = orig if orig else first
            i = 0
            while True:
                val = self.img._u32_at_rva(names_rva + 4 * i)
                if val == 0:
                    break
                if val & 0x80000000:
                    name = f"#{val & 0xFFFF}"
                else:
                    name = self.img._cstr(val + 2)
                out.append((dll, name, self.base + first + 4 * i))
                i += 1
            rva += 20
        return out

    def _map_sentinels(self) -> None:
        """Every IAT slot gets a private stub address. The stub page holds a
        bare `ret` (or `ret n` for the emulated stdcall imports), so an
        import call lands on a code hook that answers or refuses it."""
        imports = self._imports()
        self.uc.mem_map(IMPORT_SENTINEL_BASE, 0x10000,
                        _UC_PROT_RX())
        for i, (dll, name, slot) in enumerate(imports):
            sentinel = IMPORT_SENTINEL_BASE + 16 * i
            self.sentinel_to_import[sentinel] = (dll, name)
            emu = EMULATED_IMPORTS.get((dll, name))
            stub = b"\xC2" + struct.pack("<H", 4 * emu[1]) if emu else b"\xC3"
            self.uc.mem_write(sentinel, stub)
            self.uc.mem_write(slot, struct.pack("<I", sentinel))
        self.n_imports = len(self.sentinel_to_import)

    # ---- hooks --------------------------------------------------------------
    def _install_hooks(self) -> None:
        uc = self.uc
        uc.hook_add(UC_HOOK_MEM_INVALID, self._on_invalid)
        uc.hook_add(UC_HOOK_BLOCK, self._on_block)
        for addr, kind in HOOKED.items():
            uc.hook_add(UC_HOOK_CODE, self._on_hooked, kind, addr, addr)
        uc.hook_add(UC_HOOK_CODE, self._on_import, None,
                    IMPORT_SENTINEL_BASE, IMPORT_SENTINEL_BASE + 0xFFFF)

    def _on_invalid(self, uc, access, address, size, value, _user):
        if address == TRAP_PAGE:
            # the callee returned to the address we pushed: a normal return
            self.res.status = "returned"
            self.res.returned = True
            uc.emu_stop()
            return False
        if address < 0x10000:
            self.res.status = "null dereference"
        else:
            self.res.status = f"invalid memory {address:#x} (access {access}, size {size})"
        uc.emu_stop()
        return False

    @staticmethod
    def _in_ranges(addr: int) -> bool:
        return any(lo <= addr < hi for lo, hi, _ in CODE_RANGES)

    def _on_block(self, uc, address, size, _user):
        self.res.ran += 1
        if IMPORT_SENTINEL_BASE <= address < IMPORT_SENTINEL_BASE + 0x10000:
            return                      # import stubs: judged in _on_import
        if not self._in_ranges(address) and address != TRAP_PAGE:
            self.res.unexpected.append(address)
            self.res.status = f"unexpected code at {address:#x}"
            uc.emu_stop()

    def _ret(self, uc, eax, pops=0):
        esp = uc.reg_read(UC_X86_REG_ESP)
        ret = struct.unpack("<I", uc.mem_read(esp, 4))[0]
        uc.reg_write(UC_X86_REG_ESP, esp + 4 + pops)
        uc.reg_write(UC_X86_REG_EAX, eax)
        uc.reg_write(UC_X86_REG_EIP, ret)

    def _arg(self, uc, i):
        esp = uc.reg_read(UC_X86_REG_ESP)
        return struct.unpack("<I", uc.mem_read(esp + 4 + 4 * i, 4))[0]

    def _on_import(self, uc, address, size, _user):
        """Execution reached an import stub: answer the emulated ones (EAX is
        set here, the stub's `ret n` pops), refuse everything else."""
        key = self.sentinel_to_import.get(address)
        if key in EMULATED_IMPORTS:
            self.res.emulated.append(f"{key[0]}!{key[1]}")
            uc.reg_write(UC_X86_REG_EAX, EMULATED_IMPORTS[key][0])
            return
        if key is not None:
            self.res.imports.append(f"{key[0]}!{key[1]}")
            self.res.status = f"import {key[0]}!{key[1]}"
            uc.emu_stop()

    def _on_hooked(self, uc, address, size, kind):
        if kind == "__getptd":
            self._ret(uc, PTD)
        elif kind == "__time32":
            p = self._arg(uc, 0)
            if p:
                uc.mem_write(p, struct.pack("<I", self.fake_time))
            self._ret(uc, self.fake_time)
        elif kind == "exit":
            self.res.exit_code = self._arg(uc, 0)
            self.res.status = "fatal exit"
            uc.emu_stop()
        elif kind == "fatal_log":
            # 0x408a60(file, where, code): 0x408090 returns the caller's
            # return address, so the code is the third argument
            self.res.fatal_codes.append(self._arg(uc, 2))
            self._ret(uc, 0)

    # ---- calls --------------------------------------------------------------
    def rd(self, addr, n):
        return bytes(self.uc.mem_read(addr, n))

    def wr(self, addr, data):
        self.uc.mem_write(addr, bytes(data))

    def call(self, addr, *, ecx=None, edx=None, edi=None, esi=None, args=()):
        """Call like an x86 caller: stack args pushed right to left, then the
        trap-page return address; ECX/EDX/EDI/ESI set as given. `args` are
        pushed values (pass packed data through memory yourself)."""
        self.res = Result()
        uc = self.uc
        esp = (STACK_TOP - 0x400) & ~0xF
        for a in reversed(list(args)):
            esp -= 4
            uc.mem_write(esp, struct.pack("<I", a & 0xFFFFFFFF))
        esp -= 4
        uc.mem_write(esp, struct.pack("<I", TRAP_PAGE))
        for reg, v in ((UC_X86_REG_EAX, 0), (UC_X86_REG_EBX, 0), (UC_X86_REG_EBP, 0),
                       (UC_X86_REG_EDI, edi or 0), (UC_X86_REG_ESI, esi or 0),
                       (UC_X86_REG_ECX, ecx or 0), (UC_X86_REG_EDX, edx or 0),
                       (UC_X86_REG_ESP, esp), (UC_X86_REG_EFLAGS, 0x202)):
            uc.reg_write(reg, v)
        try:
            uc.emu_start(addr, 0, count=self.insn_limit)
        except UcError as exc:
            if not self.res.returned and self.res.status == "returned":
                self.res.status = f"unicorn error {exc}"
        self.res.eax = uc.reg_read(UC_X86_REG_EAX) & 0xFFFFFFFF
        self.res.ptd_holdrand = struct.unpack("<I", self.rd(PTD + 0x14, 4))[0]
        return self.res

    # convenience wrappers with the game's own conventions ---------------
    def build_table(self, where=BUF):
        r = self.call(cdkey.ADDR["build_table"], ecx=where, edx=cdkey.TABLE_LEN)
        return r, self.rd(where, cdkey.TABLE_LEN)

    def init_state(self, table, mode):
        self.wr(BUF + 0x400, table)
        esp_args = (mode,)
        # 0x522c30(ECX = &table, [esp+4] = mode), callee pops 4
        r = self.call(cdkey.ADDR["init_state"], ecx=BUF + 0x400, args=esp_args)
        return r

    def validate(self, data: bytes, where=BUF):
        """0x5232b0(ECX = buf, EDI = size) -> (result, buffer after)."""
        self.wr(where, data)
        r = self.call(cdkey.ADDR["validate"], ecx=where, edi=len(data))
        return r, self.rd(where, len(data))

    def encode(self, payload: bytes, table: bytes):
        """0x523060(ECX = out (holds the padded payload), EDX = len,
        [esp+4] = size, [esp+8] = &table), callee pops 8."""
        size = cdkey.size_for(len(payload))
        self.wr(BUF, payload.ljust(size - cdkey.TRAILER, b"\0") + b"\0" * cdkey.TRAILER)
        self.wr(BUF + 0x2000, table)
        r = self.call(cdkey.ADDR["encode"], ecx=BUF, edx=len(payload),
                      args=(size, BUF + 0x2000))
        return r, self.rd(BUF, size)

    def decode_raw(self, data: bytes, table: bytes, where=BUF):
        """0x522e10(ECX = buf, EDX = size, [esp+4] = &table), callee pops 4."""
        self.wr(where, data)
        self.wr(BUF + 0x2000, table)
        r = self.call(cdkey.ADDR["decode"], ecx=where, edx=len(data),
                      args=(BUF + 0x2000,))
        return r, self.rd(where, len(data))

    def memory_state(self):
        idea = [list(struct.unpack("<52H", self.rd(cdkey.IDEA_KEYS + 0x68 * i, 0x68)))
                for i in range(3)]
        ctx = []
        for i in range(3):
            c = cdkey.HASH_CTX + 0x5C * i
            ctx.append(list(struct.unpack("<5I", self.rd(c, 20))))
        return idea, ctx


# ---- synthetic keys -----------------------------------------------------------

def synthetic_keys(count: int, seed: int = 0x95CD):
    """Deterministic strings in the key alphabet, plus long strings that
    need 2, 3 and 17 blocks to reach every branch of the block loop."""
    rng = random.Random(seed)
    out = [cdkey.synthetic_key(cdkey.CLASSIC_LEN, rng) for _ in range(count)]
    out += [cdkey.synthetic_key(cdkey.EXPANSION_LEN, rng) for _ in range(count)]
    out += ["A" * 63, "B" * 64, "C" * 65, "D" * 127, "E" * 128,
            "F" * 191, "0" * 511, "9" * 512, "Z" * 1087, "4" * 1088]
    return out


class Checker:
    def __init__(self):
        self.rows = []
        self.failed = 0

    def check(self, name, ok, detail=""):
        self.rows.append((name, "PASS" if ok else "FAIL", detail))
        if not ok:
            self.failed += 1
        return ok

    def dump(self):
        w = max(len(r[0]) for r in self.rows)
        for name, verdict, detail in self.rows:
            print(f"{verdict} {name.ljust(w)} {detail}")


def _hex(b: bytes, n=24):
    return b[:n].hex() + ("..." if len(b) > n else "")


def run(exe_path: str, count: int, verbose: bool = False) -> dict:
    t0 = time.time()
    import hashlib
    with open(exe_path, "rb") as fh:
        sha = hashlib.sha256(fh.read()).hexdigest()
    ck = Checker()
    o = Oracle(exe_path)
    table = cdkey.build_table()

    # -- table
    r, xtable = o.build_table()
    ck.check("table/0x522bc0 equals cdkey.build_table()",
             r.status == "returned" and xtable == table and len(xtable) == 20,
             f"status={r.status} blocks={r.ran}")
    ck.check("table/19 non-zero bytes then NUL",
             xtable[:19].find(0) < 0 and xtable[19] == 0)

    # -- the alphabets, from the character tables the 16-char and 26-char key decoders use
    tab = o.rd(0x6DF238, 256)
    by_val = {}
    for c in range(256):
        if tab[c] != 0xFF:
            by_val[tab[c]] = chr(c).upper()
    alphabet16 = "".join(by_val[i] for i in range(len(by_val)))
    ck.check("alphabet/the 24 characters with a digit in the table at 0x6df238 "
             "are cdkey.KEY_ALPHABET_16", alphabet16 == cdkey.KEY_ALPHABET_16, alphabet16)

    tab26 = o.rd(0x6E0100, 256)
    by_val26 = {}
    for c in range(256):
        if tab26[c] != 0xFF:
            by_val26[tab26[c]] = chr(c).upper()
    alphabet26 = "".join(by_val26[i] for i in range(len(by_val26)))
    ck.check("alphabet/the 25 characters with a digit in the table at 0x6e0100 "
             "are cdkey.KEY_ALPHABET_26 (includes 'Y')",
             alphabet26 == cdkey.KEY_ALPHABET_26 and "Y" in alphabet26, alphabet26)

    # -- rand is the MSVC generator, from the binary
    o.wr(PTD + 0x14, struct.pack("<I", 1))
    vals = []
    for _ in range(4):
        vals.append(o.call(cdkey.ADDR["rand"]).eax)
    gen = cdkey.MsvcRand(1)
    ck.check("rand/0x687461 is seed*214013+2531011, (seed>>16)&0x7fff",
             vals == [gen.rand() for _ in vals], f"srand(1): {vals}")

    # -- state
    for mode in (0, 1):
        r = o.init_state(table, mode)
        idea, ctx = o.memory_state()
        st, mat = cdkey.init_state(table, mode), cdkey.key_material(table)
        mine_idea = [(cdkey.idea_decrypt_keys if mode == 0 else cdkey.idea_encrypt_keys)(mat[16 * i:16 * i + 16])
                     for i in range(3)]
        mine_ctx = [list(cdkey.hash_words_of(mat[0x30:0x70]))] * 3
        ck.check(f"state/0x522c30 mode {mode}: 3 IDEA schedules at 0x882878 equal cdkey",
                 r.status == "returned" and idea == mine_idea)
        ck.check(f"state/0x522c30 mode {mode}: 3 hash contexts at 0x882760 equal cdkey",
                 r.status == "returned" and ctx == mine_ctx)

    # -- encode / decode on synthetic keys
    keys = synthetic_keys(count)
    n_ok_enc = n_ok_dec = n_ok_rt = 0
    first_bad = ""
    for key in keys:
        payload = cdkey.payload_for(key)
        mine = cdkey.encode(payload, table)
        # 0x5232b0 accepts when a NUL sits within min(len + 1, 128) bytes
        accepted = payload.find(b"\0") < cdkey.MAX_STRING
        r, xout = o.encode(payload, table)
        ok_e = r.status == "returned" and xout == mine
        r2, buf = o.validate(mine, where=BUF + 0x8000)
        ok_d = r2.status == "returned" and r2.eax == (1 if accepted else 0) and (
            not accepted or buf[:len(payload)] == payload)
        r3, xbuf = o.validate(xout, where=BUF + 0x8000)
        try:
            py = cdkey.decode(mine, table)
        except ValueError:
            py = b""
        ok_p = (py == payload) if accepted else (py == b"")
        ok_rt = r3.status == "returned" and r3.eax == (1 if accepted else 0) and (
            not accepted or xbuf[:len(payload)] == payload) and ok_p
        n_ok_enc += ok_e
        n_ok_dec += ok_d
        n_ok_rt += ok_rt
        if not (ok_e and ok_d and ok_rt) and not first_bad:
            first_bad = (f"len {len(key)}: enc={ok_e} dec={ok_d} rt={ok_rt} "
                         f"x86 dec={r2.status}/{r2.eax:#x}")
        if verbose:
            print(f"  len={len(key):5d} accepted={accepted} enc={ok_e} dec={ok_d} rt={ok_rt}")
    n_acc = sum(1 for k in keys if cdkey.payload_for(k).find(b"\0") < cdkey.MAX_STRING)
    ck.check(f"encode/0x523060 output == cdkey.encode for {len(keys)} payloads",
             n_ok_enc == len(keys), f"{n_ok_enc}/{len(keys)} {first_bad}")
    ck.check(f"decode/0x5232b0 accepts exactly the {n_acc} payloads with a NUL in 128 bytes "
             f"and returns their bytes ({len(keys)} payloads)",
             n_ok_dec == len(keys), f"{n_ok_dec}/{len(keys)} {first_bad}")
    ck.check(f"roundtrip/x86-encoder output decodes under x86 and cdkey.decode",
             n_ok_rt == len(keys), f"{n_ok_rt}/{len(keys)} {first_bad}")

    # -- the synthetic classic keys pass the game's own 16-character decoder
    O1, O2, O3, KP = BUF + 0x9000, BUF + 0x9004, BUF + 0x9008, BUF + 0x9100
    n_ok = 0
    for key in keys[:count]:
        o.wr(KP, key.encode("ascii") + b"\0")
        r = o.call(0x51DDD0, ecx=O1, edx=O2, args=(KP, O3))
        ok = r.status == "returned" and o.rd(O1, 4) != b"\0\0\0\0"
        # one character changed: the check must fail
        bad = ("X" if key[0] != "X" else "Y") + key[1:]
        o.wr(KP, bad.encode("ascii") + b"\0")
        r2 = o.call(0x51DDD0, ecx=O1, edx=O2, args=(KP, O3))
        n_ok += ok and r2.status == "returned" and o.rd(O1, 4) == b"\0\0\0\0"
    ck.check(f"keys/the {count} synthetic 16-character keys pass 0x51ddd0, "
             "and fail it once a character is changed", n_ok == count, f"{n_ok}/{count}")

    # -- synthetic 26-character keys containing 'Y' decode via 0x522ae0 (0x6e0100 table)
    y_keys = []
    for k26 in keys[count : 2 * count]:
        y_key = "Y" + k26[1:-1] + "Y"
        y_keys.append(y_key)
    y_ok = 0
    for y_key in y_keys:
        o.wr(O1, b"\0" * 4)
        o.wr(O2, b"\0" * 4)
        o.wr(O3, b"\0" * 12)
        o.wr(KP, y_key.encode("ascii") + b"\0")
        r = o.call(0x522AE0, ecx=KP, edx=O1, args=(O2, O3))
        prod1, pub1, sec1 = o.rd(O1, 4), o.rd(O2, 4), o.rd(O3, 10)
        o.wr(KP, ("2" + y_key[1:]).encode("ascii") + b"\0")
        o.wr(O1, b"\0" * 4)
        o.wr(O2, b"\0" * 4)
        o.wr(O3, b"\0" * 12)
        r2 = o.call(0x522AE0, ecx=KP, edx=O1, args=(O2, O3))
        prod2, pub2, sec2 = o.rd(O1, 4), o.rd(O2, 4), o.rd(O3, 10)
        y_ok += (
            r.status == "returned" and r2.status == "returned"
            and (prod1 != b"\0\0\0\0" or pub1 != b"\0\0\0\0")
            and sec1 != b"\0" * 10
            and (prod1, pub1, sec1) != (prod2, pub2, sec2)
        )
    ck.check(f"keys/{len(y_keys)} synthetic 26-character 'Y' keys decode via 0x522ae0",
             y_ok == len(y_keys), f"{y_ok}/{len(y_keys)}")

    # -- time does not matter
    o.fake_time = 0x7FFFFFFF
    mine = cdkey.encode(cdkey.payload_for(keys[1]), table)
    r, buf = o.validate(mine)
    ck.check("time/a different time() value gives the same decode",
             r.status == "returned" and r.eax == 1 and
             buf.startswith(cdkey.payload_for(keys[1])))
    r, xout = o.encode(cdkey.payload_for(keys[0]), table)
    ck.check("time/a different time() value gives the same encode",
             r.status == "returned" and xout == cdkey.encode(cdkey.payload_for(keys[0]), table))

    # -- rejections: the validator returns 0 (or the fatal path runs)
    good = cdkey.encode(cdkey.payload_for(keys[0]), table)
    cases = []
    for cut in (1, 7, 8, 64):
        cases.append((f"truncated by {cut} byte(s) (size {len(good) - cut})", good[:len(good) - cut]))
    for n in (0, 1, 7, 8, 9, 63, 65, 71, 73, 100, 128, 136):
        cases.append((f"size {n} (not 8 + 64k)", bytes(good[:min(n, 64)]) + bytes(max(0, n - 64))))
    bad = bytearray(good)
    bad[len(good) - 8] ^= 0x01
    cases.append(("bad checksum (trailer byte 0 flipped)", bytes(bad)))
    bad = bytearray(good)
    bad[len(good) - 4] = 0x01
    cases.append(("trailer byte 4 = 1 (must be 0)", bytes(bad)))
    bad = bytearray(good)
    bad[len(good) - 3] = 0
    cases.append(("zero payload length in trailer (one block)", bytes(bad)))
    bad = bytearray(good)
    bad[0] ^= 0x80
    cases.append(("one ciphertext byte flipped", bytes(bad)))
    cases.append(("empty file", b""))
    rej_ok = 0
    rej_detail = []
    for name, data in cases:
        r, _ = o.validate(data)
        refused = (r.returned and r.eax == 0) or r.status == "fatal exit"
        rej_ok += refused
        rej_detail.append(f"[{name}: eax={r.eax:#x} {r.status}]")
    ck.check(f"rejects/{len(cases)} malformed inputs are refused by 0x5232b0",
             rej_ok == len(cases), " ".join(rej_detail))

    # -- edges, reported as observed
    edge = []
    for name, payload in (
            ("payload of one NUL byte (empty string)", b"\0"),
            ("two NUL bytes", b"\0\0"),
            ("NUL then text", b"\0after"),
            ("128 characters + NUL", b"G" * 128 + b"\0"),
            ("127 characters + NUL", b"G" * 127 + b"\0")):
        data = cdkey.encode(payload, table)
        r, buf = o.validate(data)
        text = buf.split(b"\0", 1)[0]
        edge.append(f"[{name}: eax={r.eax:#x} {r.status} strlen={len(text)}]")
    ck.check("edges/observed (see detail)", True, " ".join(edge))

    # -- trailer[5] larger than the payload: what does the decoder do
    data = bytearray(cdkey.encode(cdkey.payload_for(keys[0]), table))
    data[-3] = 64
    r, buf = o.validate(bytes(data))
    ck.check("edge/trailer length 64 on a one-block file is accepted by 0x5232b0",
             r.eax == 1 and buf[64] == 0 and buf.startswith(keys[0].encode()),
             f"eax={r.eax:#x} {r.status}")

    # -- no 0x400 cap: a 17-block file (1096 bytes) is read whole. The long
    # payloads above were all refused by the string rule, so this is the one
    # that compares the decoder's output on blocks 8 and 16 (IDEA again,
    # and the hash update at 16).
    big = b"A" * 16 + b"\0" + b"\0" * (1088 - 17)
    data = cdkey.encode(big, table)
    r, buf = o.validate(data, where=BUF + 0x8000)
    ck.check("size/a 1096-byte file (17 blocks, above 0x400) is accepted whole",
             r.status == "returned" and r.eax == 1 and buf[:1088] == big and
             len(data) == 1096, f"eax={r.eax:#x} {r.status} bytes equal={buf[:1088] == big}")

    # -- the codec's own argument checks: the fatal codes of the exit path
    def fatal(call):
        res = call()
        return res.fatal_codes[0] if res.fatal_codes else None
    codes = {}
    codes["0x522e10(buf = 0)"] = fatal(lambda: o.call(0x522E10, ecx=0, edx=72, args=(BUF + 0x2000,)))
    o.wr(BUF + 0x2000, table)
    codes["0x522e10(table = 0)"] = fatal(lambda: o.call(0x522E10, ecx=BUF, edx=72, args=(0,)))
    codes["0x522c30(table = 0)"] = fatal(lambda: o.call(0x522C30, ecx=0, args=(0,)))
    codes["0x523060(out = 0)"] = fatal(lambda: o.call(0x523060, ecx=0, edx=17, args=(72, BUF + 0x2000)))
    codes["0x523060(table = 0)"] = fatal(lambda: o.call(0x523060, ecx=BUF, edx=17, args=(72, 0)))
    codes["0x523060(size != 0x523020(len))"] = fatal(
        lambda: o.call(0x523060, ecx=BUF, edx=17, args=(136, BUF + 0x2000)))
    codes["0x523020(len = 0)"] = fatal(lambda: o.call(0x523020, ecx=0))
    # the loader's guard is its first instruction: a set slot ends the
    # process before any file is touched
    o.wr(0x882744, struct.pack("<I", 1))
    codes["0x5234d0 with slot 0 already set"] = fatal(lambda: o.call(0x5234D0))
    o.wr(0x882744, b"\0" * 4)
    want = {"0x522e10(buf = 0)": 0x91, "0x522e10(table = 0)": 0x92,
            "0x522c30(table = 0)": 0x4E, "0x523060(out = 0)": 0x105,
            "0x523060(table = 0)": 0x106, "0x523060(size != 0x523020(len))": 0x108,
            "0x523020(len = 0)": 0xF2, "0x5234d0 with slot 0 already set": 0x213}
    ck.check("fatal/the codec's and loader's argument checks exit with their own codes",
             codes == want, " ".join(f"{k} -> {v:#x}" for k, v in codes.items()))
    r = o.call(0x523020, ecx=17)
    ck.check("size/0x523020(17) = 72 and 0x523020(64) = 72",
             r.eax == 72 and o.call(0x523020, ecx=64).eax == 72)

    # -- slot 1 absent: 0x521dc0 copies the slot-1 string after the exe info
    # with 0x4135d0(dst, src, n). With src = NULL the copy does nothing.
    text = b"Game.exe 05/31/16 19:02:24 3618792\0" + b"\0" * 64
    o.wr(BUF + 0x8000, text)
    o.wr(0x7790F4, b"\0" * 4)
    r = o.call(0x4135D0, args=(BUF + 0x8000 + 35, 0, 0x100))
    recorded = struct.unpack("<I", o.rd(0x7790F4, 4))[0]
    ck.check("slot1/0x4135d0(dst, NULL, n) copies nothing, records Storm error 0x57 "
             "and returns 0 (no fault)", r.status == "returned" and r.eax == 0 and
             o.rd(BUF + 0x8000, len(text)) == text and recorded == 0x57,
             f"eax={r.eax:#x} {r.status} recorded={recorded:#x} emulated={r.emulated}")

    # -- nothing unexpected ran
    hyg, _ = o.validate(good)
    ck.check("hygiene/no import was called and no code outside the ranges ran",
             not hyg.imports and not hyg.unexpected and hyg.status == "returned",
             f"imports={hyg.imports[:4]} unexpected={[hex(a) for a in hyg.unexpected[:4]]}")

    ck.dump()
    return {"sha256": sha, "rows": ck.rows, "failed": ck.failed,
            "seconds": round(time.time() - t0, 1)}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--game-exe", default=DEFAULT_EXE)
    ap.add_argument("--count", type=int, default=6)
    ap.add_argument("--json", help="write the full report here")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args(argv)
    if not os.path.isfile(args.game_exe):
        print(f"verify_cdkey_x86: no {args.game_exe} (the player's own Game.exe 1.14d)")
        return 2
    rep = run(args.game_exe, args.count, args.verbose)
    print(f"image sha256 {rep['sha256'][:16]}...  {rep['failed']} failed  {rep['seconds']} s")
    if args.json:
        with open(args.json, "w") as fh:
            json.dump(rep, fh, indent=1)
    return 1 if rep["failed"] else 0


if __name__ == "__main__":
    sys.exit(main())
