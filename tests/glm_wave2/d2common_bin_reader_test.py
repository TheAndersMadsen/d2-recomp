#!/usr/bin/env python3
"""d2common_bin_reader_test.py — the D2Common .bin READER (wave 44 bench #46,
lane glm2-d2common-bin-reader): parses the compiled excel table payloads back
into named rows/columns and proves the round-trip fixed point

      emit(parse(real_bin)) == real_bin        (byte-identical, sha256-pinned)

against the SAME recovered grammar the landed compiler writes
(runtime/src/excel_compile.c registry — docs/fleet/D2COMMON_SCHEMA.md,
docs/fleet/EXCEL_COMPILE.md). The inverse of the proven compiler: where the
compiler turns txt rows into `u32 count + count x stride` payloads, this
reader turns those payloads back into per-column values, so future table
edits can be diffed bin-vs-bin (compile -> parse -> recompile stability).

Container contract (cache writer 0x006121F0): one u32 LE record count, then
count x stride bytes. No schema header, no record-length field — table
identity comes from the caller (file stem), which is also the format's one
real ambiguity: a renamed .bin is undetectable from bytes alone.

Decode model — last-writer-wins byte ownership:
  * columns are applied in descriptor order like the compiler; each record
    byte is owned by the LAST descriptor whose span covers it (type 26 owns
    one bit: byte `off`, bit `aux % 8`). This resolves the cubemain
    output-container overlap exactly as compile order does: the type-23
    callback writes the whole 84-byte container, then the plain lvl/plvl/
    ilvl and mod columns overwrite their spans inside it (58 of 84 bytes
    per container; the callback keeps the head 9 bytes, the first 3+3
    pre/suf u16 list slots and the five inter-mod gap bytes).
  * the recovered type-23 writers (excel_compile_test.c x_callback) extend
    the descriptor spans: monstats2 0x657010 writes a per-selector count at
    0x15+k (the descriptor byte) plus 12 component-code bytes at 0x26+12k
    and, for selector 15, the 0x25 aggregate; cubemain inputs 0x669080 are
    8-byte subrecords (flags/idx/uid/qual/qty); monpreset 0x659990 keeps
    kind+id at its 3-byte span.
  * bytes no descriptor reaches ("holes") must be zero — the compiler
    memset()s each record before writing; bytes covered by type-26 bits
    must have zero in every unowned bit.

A table is PARSED-CONSISTENT iff every byte is explained (typed column
value, callback subrecord field, canonical padding, or zero hole) AND
emit(parse(bin)) == bin. Anything else is flagged per record/column — never
silently ignored.

Tiers (stdlib-only, deterministic):
  * authored fixtures — synthetic records built through the reader's own
    emitter, parsed back and compared value-for-value; negative cases
    (truncation, bad size, junk-after-NUL, nonzero holes) always run;
  * real tier — the 16 staged reference payloads under
    build/glm2-d2common-bin-reader/bins/ (reflink copies of the
    build/glm2-txt-bin/run-001/bins/ references). SKIPPED — never failed —
    when the sandbox is absent.

Run:  python3 tests/glm_wave2/d2common_bin_reader_test.py
"""
from __future__ import annotations

import hashlib
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BINS_DIR = ROOT / "build" / "glm2-d2common-bin-reader" / "bins"

