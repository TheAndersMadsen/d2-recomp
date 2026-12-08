#!/usr/bin/env python3
"""mpq_write.py — add named files to an existing MPQ v1 archive, build a new
one, and strip an addition again. Companion of the clean-room reader
tools/mpq.py, which stays unchanged and reads what this writes.

Written from the public MPQ format (StormLib at 44ebfbfc, read for the
layout only) and from the 1.14d game's own Storm code paths
(docs/reversing/CDKEY_FILES.md, "3b. The archives"):

  archive   [header 0x20][file blocks][table A][table B]      tables at the end
  add       new blocks go where the first table began, i.e. right after the
            data; both tables are rewritten after them, in the order the
            archive already had (retail d2sfx.mpq / d2char.mpq: hash table,
            then block table); the header gets the new positions, the new
            archive size and the new block count. Every byte before the old
            first table stays what it was, so every existing block is
            byte-identical and at the same offset.
  strip     the exact inverse: the added hash slots get their previous
            content back, the added block entries are dropped, the tables
            are re-encrypted at their old positions, the file is cut to its
            old size and the old header is restored. Before anything is
            written the result's SHA-256 is compared with the original's
            (recorded when the files were added); a difference refuses.

Hash table: linear probing from HashString(name, 0) & (count - 1); the
first slot whose block index is FREE (0xFFFFFFFF, where the game's search
stops) or DELETED (0xFFFFFFFE, which the search passes) is used. A name
that already exists is refused. The table is never grown; when it has no
free slot the addition is refused before anything is written.

New files are encrypted with HashString(basename, 3), adjusted for their
position ((key + offset) ^ size) as Storm does for named files. Two
encodings, each read by the game's Storm (0x4192f0 / 0x416ad0), by
tools/mpq.py and by runtime/src/mpq.c:

  sectored  (default) EXISTS|ENCRYPTED|KEY_ADJUSTED|COMPRESS: a sector
            offset table of (n + 1) dwords encrypted with key - 1, then the
            sectors stored as they are (no mask byte: 72 bytes of cipher
            output do not compress), each encrypted with key + i. This is
            the shape of every file in the retail d2sfx.mpq.
  raw       EXISTS|ENCRYPTED|KEY_ADJUSTED: the sectors back to back, each
            encrypted with key + i, no offset table (the format's encoding
            of a file without compression).

The internal files (listfile), (attributes) and (signature) are left as
they are; CDKEY_FILES.md says why that is safe for the archives this is
meant for.

CLI (a key never goes through this command line; use tools/bnet/cdkey.py):
  mpq_write.py info   ARCHIVE
  mpq_write.py add    ARCHIVE --receipt R.json NAME=FILE [NAME=FILE ...] [--encoding E]
  mpq_write.py strip  ARCHIVE R.json
  mpq_write.py create ARCHIVE NAME=FILE [...] [--header-at N] [--listfile]
"""

from __future__ import annotations

import argparse
import contextlib
import hashlib
import json
import os
import struct
import sys
from dataclasses import dataclass

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import mpq  # noqa: E402  the reader: constants and the public crypt

U32 = mpq.U32
FREE = 0xFFFFFFFF          # hash slot never used; the game's search stops here
DELETED = 0xFFFFFFFE       # hash slot of a deleted file; the search passes it
HEADER_FMT = "<4sIIHHIIII"  # magic, size, archive size, format, shift, hash pos, block pos, counts
HEADER_SIZE = 0x20
HASH_KEY = mpq.hash_string("(hash table)", mpq.HASH_FILE_KEY)
BLOCK_KEY = mpq.hash_string("(block table)", mpq.HASH_FILE_KEY)

SECTORED = "sectored"
RAW = "raw"
ENCODINGS = (SECTORED, RAW)
INTERNAL_NAMES = ("(listfile)", "(attributes)", "(signature)")
LISTFILE_NAME = "(listfile)"
MAX_NAME = 0x100


class MpqWriteError(Exception):
    """Refused: nothing was written."""


# ---------------------------------------------------------------------------
# names and keys
# ---------------------------------------------------------------------------