# ---------------------------------------------------------------------------
# Recovered schemas, embedded verbatim (generated from the
# runtime/src/excel_compile.c registry via
# build/glm2-d2common-bin-reader/schema_dump.c — do not hand-edit).
# Descriptor tuple: (name, exe type, aux, dest offset, width, link/cb VA, sel)
#
SCHEMAS = {
"armor": (424, (
    ("code",10,0,128,4,9878724,0),
    ("namestr",22,0,244,2,6363056,0),
    ("version",3,0,246,2,0,0),
    ("compactsave",6,0,323,1,0,0),
    ("type",15,0,286,2,9881636,0),
    ("type2",15,0,288,2,9881636,0),
    ("hit class",13,0,316,1,9878612,0),
    ("gemapplytype",4,0,318,1,0,0),
    ("levelreq",4,0,319,1,0,0),
    ("magic lvl",4,0,320,1,0,0),
    ("auto prefix",3,0,248,2,0,0),
    ("gamble cost",2,0,212,4,0,0),
    ("alternategfx",9,0,144,4,0,0),
    ("spawnable",4,0,307,1,0,0),
    ("rarity",4,0,252,1,0,0),
    ("level",4,0,253,1,0,0),
    ("mindam",6,0,254,1,0,0),
    ("maxdam",6,0,255,1,0,0),
    ("2handmindam",6,0,258,1,0,0),
    ("2handmaxdam",6,0,259,1,0,0),
    ("minmisdam",4,0,256,1,0,0),
    ("maxmisdam",4,0,257,1,0,0),
    ("minac",2,0,204,4,0,0),
    ("maxac",2,0,208,4,0,0),
    ("block",6,0,273,1,0,0),
    ("absorbs",6,0,270,1,0,0),
    ("rangeadder",6,0,260,1,0,0),
    ("speed",2,0,216,4,0,0),
    ("strbonus",3,0,262,2,0,0),
    ("dexbonus",3,0,264,2,0,0),
    ("reqstr",3,0,266,2,0,0),
    ("reqdex",3,0,268,2,0,0),
    ("invwidth",4,0,271,1,0,0),
    ("invheight",4,0,272,1,0,0),
    ("stackable",4,0,306,1,0,0),
    ("minstack",2,0,228,4,0,0),
    ("maxstack",2,0,232,4,0,0),
    ("spawnstack",2,0,236,4,0,0),
    ("flippyfile",1,31,0,32,0,0),
    ("invfile",1,31,32,32,0,0),
    ("uniqueinvfile",1,31,64,32,0,0),
    ("setinvfile",1,31,96,32,0,0),
    ("durability",6,0,274,1,0,0),
    ("nodurability",4,0,275,1,0,0),
    ("missile",6,0,276,1,0,0),
    ("component",4,0,277,1,0,0),
    ("cost",2,0,224,4,0,0),
    ("normcode",9,0,132,4,0,0),
    ("ubercode",9,0,136,4,0,0),
    ("ultracode",9,0,140,4,0,0),
    ("wclass",9,0,192,4,0,0),
    ("2handedwclass",9,0,196,4,0,0),
    ("1or2handed",6,0,317,1,0,0),
    ("BetterGem",9,0,188,4,0,0),
    ("rArm",6,0,278,1,0,0),
    ("lArm",6,0,279,1,0,0),
    ("torso",6,0,280,1,0,0),
    ("legs",6,0,281,1,0,0),
    ("rspad",6,0,282,1,0,0),
    ("lspad",6,0,283,1,0,0),
    ("2handed",6,0,284,1,0,0),
    ("useable",4,0,285,1,0,0),
    ("subtype",6,0,290,1,0,0),
    ("dropsound",20,0,292,2,9878984,0),
    ("dropsfxframe",4,0,296,1,0,0),
    ("usesound",20,0,294,2,9878984,0),
    ("unique",4,0,297,1,0,0),
    ("quest",4,0,298,1,0,0),
    ("questdiffcheck",4,0,299,1,0,0),
    ("transparent",4,0,300,1,0,0),
    ("transtbl",4,0,301,1,0,0),
    ("lightradius",4,0,303,1,0,0),
    ("belt",4,0,304,1,0,0),
    ("autobelt",4,0,305,1,0,0),
    ("missiletype",3,0,250,2,0,0),
    ("spellicon",6,0,308,1,0,0),
    ("durwarning",4,0,309,1,0,0),
    ("qntwarning",4,0,310,1,0,0),
    ("hasinv",6,0,311,1,0,0),
    ("gemsockets",6,0,312,1,0,0),
    ("gemoffset",2,0,240,4,0,0),
    ("pSpell",2,0,148,4,0,0),
    ("state",20,0,152,2,9878768,0),
    ("cstate1",20,0,154,2,9878768,0),
    ("cstate2",20,0,156,2,9878768,0),
    ("len",25,0,176,4,6493488,0),
    ("stat1",20,0,158,2,9881600,0),
    ("calc1",25,0,164,4,6493488,0),
    ("stat2",20,0,160,2,9881600,0),
    ("calc2",25,0,168,4,6493488,0),
    ("stat3",20,0,162,2,9881600,0),
    ("calc3",25,0,172,4,6493488,0),
    ("spelldesc",4,0,180,1,0,0),
    ("spelldescstr",22,0,182,2,6363056,0),
    ("spelldesccalc",25,0,184,4,6493488,0),
    ("SkipName",4,0,324,1,0,0),
    ("bitfield1",2,0,220,4,0,0),
    ("CharsiMin",4,0,328,1,0,0),
    ("CharsiMax",4,0,345,1,0,0),
    ("CharsiMagicMin",4,0,362,1,0,0),
    ("CharsiMagicMax",4,0,379,1,0,0),
    ("CharsiMagicLvl",4,0,396,1,0,0),
    ("GheedMin",4,0,327,1,0,0),
    ("GheedMax",4,0,344,1,0,0),
    ("GheedMagicMin",4,0,361,1,0,0),
    ("GheedMagicMax",4,0,378,1,0,0),
    ("GheedMagicLvl",4,0,395,1,0,0),
    ("AkaraMin",4,0,326,1,0,0),
    ("AkaraMax",4,0,343,1,0,0),
    ("AkaraMagicMin",4,0,360,1,0,0),
    ("AkaraMagicMax",4,0,377,1,0,0),
    ("AkaraMagicLvl",4,0,394,1,0,0),
    ("FaraMin",4,0,329,1,0,0),
    ("FaraMax",4,0,346,1,0,0),
    ("FaraMagicMin",4,0,363,1,0,0),
    ("FaraMagicMax",4,0,380,1,0,0),
    ("FaraMagicLvl",4,0,397,1,0,0),
    ("LysanderMin",4,0,330,1,0,0),
    ("LysanderMax",4,0,347,1,0,0),
    ("LysanderMagicMin",4,0,364,1,0,0),
    ("LysanderMagicMax",4,0,381,1,0,0),
    ("LysanderMagicLvl",4,0,398,1,0,0),
    ("DrognanMin",4,0,331,1,0,0),
    ("DrognanMax",4,0,348,1,0,0),
    ("DrognanMagicMin",4,0,365,1,0,0),
    ("DrognanMagicMax",4,0,382,1,0,0),
    ("DrognanMagicLvl",4,0,399,1,0,0),
    ("HraltiMin",4,0,332,1,0,0),
    ("HraltiMax",4,0,349,1,0,0),
    ("HraltiMagicMin",4,0,366,1,0,0),
    ("HraltiMagicMax",4,0,383,1,0,0),
    ("HraltiMagicLvl",4,0,400,1,0,0),
    ("AlkorMin",4,0,333,1,0,0),
    ("AlkorMax",4,0,350,1,0,0),
    ("AlkorMagicMin",4,0,367,1,0,0),
    ("AlkorMagicMax",4,0,384,1,0,0),
    ("AlkorMagicLvl",4,0,401,1,0,0),
    ("OrmusMin",4,0,334,1,0,0),
    ("OrmusMax",4,0,351,1,0,0),
    ("OrmusMagicMin",4,0,368,1,0,0),
    ("OrmusMagicMax",4,0,385,1,0,0),
    ("OrmusMagicLvl",4,0,402,1,0,0),
    ("ElzixMin",4,0,335,1,0,0),
    ("ElzixMax",4,0,352,1,0,0),
    ("ElzixMagicMin",4,0,369,1,0,0),
    ("ElzixMagicMax",4,0,386,1,0,0),
    ("ElzixMagicLvl",4,0,403,1,0,0),
    ("AshearaMin",4,0,336,1,0,0),
    ("AshearaMax",4,0,353,1,0,0),
    ("AshearaMagicMin",4,0,370,1,0,0),
    ("AshearaMagicMax",4,0,387,1,0,0),
    ("AshearaMagicLvl",4,0,404,1,0,0),
    ("CainMin",4,0,337,1,0,0),
    ("CainMax",4,0,354,1,0,0),
    ("CainMagicMin",4,0,371,1,0,0),
    ("CainMagicMax",4,0,388,1,0,0),
    ("CainMagicLvl",4,0,405,1,0,0),
    ("HalbuMin",4,0,338,1,0,0),
    ("HalbuMax",4,0,355,1,0,0),
    ("HalbuMagicMin",4,0,372,1,0,0),
    ("HalbuMagicMax",4,0,389,1,0,0),
    ("HalbuMagicLvl",4,0,406,1,0,0),
    ("JamellaMin",4,0,339,1,0,0),
    ("JamellaMax",4,0,356,1,0,0),
    ("JamellaMagicMin",4,0,373,1,0,0),
    ("JamellaMagicMax",4,0,390,1,0,0),
    ("JamellaMagicLvl",4,0,407,1,0,0),
    ("MalahMin",4,0,340,1,0,0),
    ("MalahMax",4,0,357,1,0,0),
    ("MalahMagicMin",4,0,374,1,0,0),
    ("MalahMagicMax",4,0,391,1,0,0),
    ("MalahMagicLvl",4,0,408,1,0,0),
    ("LarzukMin",4,0,341,1,0,0),
    ("LarzukMax",4,0,358,1,0,0),
    ("LarzukMagicMin",4,0,375,1,0,0),
    ("LarzukMagicMax",4,0,392,1,0,0),
    ("LarzukMagicLvl",4,0,409,1,0,0),
    ("DrehyaMin",4,0,342,1,0,0),
    ("DrehyaMax",4,0,359,1,0,0),
    ("DrehyaMagicMin",4,0,376,1,0,0),
    ("DrehyaMagicMax",4,0,393,1,0,0),
    ("DrehyaMagicLvl",4,0,410,1,0,0),
    ("Transmogrify",6,0,313,1,0,0),
    ("TMogType",9,0,200,4,0,0),
    ("TMogMin",6,0,314,1,0,0),
    ("TMogMax",6,0,315,1,0,0),
    ("Transform",4,0,321,1,0,0),
    ("InvTrans",4,0,322,1,0,0),
    ("PermStoreItem",4,0,420,1,0,0),
    ("multibuy",4,0,421,1,0,0),
    ("NightmareUpgrade",9,0,412,4,0,0),
    ("HellUpgrade",9,0,416,4,0,0),
    ("Nameable",4,0,325,1,0,0),
)),
"cubemain": (328, (
    ("enabled",4,0,0,1,0,0),
    ("ladder",4,0,1,1,0,0),
    ("min diff",4,0,2,1,0,0),
    ("op",4,0,4,1,0,0),
    ("param",2,0,8,4,6721760,0),
    ("value",2,0,12,4,0,0),
    ("class",13,0,3,1,9878580,0),
    ("numinputs",4,0,16,1,0,0),
    ("version",3,0,18,2,0,0),
    ("input 1",23,0,20,8,6721664,0),
    ("input 2",23,0,28,8,6721664,1),
    ("input 3",23,0,36,8,6721664,2),
    ("input 4",23,0,44,8,6721664,3),
    ("input 5",23,0,52,8,6721664,4),
    ("input 6",23,0,60,8,6721664,5),
    ("input 7",23,0,68,8,6721664,6),
    ("output",23,0,76,84,6721712,0),
    ("lvl",4,0,85,1,0,0),
    ("plvl",4,0,86,1,0,0),
    ("ilvl",4,0,87,1,0,0),
    ("mod 1",19,0,100,4,9878744,0),
    ("mod 1 chance",4,0,110,1,0,0),
    ("mod 1 param",3,0,104,2,0,0),
    ("mod 1 min",3,0,106,2,0,0),
    ("mod 1 max",3,0,108,2,0,0),
    ("mod 2",19,0,112,4,9878744,0),
    ("mod 2 chance",4,0,122,1,0,0),
    ("mod 2 param",3,0,116,2,0,0),
    ("mod 2 min",3,0,118,2,0,0),
    ("mod 2 max",3,0,120,2,0,0),
    ("mod 3",19,0,124,4,9878744,0),
    ("mod 3 chance",4,0,134,1,0,0),
    ("mod 3 param",3,0,128,2,0,0),
    ("mod 3 min",3,0,130,2,0,0),
    ("mod 3 max",3,0,132,2,0,0),
    ("mod 4",19,0,136,4,9878744,0),
    ("mod 4 chance",4,0,146,1,0,0),
    ("mod 4 param",3,0,140,2,0,0),
    ("mod 4 min",3,0,142,2,0,0),
    ("mod 4 max",3,0,144,2,0,0),
    ("mod 5",19,0,148,4,9878744,0),
    ("mod 5 chance",4,0,158,1,0,0),
    ("mod 5 param",3,0,152,2,0,0),
    ("mod 5 min",3,0,154,2,0,0),
    ("mod 5 max",3,0,156,2,0,0),
    ("output b",23,0,160,84,6721712,1),
    ("b lvl",4,0,169,1,0,0),
    ("b plvl",4,0,170,1,0,0),
    ("b ilvl",4,0,171,1,0,0),
    ("b mod 1",19,0,184,4,9878744,0),
    ("b mod 1 chance",4,0,194,1,0,0),
    ("b mod 1 param",3,0,188,2,0,0),
    ("b mod 1 min",3,0,190,2,0,0),
    ("b mod 1 max",3,0,192,2,0,0),
    ("b mod 2",19,0,196,4,9878744,0),
    ("b mod 2 chance",4,0,206,1,0,0),
    ("b mod 2 param",3,0,200,2,0,0),
    ("b mod 2 min",3,0,202,2,0,0),
    ("b mod 2 max",3,0,204,2,0,0),
    ("b mod 3",19,0,208,4,9878744,0),
    ("b mod 3 chance",4,0,218,1,0,0),
    ("b mod 3 param",3,0,212,2,0,0),
    ("b mod 3 min",3,0,214,2,0,0),
    ("b mod 3 max",3,0,216,2,0,0),
    ("b mod 4",19,0,220,4,9878744,0),
    ("b mod 4 chance",4,0,230,1,0,0),
    ("b mod 4 param",3,0,224,2,0,0),
    ("b mod 4 min",3,0,226,2,0,0),
    ("b mod 4 max",3,0,228,2,0,0),
    ("b mod 5",19,0,232,4,9878744,0),
    ("b mod 5 chance",4,0,242,1,0,0),
    ("b mod 5 param",3,0,236,2,0,0),
    ("b mod 5 min",3,0,238,2,0,0),
    ("b mod 5 max",3,0,240,2,0,0),
    ("output c",23,0,244,84,6721712,2),
    ("c lvl",4,0,253,1,0,0),
    ("c plvl",4,0,254,1,0,0),
    ("c ilvl",4,0,255,1,0,0),
    ("c mod 1",19,0,268,4,9878744,0),
    ("c mod 1 chance",4,0,278,1,0,0),
    ("c mod 1 param",3,0,272,2,0,0),
    ("c mod 1 min",3,0,274,2,0,0),
    ("c mod 1 max",3,0,276,2,0,0),
    ("c mod 2",19,0,280,4,9878744,0),
    ("c mod 2 chance",4,0,290,1,0,0),
    ("c mod 2 param",3,0,284,2,0,0),
    ("c mod 2 min",3,0,286,2,0,0),
    ("c mod 2 max",3,0,288,2,0,0),
    ("c mod 3",19,0,292,4,9878744,0),
    ("c mod 3 chance",4,0,302,1,0,0),
    ("c mod 3 param",3,0,296,2,0,0),
    ("c mod 3 min",3,0,298,2,0,0),
    ("c mod 3 max",3,0,300,2,0,0),
    ("c mod 4",19,0,304,4,9878744,0),
    ("c mod 4 chance",4,0,314,1,0,0),
    ("c mod 4 param",3,0,308,2,0,0),
    ("c mod 4 min",3,0,310,2,0,0),
    ("c mod 4 max",3,0,312,2,0,0),
    ("c mod 5",19,0,316,4,9878744,0),
    ("c mod 5 chance",4,0,326,1,0,0),
    ("c mod 5 param",3,0,320,2,0,0),
    ("c mod 5 min",3,0,322,2,0,0),
    ("c mod 5 max",3,0,324,2,0,0),
)),
"monstats2": (308, (
    ("Id",17,0,0,2,9881284,0),
    ("Height",4,0,11,1,0,0),
    ("overlayHeight",4,0,12,1,0,0),
    ("pixHeight",4,0,13,1,0,0),
    ("SizeX",4,0,8,1,0,0),
    ("SizeY",4,0,9,1,0,0),
    ("spawnCol",4,0,10,1,0,0),
    ("MeleeRng",4,0,14,1,0,0),
    ("BaseW",9,0,16,4,0,0),
    ("HitClass",4,0,20,1,0,0),
    ("HDv",23,0,21,1,6647824,0),
    ("TRv",23,0,22,1,6647824,1),
    ("LGv",23,0,23,1,6647824,2),
    ("Rav",23,0,24,1,6647824,3),
    ("Lav",23,0,25,1,6647824,4),
    ("RHv",23,0,26,1,6647824,5),
    ("LHv",23,0,27,1,6647824,6),
    ("SHv",23,0,28,1,6647824,7),
    ("S1v",23,0,29,1,6647824,8),
    ("S2v",23,0,30,1,6647824,9),
    ("S3v",23,0,31,1,6647824,10),
    ("S4v",23,0,32,1,6647824,11),
    ("S5v",23,0,33,1,6647824,12),
    ("S6v",23,0,34,1,6647824,13),
    ("S7v",23,0,35,1,6647824,14),
    ("S8v",23,0,36,1,6647824,15),
    ("HD",26,0,232,1,0,0),
    ("TR",26,1,232,1,0,0),
    ("LG",26,2,232,1,0,0),
    ("RA",26,3,232,1,0,0),
    ("LA",26,4,232,1,0,0),
    ("RH",26,5,232,1,0,0),
    ("LH",26,6,232,1,0,0),
    ("SH",26,7,232,1,0,0),
    ("S1",26,8,233,1,0,0),
    ("S2",26,9,233,1,0,0),
    ("S3",26,10,233,1,0,0),
    ("S4",26,11,233,1,0,0),
    ("S5",26,12,233,1,0,0),
    ("S6",26,13,233,1,0,0),
    ("S7",26,14,233,1,0,0),
    ("S8",26,15,233,1,0,0),
    ("TotalPieces",4,0,236,1,0,0),
    ("mDT",26,0,240,1,0,0),
    ("mNU",26,1,240,1,0,0),
    ("mWL",26,2,240,1,0,0),
    ("mGH",26,3,240,1,0,0),
    ("mA1",26,4,240,1,0,0),
    ("mA2",26,5,240,1,0,0),
    ("mBL",26,6,240,1,0,0),
    ("mSC",26,7,240,1,0,0),
    ("mS1",26,8,241,1,0,0),
    ("mS2",26,9,241,1,0,0),
    ("mS3",26,10,241,1,0,0),
    ("mS4",26,11,241,1,0,0),
    ("mDD",26,12,241,1,0,0),
    ("mKB",26,13,241,1,0,0),
    ("mSQ",26,14,241,1,0,0),
    ("mRN",26,15,241,1,0,0),
    ("dDT",4,0,244,1,0,0),
    ("dNU",4,0,245,1,0,0),
    ("dWL",4,0,246,1,0,0),
    ("dGH",4,0,247,1,0,0),
    ("dA1",4,0,248,1,0,0),
    ("dA2",4,0,249,1,0,0),
    ("dBL",4,0,250,1,0,0),
    ("dSC",4,0,251,1,0,0),
    ("dS1",4,0,252,1,0,0),
    ("dS2",4,0,253,1,0,0),
    ("dS3",4,0,254,1,0,0),
    ("dS4",4,0,255,1,0,0),
    ("dDD",4,0,256,1,0,0),
    ("dKB",4,0,257,1,0,0),
    ("dSQ",4,0,258,1,0,0),
    ("dRN",4,0,259,1,0,0),
    ("A1mv",26,4,260,1,0,0),
    ("A2mv",26,5,260,1,0,0),
    ("SCmv",26,7,260,1,0,0),
    ("S1mv",26,8,261,1,0,0),
    ("S2mv",26,9,261,1,0,0),
    ("S3mv",26,10,261,1,0,0),
    ("S4mv",26,11,261,1,0,0),
    ("noGfxHitTest",26,0,4,1,0,0),
    ("htTop",3,0,270,2,0,0),
    ("htLeft",3,0,272,2,0,0),
    ("htWidth",3,0,274,2,0,0),
    ("htHeight",3,0,276,2,0,0),
    ("restore",4,0,304,1,0,0),
    ("automapCel",2,0,280,4,0,0),
    ("noMap",26,1,4,1,0,0),
    ("noOvly",26,2,4,1,0,0),
    ("isSel",26,3,4,1,0,0),
    ("alSel",26,4,4,1,0,0),
    ("noSel",26,5,4,1,0,0),
    ("shiftSel",26,6,4,1,0,0),
    ("corpseSel",26,7,4,1,0,0),
    ("revive",26,8,5,1,0,0),
    ("isAtt",26,9,5,1,0,0),
    ("large",26,11,5,1,0,0),
    ("small",26,10,5,1,0,0),
    ("soft",26,12,5,1,0,0),
    ("critter",26,13,5,1,0,0),
    ("inert",26,17,6,1,0,0),
    ("objCol",26,18,6,1,0,0),
    ("deadCol",26,19,6,1,0,0),
    ("unflatDead",26,20,6,1,0,0),
    ("shadow",26,14,5,1,0,0),
    ("noUniqueShift",26,15,5,1,0,0),
    ("compositeDeath",26,16,6,1,0,0),
    ("localBlood",4,0,284,1,0,0),
    ("bleed",4,0,285,1,0,0),
    ("light",4,0,286,1,0,0),
    ("light-r",4,0,287,1,0,0),
    ("light-g",4,0,288,1,0,0),
    ("light-b",4,0,289,1,0,0),
    ("Utrans",4,0,290,1,0,0),
    ("Utrans(N)",4,0,291,1,0,0),
    ("Utrans(H)",4,0,292,1,0,0),
    ("Heart",9,0,296,4,0,0),
    ("BodyPart",9,0,300,4,0,0),
    ("InfernoLen",4,0,264,1,0,0),
    ("InfernoAnim",4,0,265,1,0,0),
    ("InfernoRollback",4,0,266,1,0,0),
    ("ResurrectMode",13,0,267,1,9878620,0),
    ("ResurrectSkill",20,0,268,2,9881548,0),
)),
"skills": (572, (
    ("skill",17,0,0,2,9881548,0),
    ("charclass",13,0,12,1,9878580,0),
    ("skilldesc",20,0,404,2,9881536,0),
    ("srvstfunc",3,0,44,2,0,0),
    ("srvdofunc",3,0,46,2,0,0),
    ("srvprgfunc1",3,0,48,2,0,0),
    ("srvprgfunc2",3,0,50,2,0,0),
    ("srvprgfunc3",3,0,52,2,0,0),
    ("prgcalc1",25,0,56,4,6364112,0),
    ("prgcalc2",25,0,60,4,6364112,0),
    ("prgcalc3",25,0,64,4,6364112,0),
    ("prgdam",4,0,68,1,0,0),
    ("srvmissile",20,0,70,2,9881496,0),
    ("srvmissilea",20,0,72,2,9881496,0),
    ("srvmissileb",20,0,74,2,9881496,0),
    ("srvmissilec",20,0,76,2,9881496,0),
    ("srvoverlay",20,0,78,2,9881576,0),
    ("lob",26,1,4,1,0,0),
    ("decquant",26,0,4,1,0,0),
    ("immediate",26,15,5,1,0,0),
    ("aurafilter",2,0,80,4,0,0),
    ("aurastate",20,0,128,2,9878768,0),
    ("auratargetstate",20,0,130,2,9878768,0),
    ("auralencalc",25,0,96,4,6364112,0),
    ("aurarangecalc",25,0,100,4,6364112,0),
    ("aurastat1",20,0,84,2,9881600,0),
    ("aurastatcalc1",25,0,104,4,6364112,0),
    ("aurastat2",20,0,86,2,9881600,0),
    ("aurastatcalc2",25,0,108,4,6364112,0),
    ("aurastat3",20,0,88,2,9881600,0),
    ("aurastatcalc3",25,0,112,4,6364112,0),
    ("aurastat4",20,0,90,2,9881600,0),
    ("aurastatcalc4",25,0,116,4,6364112,0),
    ("aurastat5",20,0,92,2,9881600,0),
    ("aurastatcalc5",25,0,120,4,6364112,0),
    ("aurastat6",20,0,94,2,9881600,0),
    ("aurastatcalc6",25,0,124,4,6364112,0),
    ("auraevent1",20,0,132,2,9878696,0),
    ("auraeventfunc1",3,0,138,2,0,0),
    ("auraevent2",20,0,134,2,9878696,0),
    ("auraeventfunc2",3,0,140,2,0,0),
    ("auraevent3",20,0,136,2,9878696,0),
    ("auraeventfunc3",3,0,142,2,0,0),
    ("auratgtevent",20,0,144,2,9878696,0),
    ("auratgteventfunc",3,0,146,2,0,0),
    ("passivestate",20,0,148,2,9878768,0),
    ("passiveitype",15,0,150,2,9881636,0),
    ("passivestat1",20,0,152,2,9881600,0),
    ("passivecalc1",25,0,164,4,6364112,0),
    ("passivestat2",20,0,154,2,9881600,0),
    ("passivecalc2",25,0,168,4,6364112,0),
    ("passivestat3",20,0,156,2,9881600,0),
    ("passivecalc3",25,0,172,4,6364112,0),
    ("passivestat4",20,0,158,2,9881600,0),
    ("passivecalc4",25,0,176,4,6364112,0),
    ("passivestat5",20,0,160,2,9881600,0),
    ("passivecalc5",25,0,180,4,6364112,0),
    ("passiveevent",20,0,184,2,9878696,0),
    ("passiveeventfunc",3,0,186,2,0,0),
    ("summon",20,0,188,2,9881260,0),
    ("pettype",21,0,190,1,9881628,0),
    ("summode",13,0,191,1,9878620,0),
    ("petmax",25,0,192,4,6364112,0),
    ("sumskill1",20,0,196,2,9881548,0),
    ("sumsk1calc",25,0,208,4,6364112,0),
    ("sumskill2",20,0,198,2,9881548,0),
    ("sumsk2calc",25,0,212,4,6364112,0),
    ("sumskill3",20,0,200,2,9881548,0),
    ("sumsk3calc",25,0,216,4,6364112,0),
    ("sumskill4",20,0,202,2,9881548,0),
    ("sumsk4calc",25,0,220,4,6364112,0),
    ("sumskill5",20,0,204,2,9881548,0),
    ("sumsk5calc",25,0,224,4,6364112,0),
    ("sumumod",3,0,228,2,0,0),
    ("sumoverlay",20,0,230,2,9881576,0),
    ("cltmissile",20,0,232,2,9881496,0),
    ("cltmissilea",20,0,234,2,9881496,0),
    ("cltmissileb",20,0,236,2,9881496,0),
    ("cltmissilec",20,0,238,2,9881496,0),
    ("cltmissiled",20,0,240,2,9881496,0),
    ("cltstfunc",3,0,242,2,0,0),
    ("cltdofunc",3,0,244,2,0,0),
    ("cltprgfunc1",3,0,246,2,0,0),
    ("cltprgfunc2",3,0,248,2,0,0),
    ("cltprgfunc3",3,0,250,2,0,0),
    ("stsuccessonly",26,12,5,1,0,0),
    ("stsound",20,0,252,2,9878984,0),
    ("stsoundclass",20,0,254,2,9878984,0),
    ("stsounddelay",26,13,5,1,0,0),
    ("weaponsnd",26,14,5,1,0,0),
    ("dosound",20,0,256,2,9878984,0),
    ("dosound a",20,0,258,2,9878984,0),
    ("dosound b",20,0,260,2,9878984,0),
    ("tgtsound",20,0,266,2,9878984,0),
    ("tgtoverlay",20,0,264,2,9881576,0),
    ("castoverlay",20,0,262,2,9881576,0),
    ("cltoverlaya",20,0,272,2,9881576,0),
    ("cltoverlayb",20,0,274,2,9881576,0),
    ("prgsound",20,0,270,2,9878984,0),
    ("prgoverlay",20,0,268,2,9881576,0),
    ("cltcalc1",25,0,276,4,6364112,0),
    ("cltcalc2",25,0,280,4,6364112,0),
    ("cltcalc3",25,0,284,4,6364112,0),
    ("warp",26,38,8,1,0,0),
    ("anim",13,0,16,1,9878628,0),
    ("seqtrans",13,0,18,1,9878628,0),
    ("monanim",13,0,17,1,9878620,0),
    ("seqnum",4,0,19,1,0,0),
    ("seqinput",4,0,22,1,0,0),
    ("range",13,0,20,1,2516582401,0),
    ("weapsel",4,0,360,1,0,0),
    ("itypea1",15,0,24,2,9881636,0),
    ("itypea2",15,0,26,2,9881636,0),
    ("itypea3",15,0,28,2,9881636,0),
    ("etypea1",15,0,36,2,9881636,0),
    ("etypea2",15,0,38,2,9881636,0),
    ("itypeb1",15,0,30,2,9881636,0),
    ("itypeb2",15,0,32,2,9881636,0),
    ("itypeb3",15,0,34,2,9881636,0),
    ("etypeb1",15,0,40,2,9881636,0),
    ("etypeb2",15,0,42,2,9881636,0),
    ("maxlvl",3,0,300,2,0,0),
    ("progressive",26,2,4,1,0,0),
    ("finishing",26,3,4,1,0,0),
    ("prgstack",26,7,4,1,0,0),
    ("InTown",26,8,5,1,0,0),
    ("ResultFlags",3,0,302,2,0,0),
    ("HitFlags",8,0,304,4,0,0),
    ("HitClass",8,0,308,4,0,0),
    ("Kick",26,9,5,1,0,0),
    ("passive",26,4,4,1,0,0),
    ("aura",26,5,4,1,0,0),
    ("periodic",26,6,4,1,0,0),
    ("perdelay",25,0,296,4,6364112,0),
    ("general",26,35,8,1,0,0),
    ("scroll",26,36,8,1,0,0),
    ("ItemEffect",3,0,362,2,0,0),
    ("ItemCltEffect",3,0,364,2,0,0),
    ("ItemTgtDo",26,29,7,1,0,0),
    ("ItemCheckStart",26,33,8,1,0,0),
    ("ItemCltCheckStart",26,34,8,1,0,0),
    ("ItemTarget",4,0,288,1,0,0),
    ("ItemCastSound",20,0,290,2,9878984,0),
    ("ItemCastOverlay",20,0,292,2,9881576,0),
    ("InGame",26,10,5,1,0,0),
    ("lineofsight",4,0,399,1,0,0),
    ("attackrank",4,0,398,1,0,0),
    ("noammo",26,16,6,1,0,0),
    ("enhanceable",26,17,6,1,0,0),
    ("durability",26,18,6,1,0,0),
    ("UseAttackRate",26,19,6,1,0,0),
    ("SelectProc",4,0,21,1,0,0),
    ("TargetableOnly",26,20,6,1,0,0),
    ("SearchEnemyXY",26,21,6,1,0,0),
    ("SearchEnemyNear",26,22,6,1,0,0),
    ("SearchOpenXY",26,23,6,1,0,0),
    ("TargetCorpse",26,24,7,1,0,0),
    ("TargetPet",26,25,7,1,0,0),
    ("TargetAlly",26,26,7,1,0,0),
    ("TargetItem",26,27,7,1,0,0),
    ("AttackNoMana",26,28,7,1,0,0),
    ("leftskill",26,30,7,1,0,0),
    ("interrupt",26,31,7,1,0,0),
    ("TgtPlaceCheck",26,32,8,1,0,0),
    ("repeat",26,11,5,1,0,0),
    ("skpoints",25,0,368,4,6364112,0),
    ("reqlevel",3,0,372,2,0,0),
    ("reqstr",3,0,374,2,0,0),
    ("reqdex",3,0,376,2,0,0),
    ("reqint",3,0,378,2,0,0),
    ("reqvit",3,0,380,2,0,0),
    ("reqskill1",20,0,382,2,9881548,0),
    ("reqskill2",20,0,384,2,9881548,0),
    ("reqskill3",20,0,386,2,9881548,0),
    ("delay",25,0,400,4,6364112,0),
    ("usemanaondo",26,37,8,1,0,0),
    ("startmana",3,0,388,2,0,0),
    ("minmana",3,0,390,2,0,0),
    ("manashift",3,0,392,2,0,0),
    ("mana",3,0,394,2,0,0),
    ("lvlmana",3,0,396,2,0,0),
    ("Param1",2,0,328,4,0,0),
    ("Param2",2,0,332,4,0,0),
    ("Param3",2,0,336,4,0,0),
    ("Param4",2,0,340,4,0,0),
    ("Param5",2,0,344,4,0,0),
    ("Param6",2,0,348,4,0,0),
    ("Param7",2,0,352,4,0,0),
    ("Param8",2,0,356,4,0,0),
    ("calc1",25,0,312,4,6364112,0),
    ("calc2",25,0,316,4,6364112,0),
    ("calc3",25,0,320,4,6364112,0),
    ("calc4",25,0,324,4,6364112,0),
    ("ToHit",2,0,408,4,0,0),
    ("LevToHit",2,0,412,4,0,0),
    ("ToHitCalc",25,0,416,4,6364112,0),
    ("HitShift",4,0,420,1,0,0),
    ("SrcDam",4,0,421,1,0,0),
    ("MinDam",2,0,424,4,0,0),
    ("MinLevDam1",2,0,432,4,0,0),
    ("MinLevDam2",2,0,436,4,0,0),
    ("MinLevDam3",2,0,440,4,0,0),
    ("MinLevDam4",2,0,444,4,0,0),
    ("MinLevDam5",2,0,448,4,0,0),
    ("MaxDam",2,0,428,4,0,0),
    ("MaxLevDam1",2,0,452,4,0,0),
    ("MaxLevDam2",2,0,456,4,0,0),
    ("MaxLevDam3",2,0,460,4,0,0),
    ("MaxLevDam4",2,0,464,4,0,0),
    ("MaxLevDam5",2,0,468,4,0,0),
    ("DmgSymPerCalc",25,0,472,4,6364112,0),
    ("EType",13,0,476,1,9878604,0),
    ("EMin",2,0,480,4,0,0),
    ("EMinLev1",2,0,488,4,0,0),
    ("EMinLev2",2,0,492,4,0,0),
    ("EMinLev3",2,0,496,4,0,0),
    ("EMinLev4",2,0,500,4,0,0),
    ("EMinLev5",2,0,504,4,0,0),
    ("EMax",2,0,484,4,0,0),
    ("EMaxLev1",2,0,508,4,0,0),
    ("EMaxLev2",2,0,512,4,0,0),
    ("EMaxLev3",2,0,516,4,0,0),
    ("EMaxLev4",2,0,520,4,0,0),
    ("EMaxLev5",2,0,524,4,0,0),
    ("EDmgSymPerCalc",25,0,528,4,6364112,0),
    ("ELen",2,0,532,4,0,0),
    ("ELevLen1",2,0,536,4,0,0),
    ("ELevLen2",2,0,540,4,0,0),
    ("ELevLen3",2,0,544,4,0,0),
    ("ELenSymPerCalc",25,0,548,4,6364112,0),
    ("restrict",4,0,552,1,0,0),
    ("state1",20,0,554,2,9878768,0),
    ("state2",20,0,556,2,9878768,0),
    ("state3",20,0,558,2,9878768,0),
    ("aitype",4,0,560,1,0,0),
    ("aibonus",3,0,562,2,0,0),
    ("cost mult",2,0,564,4,0,0),
    ("cost add",2,0,568,4,0,0),
)),
"states": (60, (
    ("state",17,0,0,2,9878768,0),
    ("group",3,0,30,2,0,0),
    ("nosend",26,0,16,1,0,0),
    ("hide",26,2,16,1,0,0),
    ("transform",26,3,16,1,0,0),
    ("aura",26,1,16,1,0,0),
    ("pgsv",26,4,16,1,0,0),
    ("active",26,5,16,1,0,0),
    ("remhit",26,6,16,1,0,0),
    ("damblue",26,7,16,1,0,0),
    ("damred",26,8,17,1,0,0),
    ("attblue",26,9,17,1,0,0),
    ("attred",26,10,17,1,0,0),
    ("curse",26,11,17,1,0,0),
    ("curable",26,12,17,1,0,0),
    ("plrstaydeath",26,13,17,1,0,0),
    ("monstaydeath",26,14,17,1,0,0),
    ("bossstaydeath",26,15,17,1,0,0),
    ("disguise",26,16,18,1,0,0),
    ("bossinv",26,37,20,1,0,0),
    ("meleeonly",26,38,20,1,0,0),
    ("restrict",26,17,18,1,0,0),
    ("blue",26,18,18,1,0,0),
    ("armblue",26,19,18,1,0,0),
    ("rfblue",26,20,18,1,0,0),
    ("rcblue",26,21,18,1,0,0),
    ("rlblue",26,22,18,1,0,0),
    ("rpblue",26,23,18,1,0,0),
    ("stambarblue",26,24,19,1,0,0),
    ("armred",26,25,19,1,0,0),
    ("rfred",26,26,19,1,0,0),
    ("rcred",26,27,19,1,0,0),
    ("rlred",26,28,19,1,0,0),
    ("rpred",26,29,19,1,0,0),
    ("exp",26,30,19,1,0,0),
    ("shatter",26,31,19,1,0,0),
    ("life",26,32,20,1,0,0),
    ("udead",26,33,20,1,0,0),
    ("green",26,34,20,1,0,0),
    ("nooverlays",26,35,20,1,0,0),
    ("notondead",26,39,20,1,0,0),
    ("noclear",26,36,20,1,0,0),
    ("overlay1",20,0,2,2,9881576,0),
    ("overlay2",20,0,4,2,9881576,0),
    ("overlay3",20,0,6,2,9881576,0),
    ("overlay4",20,0,8,2,9881576,0),
    ("pgsvoverlay",20,0,14,2,9881576,0),
    ("castoverlay",20,0,10,2,9881576,0),
    ("removerlay",20,0,12,2,9881576,0),
    ("stat",20,0,24,2,9881600,0),
    ("setfunc",3,0,26,2,0,0),
    ("remfunc",3,0,28,2,0,0),
    ("missile",20,0,58,2,9881496,0),
    ("skill",20,0,56,2,9878688,0),
    ("colorpri",4,0,32,1,0,0),
    ("colorshift",4,0,33,1,0,0),
    ("light-r",4,0,34,1,0,0),
    ("light-g",4,0,35,1,0,0),
    ("light-b",4,0,36,1,0,0),
    ("onsound",20,0,38,2,9878984,0),
    ("offsound",20,0,40,2,9878984,0),
    ("itemtype",15,0,42,2,9881636,0),
    ("itemtrans",13,0,44,1,9881060,0),
    ("gfxtype",4,0,45,1,0,0),
    ("gfxclass",3,0,46,2,0,0),
    ("cltevent",20,0,48,2,9878696,0),
    ("clteventfunc",3,0,50,2,0,0),
    ("cltactivefunc",3,0,52,2,0,0),
    ("srvactivefunc",3,0,54,2,0,0),
)),
"monpreset": (4, (
    ("Act",4,0,0,1,0,0),
    ("Place",23,0,1,3,6658448,0),
)),
"experience": (32, (
    ("Amazon",2,0,0,4,0,0),
    ("Sorceress",2,0,4,4,0,0),
    ("Necromancer",2,0,8,4,0,0),
    ("Paladin",2,0,12,4,0,0),
    ("Barbarian",2,0,16,4,0,0),
    ("Druid",2,0,20,4,0,0),
    ("Assassin",2,0,24,4,0,0),
    ("ExpRatio",2,0,28,4,0,0),
)),
"books": (32, (
    ("name",22,0,0,2,6363056,0),
    ("scrollspellcode",9,0,24,4,0,0),
    ("bookspellcode",9,0,28,4,0,0),
    ("pSpell",2,0,4,4,0,0),
    ("scrollskill",19,0,8,4,9881548,0),
    ("bookskill",19,0,12,4,9881548,0),
    ("spellicon",4,0,2,1,0,0),
    ("basecost",2,0,16,4,0,0),
    ("costpercharge",2,0,20,4,0,0),
)),
"lvlmaze": (28, (
    ("Level",2,0,0,4,0,0),
    ("Rooms",2,0,4,4,0,0),
    ("Rooms(N)",2,0,8,4,0,0),
    ("Rooms(H)",2,0,12,4,0,0),
    ("SizeX",2,0,16,4,0,0),
    ("SizeY",2,0,20,4,0,0),
    ("Merge",2,0,24,4,0,0),
)),
"monseq": (6, (
    ("sequence",17,0,0,2,9881516,0),
    ("mode",13,0,2,1,9878620,0),
    ("frame",4,0,3,1,0,0),
    ("dir",4,0,4,1,0,0),
    ("event",4,0,5,1,0,0),
)),
"montype": (12, (
    ("type",17,0,0,2,9881704,0),
    ("equiv1",20,0,2,2,9881704,0),
    ("equiv2",20,0,4,2,9881704,0),
    ("equiv3",20,0,6,2,9881704,0),
    ("strsing",22,0,8,2,6363056,0),
    ("strplur",22,0,10,2,6363056,0),
)),
"events": (2, (
    ("event",17,0,0,2,9878696,0),
)),
"monai": (2, (
    ("AI",17,0,0,2,9878716,0),
)),
"misscalc": (4, (
    ("code",10,0,0,4,9878668,0),
)),
}
# ---------------------------------------------------------------------------

# weapons/misc alias armor's shared 193-column items schema (the exe
# instantiates it three times; loader 0x006315D0 compiles all three).
ALIAS = {"weapons": "armor", "misc": "armor"}

# Recovered type-23 writer VAs (docs/fleet/D2COMMON_SCHEMA.md appendix;
# bodies in excel_compile_test.c x_callback).
CB_MONPRESET = 0x659990
CB_MONSTATS2 = 0x657010
CB_CUBE_IN = 0x669080
CB_CUBE_OUT = 0x6690B0

# Census count axis (docs/fleet/BIN_STRUCTS.md run-001): exact or rows-1.
EXPECT_COUNT = {
    "armor": 202, "weapons": 306, "misc": 151, "cubemain": 151,
    "monstats2": 609, "skills": 357, "states": 185, "experience": 101,
    "books": 3, "lvlmaze": 81, "monseq": 1010, "montype": 59,
    "events": 13, "monai": 148, "misscalc": 43, "monpreset": 229,
}
# Strides per docs/fleet/D2COMMON_SCHEMA.md (independent size validation).
EXPECT_STRIDE = {
    "armor": 424, "weapons": 424, "misc": 424, "cubemain": 328,
    "monstats2": 308, "skills": 572, "states": 60, "experience": 32,
    "books": 32, "lvlmaze": 28, "monseq": 6, "montype": 12, "events": 2,
    "monai": 2, "misscalc": 4, "monpreset": 4,
}