def canonical_name(name: str) -> str:
    """Backslash form of an archive name; refuses what could not be looked
    up again by every reader."""
    if not isinstance(name, str) or not name:
        raise MpqWriteError("empty file name")
    if name.lower() in INTERNAL_NAMES or (name.startswith("(") and name.endswith(")")):
        raise MpqWriteError(f"{name!r} is an internal MPQ file; it is never added")
    if any(ord(ch) < 0x20 or ord(ch) > 0x7E for ch in name):
        raise MpqWriteError(f"{name!r}: archive names are printable ASCII here")
    name = name.replace("/", "\\")
    if name != name.strip() or len(name) > MAX_NAME:
        raise MpqWriteError(f"{name!r}: blank at an end, or longer than {MAX_NAME} characters")
    if any(p in ("", ".", "..") or ":" in p for p in name.split("\\")):
        raise MpqWriteError(f"{name!r}: empty, relative or drive component")
    return name


def _name_hashes(name: str) -> tuple[int, int, int]:
    return (mpq.hash_string(name, mpq.HASH_TABLE_OFFSET),
            mpq.hash_string(name, mpq.HASH_NAME_A),
            mpq.hash_string(name, mpq.HASH_NAME_B))


def file_key(name: str, offset: int, fsize: int) -> int:
    """HashString(basename, 3), adjusted for position and size as the game
    does at 0x4194c5 when the KEY_ADJUSTED flag is set."""
    key = mpq.hash_string(name.rsplit("\\", 1)[-1], mpq.HASH_FILE_KEY)
    return ((key + offset) ^ fsize) & U32


def _encrypt_bytes(data: bytes, seed: int) -> bytes:
    """Whole dwords only; a final 1..3 bytes stay as they are (the reader's
    _decrypt_bytes leaves them unchanged too)."""
    whole = len(data) & ~3
    words = list(struct.unpack("<%dI" % (whole // 4), data[:whole])) if whole else []
    return mpq.encrypt_words(words, seed & U32) + data[whole:]


# ---------------------------------------------------------------------------
# header and tables
# ---------------------------------------------------------------------------

@dataclass
class Header:
    header_offset: int      # where "MPQ\\x1a" sits in the file
    archive_size: int       # from the header, relative to header_offset
    block_size_shift: int
    hash_pos: int           # relative to header_offset
    block_pos: int
    hash_count: int
    block_count: int

    @property
    def sector_size(self) -> int:
        return 512 << self.block_size_shift

    @property
    def hash_bytes(self) -> int:
        return self.hash_count * 16

    @property
    def block_bytes(self) -> int:
        return self.block_count * 16

    def pack(self, hash_pos: int, block_pos: int, archive_size: int,
             block_count: int) -> bytes:
        return struct.pack(HEADER_FMT, mpq.MPQ_MAGIC, HEADER_SIZE, archive_size, 0,
                           self.block_size_shift, hash_pos, block_pos,
                           self.hash_count, block_count)


def read_header(fh) -> Header:
    """The v1 header of an open archive. Other versions and malformed
    fields are refused."""
    size = os.fstat(fh.fileno()).st_size
    fh.seek(0)
    start = fh.read(0x200 + HEADER_SIZE)
    offset = 0x200 if start[0x200:0x204] == mpq.MPQ_MAGIC else 0
    if start[offset:offset + 4] != mpq.MPQ_MAGIC:
        raise MpqWriteError("no MPQ header at 0 or 0x200")
    raw = start[offset:offset + HEADER_SIZE]
    if len(raw) != HEADER_SIZE:
        raise MpqWriteError("truncated MPQ header")
    (_magic, hsize, asize, version, shift, hash_pos, block_pos,
     hash_count, block_count) = struct.unpack(HEADER_FMT, raw)
    if hsize != HEADER_SIZE or version != 0:
        raise MpqWriteError(f"not an MPQ v1 archive (header size {hsize:#x}, format {version}): "
                            "only v1 is written")
    if shift > 0x1F:
        raise MpqWriteError(f"block size shift {shift:#x} out of range")
    if hash_count == 0 or hash_count & (hash_count - 1):
        raise MpqWriteError(f"hash table size {hash_count} is not a power of two")
    hdr = Header(offset, asize, shift, hash_pos, block_pos, hash_count, block_count)
    spans = [(hash_pos, hdr.hash_bytes, "hash table"),
             (block_pos, hdr.block_bytes, "block table")]
    for pos, nbytes, what in spans:
        if pos < HEADER_SIZE or pos + nbytes > size - offset:
            raise MpqWriteError(f"{what} at {pos:#x} (+{nbytes} bytes) lies outside the "
                                f"{size}-byte file")
    (a, al, _), (b, bl, _) = spans
    if a < b + bl and b < a + al:
        raise MpqWriteError("hash table and block table overlap")
    return hdr


def _read_table(fh, hdr: Header, pos: int, words: int, key: int) -> list[int]:
    fh.seek(hdr.header_offset + pos)
    raw = fh.read(words * 4)
    if len(raw) != words * 4:
        raise MpqWriteError("truncated table")
    return mpq.decrypt_words(raw, key)


def load_tables(fh, hdr: Header) -> tuple[list[int], list[int]]:
    """Decrypted words: four per hash entry, four per block entry."""
    return (_read_table(fh, hdr, hdr.hash_pos, hdr.hash_count * 4, HASH_KEY),
            _read_table(fh, hdr, hdr.block_pos, hdr.block_count * 4, BLOCK_KEY))


def check_tables(hash_words: list[int], block_words: list[int]) -> None:
    """The tables decrypt to something plausible: every hash entry names a
    block, or is free or deleted."""
    if len(hash_words) % 4 or len(block_words) % 4:
        raise MpqWriteError("table sizes are not multiples of an entry")
    nblocks = len(block_words) // 4
    for i in range(0, len(hash_words), 4):
        idx = hash_words[i + 3]
        if idx not in (FREE, DELETED) and idx >= nblocks:
            raise MpqWriteError("hash table failed its sanity check (wrong key or corrupt archive)")


def _sha256_file(fh) -> str:
    pos = fh.tell()
    h = hashlib.sha256()
    fh.seek(0)
    while True:
        chunk = fh.read(1 << 20)
        if not chunk:
            break
        h.update(chunk)
    fh.seek(pos)
    return h.hexdigest()


# ---------------------------------------------------------------------------
# the addition record
# ---------------------------------------------------------------------------

@dataclass
class AddedFile:
    name: str
    block_index: int
    offset: int             # relative to the header
    stored_size: int        # csize
    file_size: int          # fsize
    flags: int
    encoding: str
    hash_slot: int
    hash_slot_previous: list[int]    # the four words the slot held before

    def hash_words(self) -> list[int]:
        _start, name_a, name_b = _name_hashes(self.name)
        return [name_a, name_b, 0, self.block_index]

    def block_words(self) -> list[int]:
        return [self.offset, self.stored_size, self.file_size, self.flags]


@dataclass
class Original:
    """The archive as it was before the addition: enough to restore it and
    to recognise the restored bytes."""
    size: int
    archive_size: int
    hash_pos: int
    block_pos: int
    hash_count: int
    block_count: int
    header_offset: int
    sha256: str

    def header(self, shift: int) -> bytes:
        return struct.pack(HEADER_FMT, mpq.MPQ_MAGIC, HEADER_SIZE, self.archive_size, 0,
                           shift, self.hash_pos, self.block_pos, self.hash_count,
                           self.block_count)


@dataclass
class Addition:
    """What add_files() did: the original state and every added file."""
    archive: str
    original: Original
    files: list[AddedFile]
    block_size_shift: int

    def to_dict(self) -> dict:
        return {"original": dict(self.original.__dict__),
                "files": [dict(f.__dict__) for f in self.files],
                "block_size_shift": self.block_size_shift}

    @staticmethod
    def from_dict(archive: str, data: dict) -> "Addition":
        for key in ("original", "files", "block_size_shift"):
            if key not in data:
                raise MpqWriteError(f"addition record has no {key!r}")
        try:
            return Addition(archive, Original(**data["original"]),
                            [AddedFile(**f) for f in data["files"]],
                            int(data["block_size_shift"]))
        except TypeError as exc:
            raise MpqWriteError(f"malformed addition record: {exc}") from None

    @property
    def data_start(self) -> int:
        """Where the added blocks begin: where the first table began."""
        return min(f.offset for f in self.files)


# ---------------------------------------------------------------------------
# finding a slot
# ---------------------------------------------------------------------------

def _probe(hash_words: list[int], name: str) -> tuple[int | None, int | None]:
    """(index of the existing entry for `name`, or None; slot to write to,
    or None). Walks the game's search (0x4155d0): from HashString(name, 0)
    & (count - 1) up to the first FREE slot, passing DELETED slots."""
    count = len(hash_words) // 4
    start, name_a, name_b = _name_hashes(name)
    idx = start & (count - 1)
    reusable = None
    for _ in range(count):
        w = hash_words[idx * 4:idx * 4 + 4]
        if w[3] == FREE:
            return None, reusable if reusable is not None else idx
        if w[0] == name_a and w[1] == name_b and w[3] != DELETED:
            return idx, None
        if w[3] == DELETED and reusable is None:
            reusable = idx
        idx = (idx + 1) & (count - 1)
    return None, reusable       # no FREE slot anywhere in the table


def find_file(fh, hdr: Header, name: str) -> int | None:
    """Block index of `name`, or None when the archive has no such file
    (hash lookup only, like the game's 0x4155d0)."""
    hash_words, _block_words = load_tables(fh, hdr)
    existing, _slot = _probe(hash_words, canonical_name(name))
    return None if existing is None else hash_words[existing * 4 + 3]


# ---------------------------------------------------------------------------
# encoding one file
# ---------------------------------------------------------------------------

def encode_file(name: str, data: bytes, offset: int, sector_size: int,
                encoding: str = SECTORED) -> tuple[bytes, int]:
    """The stored bytes of one file placed at `offset` (relative to the
    header), and its block flags."""
    if encoding not in ENCODINGS:
        raise MpqWriteError(f"unknown encoding {encoding!r}; one of {', '.join(ENCODINGS)}")
    if not data:
        raise MpqWriteError(f"{name!r}: an empty file is not written")
    if len(data) < 4:
        raise MpqWriteError(f"{name!r}: files under 4 bytes are not written (a reader treats "
                            "them as unencrypted, StormLib's rule)")
    if len(data) > 0xFFFFFFFF or offset + len(data) + 8 > 0xFFFFFFFF:
        raise MpqWriteError(f"{name!r}: too large for an MPQ v1 archive")
    key = file_key(name, offset, len(data))
    flags = mpq.FLAG_EXISTS | mpq.FLAG_ENCRYPTED | mpq.FLAG_KEY_ADJUSTED
    sectors = [data[i:i + sector_size] for i in range(0, len(data), sector_size)]
    body = b"".join(_encrypt_bytes(s, key + i) for i, s in enumerate(sectors))
    if encoding == SECTORED:
        flags |= mpq.FLAG_COMPRESS
        table = [4 * (len(sectors) + 1)]
        for s in sectors:
            table.append(table[-1] + len(s))
        body = _encrypt_bytes(struct.pack("<%dI" % len(table), *table), key - 1) + body
    return body, flags


# ---------------------------------------------------------------------------
# add
# ---------------------------------------------------------------------------

def _layout(hdr: Header, block_words: list[int], file_size: int) -> int:
    """Where the tables start (relative to the header); refuses an archive
    whose two tables are not the last bytes of the file."""
    tables_start = min(hdr.hash_pos, hdr.block_pos)
    tables_end = max(hdr.hash_pos + hdr.hash_bytes, hdr.block_pos + hdr.block_bytes)
    if hdr.header_offset + tables_end != file_size:
        raise MpqWriteError("the hash and block tables are not the last bytes of the archive "
                            f"(they end at {hdr.header_offset + tables_end}, the file has "
                            f"{file_size}); this layout is not written")
    data_end = max((block_words[i] + block_words[i + 1] for i in range(0, len(block_words), 4)),
                   default=0)
    if data_end > tables_start:
        raise MpqWriteError("file data lies behind the tables; this layout is not written")
    return tables_start


def _normalize(files) -> list[tuple[str, bytes]]:
    out = []
    seen = set()
    for name, data in files:
        name = canonical_name(name)
        if name.upper() in seen:
            raise MpqWriteError(f"{name!r} given twice")
        seen.add(name.upper())
        out.append((name, bytes(data)))
    if not out:
        raise MpqWriteError("no files to add")
    return out


def add_files(path: str, files, encoding: str = SECTORED) -> Addition:
    """Add named files to the MPQ v1 archive at `path`, in place.

    files: (name, bytes) pairs. Returns the Addition record strip() needs.
    Every refusal raises MpqWriteError before a byte is written. The write
    itself is not atomic: who needs that writes a copy and renames it
    (tools/bnet/cdkey.py does)."""
    files = _normalize(files)
    with open(path, "r+b") as fh:
        hdr = read_header(fh)
        file_size = os.fstat(fh.fileno()).st_size
        digest = _sha256_file(fh)
        hash_words, block_words = load_tables(fh, hdr)
        check_tables(hash_words, block_words)
        tables_start = _layout(hdr, block_words, file_size)
        pos = tables_start
        added: list[AddedFile] = []
        bodies: list[bytes] = []
        new_hash = list(hash_words)
        new_block = list(block_words)
        for name, data in files:
            existing, slot = _probe(new_hash, name)
            if existing is not None:
                raise MpqWriteError(f"{name!r} already exists in the archive (block "
                                    f"{new_hash[existing * 4 + 3]}); nothing was added")
            if slot is None:
                raise MpqWriteError("the hash table has no free slot left; nothing was added")
            body, flags = encode_file(name, data, pos, hdr.sector_size, encoding)
            added.append(AddedFile(name, len(new_block) // 4, pos, len(body), len(data),
                                   flags, encoding, slot, new_hash[slot * 4:slot * 4 + 4]))
            bodies.append(body)
            new_block += added[-1].block_words()
            new_hash[slot * 4:slot * 4 + 4] = added[-1].hash_words()
            pos += len(body)
        # the tables follow the blocks, in the order the archive already had
        tables = [("hash", mpq.encrypt_words(new_hash, HASH_KEY)),
                  ("block", mpq.encrypt_words(new_block, BLOCK_KEY))]
        if hdr.block_pos < hdr.hash_pos:
            tables.reverse()
        where = {}
        for what, blob in tables:
            where[what] = pos
            pos += len(blob)
        original = Original(file_size, hdr.archive_size, hdr.hash_pos, hdr.block_pos,
                            hdr.hash_count, hdr.block_count, hdr.header_offset, digest)
        fh.seek(hdr.header_offset + tables_start)
        for body in bodies:
            fh.write(body)
        for _what, blob in tables:
            fh.write(blob)
        fh.truncate(hdr.header_offset + pos)
        fh.seek(hdr.header_offset)
        fh.write(hdr.pack(where["hash"], where["block"], pos, len(new_block) // 4))
        fh.flush()
        os.fsync(fh.fileno())
    return Addition(os.path.abspath(path), original, added, hdr.block_size_shift)


# ---------------------------------------------------------------------------
# strip
# ---------------------------------------------------------------------------

def _restored(path: str, record: Addition):
    """Everything strip() needs, checked but nothing written:
    (fh, header bytes to restore, tail bytes from the first table on,
    original). Raises MpqWriteError when the archive is not in the state the
    addition left it."""
    orig = record.original
    fh = open(path, "r+b")
    try:
        hdr = read_header(fh)
        file_size = os.fstat(fh.fileno()).st_size
        if (hdr.header_offset != orig.header_offset or hdr.hash_count != orig.hash_count
                or hdr.block_size_shift != record.block_size_shift):
            raise MpqWriteError("the archive is not the one the record describes "
                                "(header offset, hash table size or sector size differ)")
        hash_words, block_words = load_tables(fh, hdr)
        n = len(record.files)
        if len(block_words) != (orig.block_count + n) * 4 or hdr.block_count != orig.block_count + n:
            raise MpqWriteError(f"the block table holds {hdr.block_count} entries; the original "
                                f"{orig.block_count} plus {n} added were expected")
        restored_hash = list(hash_words)
        for f in record.files:
            if f.block_index < orig.block_count:
                raise MpqWriteError(f"{f.name!r}: record names a block the original already had")
            if hash_words[f.hash_slot * 4:f.hash_slot * 4 + 4] != f.hash_words():
                raise MpqWriteError(f"{f.name!r}: hash slot {f.hash_slot} no longer holds its entry")
            if block_words[f.block_index * 4:f.block_index * 4 + 4] != f.block_words():
                raise MpqWriteError(f"{f.name!r}: block {f.block_index} no longer holds its entry")
            restored_hash[f.hash_slot * 4:f.hash_slot * 4 + 4] = list(f.hash_slot_previous)
        restored_block = block_words[:orig.block_count * 4]
        check_tables(restored_hash, restored_block)
        tables_start = min(orig.hash_pos, orig.block_pos)
        tables_end = max(orig.hash_pos + orig.hash_count * 16,
                         orig.block_pos + orig.block_count * 16)
        if tables_start != record.data_start or orig.header_offset + tables_end != orig.size:
            raise MpqWriteError("the record's original tables do not fit its original size")
        if min(hdr.hash_pos, hdr.block_pos) != record.data_start + sum(
                f.stored_size for f in record.files):
            raise MpqWriteError("the tables are not where the addition put them")
        tail = bytearray(orig.size - orig.header_offset - tables_start)
        tail[orig.hash_pos - tables_start:orig.hash_pos - tables_start + orig.hash_count * 16] = \
            mpq.encrypt_words(restored_hash, HASH_KEY)
        tail[orig.block_pos - tables_start:orig.block_pos - tables_start + orig.block_count * 16] = \
            mpq.encrypt_words(restored_block, BLOCK_KEY)
        header = orig.header(record.block_size_shift)
        h = hashlib.sha256()

        def stream(start: int, length: int) -> None:
            fh.seek(start)
            left = length
            while left > 0:
                chunk = fh.read(min(1 << 20, left))
                if not chunk:
                    raise MpqWriteError("the archive is shorter than the record says")
                h.update(chunk)
                left -= len(chunk)

        stream(0, orig.header_offset)            # whatever precedes the header
        h.update(header)
        stream(orig.header_offset + HEADER_SIZE, tables_start - HEADER_SIZE)
        h.update(tail)
        if h.hexdigest() != orig.sha256:
            raise MpqWriteError("stripping would not give the original archive back: SHA-256 of the "
                                "result differs from the recorded original; nothing was written")
        return fh, header, tail, orig, tables_start
    except BaseException:
        fh.close()
        raise


def stripped_sha256(path: str, record: Addition) -> str:
    """The SHA-256 the archive would have after strip(), without writing."""
    fh, _header, _tail, _orig, _start = _restored(path, record)
    fh.close()
    return record.original.sha256


def strip(path: str, record: Addition) -> None:
    """Undo add_files(): the archive is byte for byte what it was before
    (its SHA-256 is checked before anything is written)."""
    fh, header, tail, orig, tables_start = _restored(path, record)
    try:
        fh.seek(orig.header_offset)
        fh.write(header)
        fh.seek(orig.header_offset + tables_start)
        fh.write(tail)
        fh.truncate(orig.size)
        fh.flush()
        os.fsync(fh.fileno())
    finally:
        fh.close()


# ---------------------------------------------------------------------------
# check an addition with the reader
# ---------------------------------------------------------------------------

def check_with_reader(path: str, record: Addition, contents=None) -> mpq.MpqArchive:
    """tools/mpq.py must resolve every added name to the recorded block and
    read the given bytes (default: no check of content). Returns the open
    archive so the caller can read the other files."""
    with open(path, "rb") as fh:
        a = mpq.MpqArchive(fh, path)
    for f in record.files:
        entry = a.find_hash(f.name)
        if entry is None or entry.block_index != f.block_index:
            raise MpqWriteError(f"tools/mpq.py does not resolve {f.name!r} to block {f.block_index}")
        block = a.blocks[f.block_index]
        if (block.offset, block.csize, block.fsize, block.flags) != (
                f.offset, f.stored_size, f.file_size, f.flags):
            raise MpqWriteError(f"tools/mpq.py sees a different block entry for {f.name!r}")
        if contents is not None and a.read(f.name) != contents[f.name]:
            raise MpqWriteError(f"tools/mpq.py reads different bytes for {f.name!r}")
    if len(a.blocks) != record.original.block_count + len(record.files):
        raise MpqWriteError("tools/mpq.py sees a different number of blocks")
    return a


# ---------------------------------------------------------------------------
# create
# ---------------------------------------------------------------------------

def create_archive(path: str, files, encoding: str = SECTORED, header_at: int = 0,
                   listfile: bool = False, overwrite: bool = False) -> list[AddedFile]:
    """Write a new MPQ v1 archive (header at `header_at`, 0 like the retail
    game archives): stored blocks, then the encrypted hash table, then the
    encrypted block table. With listfile=True a (listfile) naming the other
    files is added. Returns the AddedFile records. Refuses to overwrite."""
    files = _normalize(files)
    if header_at < 0 or header_at % 0x200:
        raise MpqWriteError("the header must sit at a multiple of 0x200")
    if listfile:
        files.append((LISTFILE_NAME, ("\r\n".join(n for n, _ in files) + "\r\n").encode("ascii")))
    count = 4
    while count < 2 * len(files):
        count <<= 1
    shift = 3
    hash_words = [FREE] * (count * 4)
    block_words: list[int] = []
    added: list[AddedFile] = []
    bodies: list[bytes] = []
    pos = HEADER_SIZE
    for name, data in files:
        existing, slot = _probe(hash_words, name)
        if existing is not None or slot is None:
            raise MpqWriteError(f"{name!r}: no hash slot in the new archive")
        body, flags = encode_file(name, data, pos, 512 << shift, encoding)
        added.append(AddedFile(name, len(block_words) // 4, pos, len(body), len(data),
                               flags, encoding, slot, hash_words[slot * 4:slot * 4 + 4]))
        bodies.append(body)
        block_words += added[-1].block_words()
        hash_words[slot * 4:slot * 4 + 4] = added[-1].hash_words()
        pos += len(body)
    where = {"hash": pos}
    tables = mpq.encrypt_words(hash_words, HASH_KEY)
    pos += len(tables)
    where["block"] = pos
    tables += mpq.encrypt_words(block_words, BLOCK_KEY)
    pos += len(block_words) * 4
    header = Header(header_at, pos, shift, where["hash"], where["block"], count,
                    len(block_words) // 4).pack(where["hash"], where["block"], pos,
                                                 len(block_words) // 4)
    flags = os.O_WRONLY | os.O_CREAT | (os.O_TRUNC if overwrite else os.O_EXCL)
    fd = os.open(path, flags, 0o644)
    try:
        with os.fdopen(fd, "wb") as fh:
            fh.write(bytes(header_at))
            fh.write(header)
            for body in bodies:
                fh.write(body)
            fh.write(tables)
            fh.flush()
            os.fsync(fh.fileno())
    except BaseException:
        if not overwrite:
            with contextlib.suppress(OSError):
                os.unlink(path)
        raise
    return added


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def _pairs(items: list[str], base: str) -> list[tuple[str, bytes]]:
    out = []
    for item in items:
        name, sep, rel = item.partition("=")
        if not sep:
            raise MpqWriteError(f"{item!r}: expected NAME=FILE")
        with open(os.path.join(base, rel), "rb") as fh:
            out.append((name, fh.read()))
    return out


def cmd_info(path: str) -> int:
    with open(path, "rb") as fh:
        hdr = read_header(fh)
        hash_words, block_words = load_tables(fh, hdr)
        check_tables(hash_words, block_words)
    used = sum(1 for i in range(0, len(hash_words), 4) if hash_words[i + 3] not in (FREE, DELETED))
    deleted = sum(1 for i in range(0, len(hash_words), 4) if hash_words[i + 3] == DELETED)
    size = os.path.getsize(path)
    print(f"archive      : {path}")
    print(f"size on disk : {size:,}")
    print(f"header at    : {hdr.header_offset:#x} (v1, sector {hdr.sector_size:#x})")
    print(f"archive size : {hdr.archive_size:,}")
    print(f"hash table   : pos={hdr.hash_pos:#x} entries={hdr.hash_count:,} used={used:,} "
          f"deleted={deleted:,} free={hdr.hash_count - used - deleted:,}")
    print(f"block table  : pos={hdr.block_pos:#x} entries={hdr.block_count:,}")
    try:
        start = _layout(hdr, block_words, size)
        print(f"writable     : yes (tables start at {start:#x}; new blocks go there)")
    except MpqWriteError as exc:
        print(f"writable     : no ({exc})")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="mpq_write.py", description="MPQ v1 writer")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("info", help="header, tables and whether add can write the archive")
    p.add_argument("archive")
    p = sub.add_parser("add", help="add NAME=FILE pairs in place and record it")
    p.add_argument("archive")
    p.add_argument("--receipt", required=True, help="where the addition record is written")
    p.add_argument("--encoding", choices=ENCODINGS, default=SECTORED)
    p.add_argument("pairs", nargs="+", metavar="NAME=FILE")
    p = sub.add_parser("strip", help="undo the addition a record describes")
    p.add_argument("archive")
    p.add_argument("receipt")
    p = sub.add_parser("create", help="write a new archive from NAME=FILE pairs")
    p.add_argument("archive")
    p.add_argument("--header-at", type=lambda s: int(s, 0), default=0)
    p.add_argument("--encoding", choices=ENCODINGS, default=SECTORED)
    p.add_argument("--listfile", action="store_true")
    p.add_argument("--overwrite", action="store_true")
    p.add_argument("pairs", nargs="+", metavar="NAME=FILE")
    args = ap.parse_args(argv)
    try:
        if args.cmd == "info":
            return cmd_info(args.archive)
        if args.cmd == "add":
            if os.path.islink(args.archive):
                raise MpqWriteError(f"{args.archive} is a symbolic link; it is never written through")
            record = add_files(args.archive, _pairs(args.pairs, os.path.dirname(args.archive)
                                                    or "."), args.encoding)
            check_with_reader(args.archive, record)
            with open(args.receipt, "x") as fh:
                json.dump(record.to_dict(), fh, indent=1)
            for f in record.files:
                print(f"added {f.name} -> block {f.block_index} at {f.offset:#x} "
                      f"({f.stored_size} stored bytes, {f.encoding}); receipt {args.receipt}")
            return 0
        if args.cmd == "strip":
            with open(args.receipt) as fh:
                record = Addition.from_dict(args.archive, json.load(fh))
            if os.path.islink(args.archive):
                raise MpqWriteError(f"{args.archive} is a symbolic link; it is never written through")
            strip(args.archive, record)
            print(f"restored {args.archive} to its original {record.original.size:,} bytes "
                  f"(sha256 {record.original.sha256})")
            return 0
        if args.cmd == "create":
            added = create_archive(args.archive, _pairs(args.pairs, "."), args.encoding,
                                   args.header_at, args.listfile, args.overwrite)
            for f in added:
                print(f"created {f.name} -> block {f.block_index} at {f.offset:#x}")
            return 0
    except (MpqWriteError, mpq.MpqError, OSError, ValueError) as exc:
        print(f"mpq_write: {exc}", file=sys.stderr)
        return 1
    return 2


if __name__ == "__main__":
    sys.exit(main())