TABLES = list(EXPECT_STRIDE)  # the 16-table lane scope (14 schemas + alias)


class Plan:
    """Resolved byte/bit ownership for one table (built once)."""

    def __init__(self, name):
        real = ALIAS.get(name, name)
        stride, cols = SCHEMAS[real]
        self.name = name
        self.stride = stride
        self.cols = cols
        self.byte_owner = {}   # byte offset -> (col index, "col"|"cb")
        self.bit_owner = {}    # (byte, bit) -> col index
        self.col_bytes = {}    # col index -> sorted owned byte offsets
        for ci, (nm, typ, aux, off, wid, link, sel) in enumerate(cols):
            if typ == 26:
                self.bit_owner[(off, aux % 8)] = ci
                self.col_bytes[ci] = [off]
                continue
            spans = [(off, wid)]
            if typ == 23 and link == CB_MONSTATS2:
                spans.append((0x26 + 12 * sel, 12))
                if sel == 15:
                    spans.append((0x25, 1))
            owned = []
            for b0, w in spans:
                for b in range(b0, min(b0 + w, stride)):
                    self.byte_owner[b] = (ci, "cb" if typ == 23 else "col")
                    owned.append(b)
            self.col_bytes[ci] = sorted(owned)
        # last-writer-wins pruning: a byte belongs only to the column that
        # owns it finally (plain cols overwrite callback bytes inside the
        # cubemain output containers)
        for ci in self.col_bytes:
            self.col_bytes[ci] = [b for b in self.col_bytes[ci]
                                  if self.byte_owner.get(b, (None,))[0] == ci]
        self.holes = [b for b in range(stride)
                      if b not in self.byte_owner
                      and b not in {o for (o, _t) in self.bit_owner}]

    def col(self, ci):
        return self.cols[ci]

    def index(self, col_name):
        for ci, c in enumerate(self.cols):
            if c[0] == col_name:
                return ci
        raise KeyError(col_name)


_PLANS = {}


def plan_for(name):
    if name not in _PLANS:
        _PLANS[name] = Plan(name)
    return _PLANS[name]


def _decode_col(col, rec):
    """Decode one column span into (value, padding_is_canonical)."""
    nm, typ, aux, off, wid, link, sel = col
    if typ == 23:
        return _decode_cb(col, rec)
    raw = bytes(rec[off:off + wid])
    if typ == 1:  # inline string, NUL-padded, width includes the NUL
        head = raw.split(b"\0", 1)
        return head[0].decode("latin-1"), all(b == 0 for b in head[1])
    if typ in (9, 10):  # 4-char inline code, SPACE-padded
        val = raw.rstrip(b" ").decode("latin-1")
        return val, all(b == 0x20 for b in raw[len(val):])
    if typ == 26:  # one bit: byte = off (transcription-folded), bit = aux%8
        return (raw[0] >> (aux % 8)) & 1, True
    if typ in (2, 8, 19, 25):  # decimal integer, 4 bytes
        return struct.unpack("<I", raw)[0], True
    if typ in (3, 17, 20, 22):  # 2-byte integers / ids
        return struct.unpack("<H", raw)[0], True
    if typ in (4, 6, 13, 15, 21):  # 1-byte integers / ids
        return raw[0], True
    raise AssertionError(f"unhandled exe type {typ} on {nm}")


def _decode_cb(col, rec):
    """Decode a type-23 callback span (recovered writer layouts)."""
    nm, typ, aux, off, wid, link, sel = col
    if link == CB_MONPRESET:  # kind u8 + id u16 inside the 3-byte span
        return {"kind": rec[off],
                "id": struct.unpack_from("<H", rec, off + 1)[0]}, True
    if link == CB_MONSTATS2:  # count byte + 12 codes (+ sel-15 aggregate)
        cnt = rec[0x15 + sel]
        win = [rec[0x26 + 12 * sel + i] for i in range(12)]
        val = {"count": cnt,
               "codes": list(win[:cnt]),
               "unused_ff": all(c == 0xFF for c in win[cnt:])}
        if sel == 15:
            val["aggregate"] = rec[0x25]
        return val, True
    if link == CB_CUBE_IN:  # 8-byte input subrecord
        flags, idx, uid = struct.unpack_from("<HHH", rec, off)
        return {"flags": flags, "idx": idx, "uid": uid,
                "qual": rec[off + 6], "qty": rec[off + 7]}, True
    if link == CB_CUBE_OUT:  # callback-owned bytes of the 84-B container
        plan = plan_for("cubemain")
        owned = plan.col_bytes[plan.index(col[0])]
        flags, idx, uid = struct.unpack_from("<HHH", rec, off)
        val = {"flags": flags, "idx": idx, "uid": uid,
               "qual": rec[off + 6], "qty": rec[off + 7],
               "typ": rec[off + 8],
               "pre": [struct.unpack_from("<H", rec, off + 0xC + 2 * i)[0]
                       for i in range(3)],
               "suf": [struct.unpack_from("<H", rec, off + 0x12 + 2 * i)[0]
                       for i in range(3)],
               "gap": {b - off: rec[b] for b in owned
                       if not (off <= b < off + 0x18)}}
        return val, True
    raise AssertionError(f"unknown type-23 writer {link:#x} on {nm}")


def parse_bin(name, data):
    """Parse a compiled payload into rows of named column values.

    Raises ValueError on structural violations (size/count); padding,
    hole and bit canonicality problems are FLAGGED per record/column in
    `problems` — the caller decides whether the table is parsed-consistent.
    """
    plan = plan_for(name)
    stride = plan.stride
    if len(data) < 4:
        raise ValueError("payload shorter than the u32 count header")
    count = struct.unpack_from("<I", data)[0]
    if count == 0:
        raise ValueError("zero record count")
    if count > 0xFFFF:
        raise ValueError("count high half nonzero (u16[1] must stay 0)")
    if len(data) != 4 + count * stride:
        raise ValueError(
            f"size {len(data)} != 4 + count*stride ({count}x{stride})")
    rows, problems = [], []
    for r in range(count):
        base = 4 + r * stride
        rec = data[base:base + stride]
        row = {}
        for col in plan.cols:
            val, ok = _decode_col(col, rec)
            row[col[0]] = val
            if not ok:
                problems.append((r, col[0], "non-canonical padding"))
        for b in plan.holes:
            if rec[b] != 0:
                problems.append((r, f"@{b:#04x}", "hole byte nonzero"))
        for bo in range(stride):
            if bo in plan.byte_owner:
                continue
            owned = {bit for (b2, bit) in plan.bit_owner if b2 == bo}
            for bit in range(8):
                if bit not in owned and (rec[bo] >> bit) & 1:
                    problems.append((r, f"@{bo:#04x}b{bit}",
                                     "unowned bit set"))
        rows.append(row)
    return {"name": name, "count": count, "stride": stride, "rows": rows,
            "problems": problems,
            "sha256": hashlib.sha256(data).hexdigest()}


def _emit_cb(plan, col, val, out, base):
    nm, typ, aux, off, wid, link, sel = col
    if link == CB_MONPRESET:
        out[base + off] = val["kind"]
        struct.pack_into("<H", out, base + off + 1, val["id"])
    elif link == CB_MONSTATS2:
        out[base + 0x15 + sel] = val["count"]
        for i in range(12):
            c = val["codes"][i] if i < len(val["codes"]) else 0xFF
            out[base + 0x26 + 12 * sel + i] = c
        if sel == 15:
            out[base + 0x25] = val["aggregate"]
    elif link == CB_CUBE_IN:
        struct.pack_into("<HHHBB", out, base + off, val["flags"],
                         val["idx"], val["uid"], val["qual"], val["qty"])
    elif link == CB_CUBE_OUT:
        struct.pack_into("<HHHBBB", out, base + off, val["flags"],
                         val["idx"], val["uid"], val["qual"], val["qty"],
                         val["typ"])
        for i in range(3):
            struct.pack_into("<H", out, base + off + 0xC + 2 * i,
                             val["pre"][i])
            struct.pack_into("<H", out, base + off + 0x12 + 2 * i,
                             val["suf"][i])
        for rel, byte in val["gap"].items():
            out[base + off + rel] = byte
    else:
        raise AssertionError(f"unknown type-23 writer {link:#x} on {nm}")


def emit_bin(parsed):
    """Re-serialize parsed rows canonically (the fixed-point direction).

    Every byte is written exactly once by its last-writer owner — bit
    columns touch only their bit; unowned bytes/hole bytes stay zero."""
    plan = plan_for(parsed["name"])
    stride = plan.stride
    out = bytearray(4 + parsed["count"] * stride)
    struct.pack_into("<I", out, 0, parsed["count"])
    for r, row in enumerate(parsed["rows"]):
        base = 4 + r * stride
        for col in plan.cols:
            nm, typ, aux, off, wid, link, sel = col
            val = row[nm]
            if typ == 23:
                _emit_cb(plan, col, val, out, base)
            elif typ == 26:
                if val:
                    out[base + off] |= 1 << (aux % 8)
            elif typ == 1:
                enc = val.encode("latin-1")[:wid - 1]
                out[base + off:base + off + wid] = \
                    enc + b"\0" * (wid - len(enc))
            elif typ in (9, 10):
                enc = val.encode("latin-1")[:4]
                out[base + off:base + off + 4] = enc + b" " * (4 - len(enc))
            else:
                out[base + off:base + off + wid] = \
                    int(val).to_bytes(wid, "little")
    return bytes(out)


def load_real(name):
    path = BINS_DIR / f"{name}.bin"
    return path.read_bytes() if path.exists() else None


# ---------------------------------------------------------------------------
# Authored (synthetic) tier helpers
# ---------------------------------------------------------------------------

def _cb_default(col):
    nm, typ, aux, off, wid, link, sel = col
    if link == CB_MONPRESET:
        return {"kind": 0, "id": 0}
    if link == CB_MONSTATS2:
        d = {"count": 0, "codes": []}
        if sel == 15:
            d["aggregate"] = 0
        return d
    if link == CB_CUBE_IN:
        return {"flags": 0, "idx": 0, "uid": 0, "qual": 0, "qty": 0}
    if link == CB_CUBE_OUT:
        return {"flags": 0, "idx": 0, "uid": 0, "qual": 0, "qty": 0,
                "typ": 0, "pre": [0, 0, 0], "suf": [0, 0, 0], "gap": {}}
    raise AssertionError("unknown writer")


def synth_row(name, values):
    """One canonical record row: `values` override zero/empty defaults."""
    plan = plan_for(name)
    row = {}
    for col in plan.cols:
        nm, typ = col[0], col[1]
        if nm in values:
            row[nm] = values[nm]
        elif typ == 23:
            row[nm] = _cb_default(col)
        elif typ in (1, 9, 10):
            row[nm] = ""
        else:
            row[nm] = 0
    return row


def synth_bin(name, rows):
    return emit_bin({"name": name, "count": len(rows), "rows": rows})


# ---------------------------------------------------------------------------
# Tests — schema integrity
# ---------------------------------------------------------------------------

class SchemaIntegrity(unittest.TestCase):
    def test_scope_covers_16_tables_via_14_schemas(self):
        self.assertEqual(len(SCHEMAS), 14)
        self.assertEqual(len(TABLES), 16)
        for name in TABLES:
            self.assertIn(ALIAS.get(name, name), SCHEMAS)

    def test_strides_match_recovered_schema_doc(self):
        for name, stride in EXPECT_STRIDE.items():
            self.assertEqual(plan_for(name).stride, stride, name)

    def test_alias_shares_one_items_array(self):
        self.assertNotIn("weapons", SCHEMAS)
        self.assertEqual(ALIAS, {"weapons": "armor", "misc": "armor"})
        self.assertEqual(plan_for("weapons").cols, plan_for("armor").cols)
        self.assertEqual(plan_for("misc").stride, plan_for("armor").stride)

    def test_descriptors_in_bounds(self):
        for name in TABLES:
            plan = plan_for(name)
            for nm, typ, aux, off, wid, link, sel in plan.cols:
                self.assertLessEqual(typ, 26, nm)
                if typ == 26:
                    self.assertLess(off, plan.stride, nm)
                elif typ != 23:
                    self.assertGreater(wid, 0, nm)
                    self.assertLessEqual(off + wid, plan.stride, nm)
                else:
                    self.assertLess(off, plan.stride, nm)

    def test_no_mixed_byte_and_bit_ownership(self):
        for name in TABLES:
            plan = plan_for(name)
            for (bo, _bit) in plan.bit_owner:
                self.assertNotIn(
                    bo, plan.byte_owner,
                    f"{name}: byte {bo:#x} byte- AND bit-owned — "
                    f"decode would be ambiguous")

    def test_column_map_fingerprints_vs_schema_doc(self):
        armor = plan_for("armor")
        self.assertEqual(armor.cols[armor.index("flippyfile")][1:5],
                         (1, 31, 0, 32))
        self.assertEqual(armor.cols[armor.index("code")][1:5],
                         (10, 0, 128, 4))
        self.assertEqual(armor.cols[armor.index("multibuy")][1:5],
                         (4, 0, 421, 1))
        skills = plan_for("skills")
        self.assertEqual(skills.cols[skills.index("skill")][1:7],
                         (17, 0, 0, 2, 0x96C7CC, 0))
        self.assertEqual(skills.stride, 572)
        mon = plan_for("monstats2")
        self.assertEqual(mon.cols[mon.index("HDv")][1:7],
                         (23, 0, 0x15, 1, CB_MONSTATS2, 0))
        self.assertEqual(mon.cols[mon.index("S8v")][6], 15)
        books = plan_for("books")
        self.assertEqual(books.cols[books.index("name")][1:5],
                         (22, 0, 0, 2))
        self.assertEqual(books.cols[books.index("bookspellcode")][1:5],
                         (9, 0, 28, 4))

    def test_holes_accounted(self):
        # hole counts are grammar facts: every stride byte is either owned
        # by a byte-column, owned by one or more type-26 bits, or an
        # explicit zero hole.
        expect = {"armor": 7, "books": 1, "cubemain": 4, "monstats2": 23,
                  "skills": 31, "states": 4}
        for name in TABLES:
            plan = plan_for(name)
            bit_bytes = {o for (o, _t) in plan.bit_owner}
            union = set(plan.byte_owner) | bit_bytes
            self.assertEqual(len(union) + len(plan.holes), plan.stride,
                             f"{name}: byte accounting")
            self.assertEqual(plan.holes,
                             [b for b in range(plan.stride)
                              if b not in union], name)
            if name in expect:
                self.assertEqual(len(plan.holes), expect[name], name)


# ---------------------------------------------------------------------------
# Tests — authored fixtures (always run, no game bytes)
# ---------------------------------------------------------------------------

class SyntheticRoundTrip(unittest.TestCase):
    def _roundtrip(self, name, values):
        row = synth_row(name, values)
        data = synth_bin(name, [row])
        back = parse_bin(name, data)
        self.assertEqual(back["problems"], [], f"{name}: {back['problems']}")
        for key, want in values.items():
            self.assertEqual(back["rows"][0][key], want, f"{name}.{key}")
        self.assertEqual(emit_bin(back), data, f"{name}: not a fixed point")

    def test_scalar_types(self):
        self._roundtrip("experience", {"Amazon": 1234, "ExpRatio": 100})
        self._roundtrip("lvlmaze", {"Level": 42, "Merge": 3})
        self._roundtrip("montype", {"type": 7})

    def test_type22_string_id_and_type9_code(self):
        self._roundtrip("books", {"name": 5382, "spellicon": 2,
                                  "bookspellcode": "abc"})
        self._roundtrip("armor", {"code": "cap"})
        # canonicalization: a trailing-space code decodes stripped and
        # re-emits space-padded to the same bytes
        plan = plan_for("books")
        row = synth_row("books", {})
        row["bookspellcode"] = "abc "
        data = synth_bin("books", [row])
        back = parse_bin("books", data)
        self.assertEqual(back["rows"][0]["bookspellcode"], "abc")
        self.assertEqual(back["problems"], [])

    def test_string_nul_padding(self):
        self._roundtrip("armor", {"flippyfile": "flptry",
                                  "invfile": "itry"})

    def test_bits_set_and_clear(self):
        self._roundtrip("states", {"aura": 1, "nosend": 0, "damred": 1})
        self._roundtrip("monstats2", {"large": 1, "small": 0, "soft": 1})

    def test_linker_and_string_ids(self):
        self._roundtrip("monseq", {"sequence": 5, "mode": 3, "frame": 9})
        self._roundtrip("skills", {"skill": 12})
        self._roundtrip("events", {"event": 0})

    def test_monpreset_callback(self):
        self._roundtrip("monpreset", {"Act": 3,
                                      "Place": {"kind": 2, "id": 513}})

    def test_monstats2_callback_windows(self):
        self._roundtrip("monstats2",
                        {"HDv": {"count": 3, "codes": [1, 2, 4],
                                 "unused_ff": True}})
        self._roundtrip("monstats2",
                        {"S8v": {"count": 1, "codes": [7], "unused_ff": True,
                                 "aggregate": 0}})

    def test_cubemain_input_and_output(self):
        self._roundtrip("cubemain",
                        {"input 1": {"flags": 0x41, "idx": 30, "uid": 9,
                                     "qual": 7, "qty": 0}})
        self._roundtrip("cubemain",
                        {"output": {"flags": 0x9, "idx": 66, "uid": 0,
                                    "qual": 4, "qty": 1, "typ": 0xFC,
                                    "pre": [1, 0, 0], "suf": [2, 0, 0],
                                    "gap": {0x23: 0, 0x2F: 0, 0x3B: 0,
                                            0x47: 0, 0x53: 0}}})

    def test_two_rows_and_determinism(self):
        row = synth_row("books", {"name": 7, "bookspellcode": "b"})
        data = synth_bin("books", [row, row])
        self.assertEqual(data, synth_bin("books", [row, row]))
        back = parse_bin("books", data)
        self.assertEqual(back["rows"][0], back["rows"][1])
        self.assertEqual(back["count"], 2)

    def test_negative_truncated(self):
        data = synth_bin("events", [synth_row("events", {})])
        with self.assertRaises(ValueError):
            parse_bin("events", data[:-1])

    def test_negative_oversized(self):
        data = synth_bin("events", [synth_row("events", {})])
        with self.assertRaises(ValueError):
            parse_bin("events", data + b"\0\0")

    def test_negative_high_count_half(self):
        with self.assertRaises(ValueError):
            parse_bin("events", struct.pack("<I", 0x10000) + b"\0" * 2)

    def test_negative_zero_count(self):
        with self.assertRaises(ValueError):
            parse_bin("events", struct.pack("<I", 0))

    def test_negative_hole_byte_nonzero(self):
        data = bytearray(synth_bin("books", [synth_row("books", {})]))
        data[4 + 3] = 0x7F  # books hole byte 0x3
        parsed = parse_bin("books", bytes(data))
        self.assertTrue(any(p[2] == "hole byte nonzero"
                            for p in parsed["problems"]))

    def test_negative_junk_after_nul(self):
        data = bytearray(synth_bin("armor",
                                   [synth_row("armor",
                                              {"flippyfile": "ab"})]))
        data[4 + 10] = ord("Z")  # inside flippyfile padding (@0, w32)
        parsed = parse_bin("armor", bytes(data))
        self.assertTrue(any(p[0] == 0 and p[1] == "flippyfile"
                            and p[2] == "non-canonical padding"
                            for p in parsed["problems"]))

    def test_negative_unowned_bit_set(self):
        data = bytearray(synth_bin("monstats2", [synth_row("monstats2",
                                                           {})]))
        data[4 + 0x0ED] = 0x01  # hole byte 0xED (between the bit bytes)
        parsed = parse_bin("monstats2", bytes(data))
        self.assertTrue(any("unowned bit set" in p[2]
                            for p in parsed["problems"]))


# ---------------------------------------------------------------------------
# Real tier — the staged reference payloads (SKIP, never fail, when absent)
# ---------------------------------------------------------------------------

# sha256 pins (real tier): first recorded 2026-10-08 from the reflink copies
# of build/glm2-txt-bin/run-001/bins/; any grammar drift breaks these.
PIN_SHA = {
    "armor": "25dd0a0080b8bf7c44a22f8b5265ff9a0e580fd34eb5718bbfbae0cd1533e7cb",
    "events": "a5752635f978bbbabfe4563c569dda4efabc5d2e4eb3b6b551f9692382cfabca",
    "monpreset": "a61f484c591d4e76fb82dc9de467207a01cabb0996d38813ffae677bb79c0931",
}


@unittest.skipUnless(BINS_DIR.exists(),
                     f"reference bins not staged under {BINS_DIR}")
class RealBins(unittest.TestCase):
    def test_all_16_parse_and_fixed_point(self):
        report = []
        for name in TABLES:
            data = load_real(name)
            parsed = parse_bin(name, data)
            self.assertEqual(parsed["problems"], [],
                             f"{name}: {parsed['problems'][:3]}")
            self.assertEqual(parsed["count"], EXPECT_COUNT[name],
                             f"{name}: record count vs census axis")
            again = emit_bin(parsed)
            self.assertEqual(again, data,
                             f"{name}: emit(parse(bin)) != bin")
            self.assertEqual(hashlib.sha256(again).hexdigest(),
                             parsed["sha256"])
            report.append(f"  {name:12s} rows={parsed['count']:5d} "
                          f"stride={parsed['stride']:3d} "
                          f"FIXED-POINT sha256:{parsed['sha256'][:16]}")
        print("\n".join(report))

    def test_input_sha256_pins(self):
        for name, want in PIN_SHA.items():
            self.assertEqual(hashlib.sha256(load_real(name)).hexdigest(),
                             want, f"{name}: reference payload drift")

    def test_items_share_schema_but_differ_in_rows(self):
        a = parse_bin("armor", load_real("armor"))
        w = parse_bin("weapons", load_real("weapons"))
        m = parse_bin("misc", load_real("misc"))
        self.assertEqual((a["count"], w["count"], m["count"]), (202, 306, 151))
        self.assertNotEqual(a["rows"][0]["code"], w["rows"][0]["code"])

    def test_armor_row0_is_cap(self):
        parsed = parse_bin("armor", load_real("armor"))
        self.assertEqual(parsed["rows"][0]["code"], "cap")
        self.assertEqual(parsed["rows"][0]["flippyfile"], "flpcap")

    def test_monstats2_aggregate_matches_counts(self):
        parsed = parse_bin("monstats2", load_real("monstats2"))
        names = [c[0] for c in plan_for("monstats2").cols]
        sels = names.index("HDv")  # 16 selector columns follow consecutively
        checked = 0
        for row in parsed["rows"]:
            agg = 0
            for k in range(16):
                cnt = row[names[sels + k]]["count"]
                if cnt > 1:
                    agg += cnt - 1
            self.assertEqual(min(agg, 0xFE), row["S8v"]["aggregate"])
            checked += 1
        self.assertEqual(checked, EXPECT_COUNT["monstats2"])

    def test_monstats2_windows_pad_ff(self):
        parsed = parse_bin("monstats2", load_real("monstats2"))
        for row in parsed["rows"]:
            for nm, _t, _a, _o, _w, _l, sel in plan_for("monstats2").cols:
                if _t == 23:
                    self.assertTrue(row[nm]["unused_ff"], (nm, sel))

    def test_cubemain_outputs_decode(self):
        parsed = parse_bin("cubemain", load_real("cubemain"))
        for row in parsed["rows"]:
            for key in ("output", "output b", "output c"):
                self.assertIn("flags", row[key])
        # at least one recipe exercises the input callback's unique/set
        # path (flags bit 0x40 + nonzero uid) across input 1..7
        seen = False
        for row in parsed["rows"]:
            for k in range(7):
                sub = row[f"input {k + 1}"]
                if sub["flags"] & 0x40 and sub["uid"]:
                    seen = True
        self.assertTrue(seen, "no unique/set input subrecord (unexpected)")

    def test_first_rows_spot_values(self):
        exp = parse_bin("experience", load_real("experience"))
        self.assertEqual(exp["rows"][0]["Amazon"], 99)
        lvl = parse_bin("lvlmaze", load_real("lvlmaze"))
        self.assertIsInstance(lvl["rows"][0]["Level"], int)
        seq = parse_bin("monseq", load_real("monseq"))
        self.assertLessEqual(seq["rows"][0]["sequence"], 0xFFFF)


if __name__ == "__main__":
    unittest.main(verbosity=2)
