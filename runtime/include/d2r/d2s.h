/* d2r/d2s.h — Diablo II character save (.d2s, version 96 = 1.10..1.14d).
 *
 * Parse / validate / serialize the user's own saves. Two jobs:
 *   1. oracle for the recompiled game's save code (byte-exact round trip);
 *   2. save compatibility on iOS/macOS (import a PC save, export it back).
 * Format reference: docs/reversing/D2S.md (sources: krisives/d2s-format,
 * dschu012/d2s, cross-checked by the synthetic tests in d2s_test.c).
 *
 *   765-byte header: magic 0xAA55AA55 @0x00, version @0x04 (96), file size
 *   @0x08, checksum @0x0C, ... quests "Woo!" @0x14F (298 B), waypoints "WS"
 *   @0x279 (81 B incl. trailer byte @0x2C9), NPC "w4" @0x2CA (51 B).
 *   Then: "gf" stats (9-bit ids + CSvBits-wide values, 0x1FF end, byte
 *   align), "if" skills (30 bytes), "JM" item list, corpse "JM" list,
 *   expansion only: "jf" [+ "JM" merc list iff merc id != 0], "kf" golem.
 *
 * The checksum is a ROTATE-LEFT sum (sum = rotl32(sum,1) + byte, checksum
 * bytes treated as zero). The game refuses a file whose checksum is wrong.
 *
 * Bit widths are never hardcoded: they come from the user's
 * ItemStatCost.txt (CSvBits for "gf"; Save Bits / Save Add / Save Param
 * Bits for item properties and for the defense / durability / quest
 * difficulty fields). d2r_d2s_schema_from_isc() builds the schema from the
 * table text. Values are kept RAW (as stored); ValShift and Save Add are
 * exposed for interpreters but never applied silently, so a round trip is
 * byte-exact.
 *
 * Hardening: every read is bounds-checked; crafted or truncated input gives
 * an error code, never a crash. All allocations are owned by the document
 * and released by d2r_d2s_free().
 */
#ifndef D2R_D2S_H
#define D2R_D2S_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ *
 * Layout constants and sanity caps (far above any real save)
 * ------------------------------------------------------------------ */
#define D2R_D2S_VERSION          96u
#define D2R_D2S_HEADER_SIZE      765u
#define D2R_D2S_NAME_LEN         16u   /* NUL-padded, not always terminated */
#define D2R_D2S_QUEST_DIFFS      3u
#define D2R_D2S_QUEST_BLOCK      96u   /* bytes per difficulty             */
#define D2R_D2S_WAYPOINT_DIFFS   3u
#define D2R_D2S_WAYPOINT_BLOCK   24u   /* bytes per difficulty             */
#define D2R_D2S_NPC_BLOCK        49u   /* bytes after the "w4" tag         */
#define D2R_D2S_SKILL_SLOTS      30u   /* bytes after the "if" tag         */
#define D2R_D2S_MAX_ITEMS        8192u
#define D2R_D2S_MAX_MODS         256u  /* properties per list              */
#define D2R_D2S_MAX_SET_LISTS    5u
#define D2R_D2S_MAX_NAME         15u   /* personalized / ear name chars    */
#define D2R_D2S_MAX_STATS        512u  /* distinct stats in the "gf" list  */
#define D2R_D2S_MAX_CHAIN        3u    /* stats stored back to back        */
#define D2R_D2S_STAT_ID_END      0x1FFu

/* Header offsets (bytes). */
#define D2R_D2S_OFF_VERSION      0x04u
#define D2R_D2S_OFF_SIZE         0x08u
#define D2R_D2S_OFF_CHECKSUM     0x0Cu
#define D2R_D2S_OFF_QUESTS       0x14Fu
#define D2R_D2S_OFF_WAYPOINTS    0x279u
#define D2R_D2S_OFF_WP_TRAILER   0x2C9u
#define D2R_D2S_OFF_NPC          0x2CAu

/* ItemStatCost ids whose Save Bits size fixed item fields. */
#define D2R_D2S_STAT_ARMORCLASS     31u
#define D2R_D2S_STAT_DURABILITY     72u
#define D2R_D2S_STAT_MAXDURABILITY  73u
#define D2R_D2S_STAT_QUESTDIFF      356u

/* ------------------------------------------------------------------ *
 * Errors
 * ------------------------------------------------------------------ */
typedef enum d2r_d2s_err {
    D2R_D2S_OK = 0,
    D2R_D2S_ERR_ARG,          /* NULL/out-arg misuse                        */
    D2R_D2S_ERR_TRUNCATED,    /* buffer ends inside a declared structure    */
    D2R_D2S_ERR_MAGIC,        /* bad 0xAA55AA55 / section tag               */
    D2R_D2S_ERR_VERSION,      /* unsupported save version (not 96)          */
    D2R_D2S_ERR_SIZE,         /* header size field != actual length         */
    D2R_D2S_ERR_CHECKSUM,     /* stored checksum != computed                */
    D2R_D2S_ERR_BIT_EOF,      /* bit stream ran out mid-field               */
    D2R_D2S_ERR_ITEM,         /* malformed item record                      */
    D2R_D2S_ERR_BAD_VALUE,    /* field value fails validation               */
    D2R_D2S_ERR_LIMIT,        /* item/mod/stat caps exceeded                */
    D2R_D2S_ERR_SCHEMA,       /* stat id absent from / bad in the schema    */
    D2R_D2S_ERR_NOMEM,
    D2R_D2S_ERR_UNKNOWN_ITEM, /* opt-in: non-ear code not known to db       */
} d2r_d2s_err;

const char *d2r_d2s_errstr(int err);

/* ------------------------------------------------------------------ *
 * Stat schema (ItemStatCost.txt)
 * ------------------------------------------------------------------ */
typedef struct d2r_d2s_stat_def {
    uint16_t id;              /* "ID"                                        */
    uint8_t  csv_bits;        /* "CSvBits": width in the character "gf" list */
    uint8_t  csv_signed;      /* "CSvSigned"                                 */
    uint8_t  val_shift;       /* "ValShift" (life/mana/stamina = 8)          */
    uint8_t  save_bits;       /* "Save Bits": item property value width      */
    uint8_t  save_param_bits; /* "Save Param Bits": parameter before value   */
    uint8_t  chain;           /* ids stored together starting here (1..3):
                                 the damage-range stats 17,48,50,52 carry 2,
                                 54 and 57 carry 3; 0 or 1 = single        */
    int32_t  save_add;        /* "Save Add": stored = value + save_add      */
} d2r_d2s_stat_def;

typedef struct d2r_d2s_stat_schema {
    const d2r_d2s_stat_def *defs;
    uint32_t count;
} d2r_d2s_stat_schema;

/* Def for `id`, or NULL. */
const d2r_d2s_stat_def *d2r_d2s_schema_find(const d2r_d2s_stat_schema *s,
                                            uint32_t id);
/* Number of consecutive stats the game stores together starting at `id`
 * (the hardcoded damage-range groups; 1 for everything else). */
unsigned d2r_d2s_default_chain(uint32_t id);
/* Build a schema from ItemStatCost.txt bytes (tab-separated, header row,
 * "Expansion" marker rows skipped). *defs_out is malloc'd; free() it.
 * Rows without an ID are skipped; chain is set via d2r_d2s_default_chain. */
int d2r_d2s_schema_from_isc(const char *txt, size_t len,
                            d2r_d2s_stat_def **defs_out, uint32_t *count_out);

/* ------------------------------------------------------------------ *
 * Parsed document
 * ------------------------------------------------------------------ */
typedef struct d2r_d2s_stat {
    uint16_t id;
    int32_t  value;      /* raw saved bits (apply ValShift to display)  */
} d2r_d2s_stat;

typedef struct d2r_d2s_header {
    uint32_t magic;          /* 0xAA55AA55                               */
    uint32_t version;        /* 96 for 1.10+                             */
    uint32_t file_size;      /* header's own size field                  */
    uint32_t checksum;       /* stored value @0x0C                       */
    uint32_t active_weapon;
    char     name[D2R_D2S_NAME_LEN + 1]; /* NUL-terminated copy            */
    uint8_t  name_raw[D2R_D2S_NAME_LEN]; /* exact 16 bytes, for round trip */
    uint8_t  status;         /* bit2 hardcore, bit3 died, bit5 expansion */
    uint8_t  progression;
    uint8_t  cls;            /* 0 Amazon .. 6 Assassin                   */
    uint8_t  level;
    uint32_t timestamp;      /* time() at last save                      */
    uint8_t  difficulty[3];  /* per-difficulty: bits0-2 act, bit7 active */
    uint32_t map_id;
    uint16_t merc_dead;
    uint32_t merc_seed;      /* merc id; nonzero => "jf" holds a JM list */
    uint16_t merc_name_id;
    uint16_t merc_type;
    uint32_t merc_xp;
    uint8_t  hotkeys[64];
    uint32_t mouse_l, mouse_r, mouse_l_sw, mouse_r_sw;
    uint8_t  menu_appearance[32];
    /* Opaque regions, preserved verbatim on round trip. */
    uint8_t  unknown_26[2];
    uint8_t  unknown_29[2];
    uint8_t  unknown_2c[4];
    uint8_t  unknown_34[4];
    uint8_t  unknown_af[2];
    uint8_t  unknown_bf[144];
    uint8_t  quest_tag[10];      /* "Woo!" + u32 6 + u16 298 @0x14F      */
    uint8_t  quest[D2R_D2S_QUEST_DIFFS][D2R_D2S_QUEST_BLOCK];
    uint8_t  waypoint_tag[8];    /* "WS" + u32 1 + u16 80 @0x279         */
    uint8_t  waypoint[D2R_D2S_WAYPOINT_DIFFS][D2R_D2S_WAYPOINT_BLOCK];
    uint8_t  waypoint_trailer;   /* byte @0x2C9 (0x01 in stock saves)    */
    uint8_t  npc_tag[2];         /* "w4" @0x2CA                          */
    uint8_t  npc[D2R_D2S_NPC_BLOCK];
} d2r_d2s_header;

typedef struct d2r_d2s_charstate {
    uint8_t skills[D2R_D2S_SKILL_SLOTS]; /* "if" payload: per-slot points */
} d2r_d2s_charstate;

/* Item mode (bits 58-60) / storage page (73-75). */
enum {
    D2R_D2S_LOC_STORED = 0, D2R_D2S_LOC_EQUIPPED = 1, D2R_D2S_LOC_BELT = 2,
    D2R_D2S_LOC_CURSOR = 4, D2R_D2S_LOC_SOCKET = 6,
};
enum {
    D2R_D2S_STORE_INV = 1, D2R_D2S_STORE_CUBE = 4, D2R_D2S_STORE_STASH = 5,
};
enum { /* quality (4 bits) */
    D2R_D2S_Q_LOW = 1, D2R_D2S_Q_NORMAL = 2, D2R_D2S_Q_SUPERIOR = 3,
    D2R_D2S_Q_MAGIC = 4, D2R_D2S_Q_SET = 5, D2R_D2S_Q_RARE = 6,
    D2R_D2S_Q_UNIQUE = 7, D2R_D2S_Q_CRAFT = 8, D2R_D2S_Q_TEMPERED = 9,
};

/* One stored property: a 9-bit id followed, for each of the `nvals`
 * chained stats (id, id+1, ...), by [Save Param Bits param][Save Bits
 * value]. Both are RAW stored bits; value - save_add is the real value. */
typedef struct d2r_d2s_mod {
    uint16_t id;
    uint8_t  nvals;                    /* 1..D2R_D2S_MAX_CHAIN           */
    uint32_t param[D2R_D2S_MAX_CHAIN];
    uint32_t raw[D2R_D2S_MAX_CHAIN];
} d2r_d2s_mod;

typedef struct d2r_d2s_item {
    /* Common header after the 16-bit "JM" (bit numbers count from the J). */
    uint16_t identified : 1, socketed : 1, picked_up : 1;
    uint16_t ear : 1, starter : 1, simple : 1, ethereal : 1;
    uint16_t personalized : 1, runeword : 1;
    /* Unknown header bits, preserved verbatim so re-saving is byte-exact. */
    uint8_t  unk_bits16_19, unk_bits21_26, unk_bit28, unk_bits30_31;
    uint8_t  unk_bits34_36, unk_bit39, unk_bit41, unk_bits43_47;
    uint16_t version;        /* bits 48-57 (10 bits)                          */
    uint8_t  loc;            /* bits 58-60                                     */
    uint8_t  equip_slot;     /* bits 61-64                                     */
    uint8_t  x, y;           /* bits 65-68 / 69-72                             */
    uint8_t  store;          /* bits 73-75                                     */
    char     code[5];        /* 4 chars @76 ("hax " -> "hax") + NUL            */
    uint8_t  code_raw[4];
    uint8_t  sockets_filled; /* 3 bits (1 bit for simple/quest items): number
                                of socketed children following this item   */

    /* Ear payload (bit 32 set) replaces the code: 3-bit class, 7-bit
     * level, 7-bit-char name with NUL. */
    uint8_t  ear_class, ear_level;
    char     ear_name[D2R_D2S_MAX_NAME + 1];

    /* Quest items: difficulty (stat 356 Save Bits) before sockets_filled. */
    uint8_t  has_quest_diff;
    uint32_t quest_diff;

    /* Extended payload (simple bit clear). */
    uint32_t uid;
    uint8_t  ilvl;
    uint8_t  quality;
    uint8_t  has_pictures; uint8_t  picture_id;   /* 1 + 3 bits           */
    uint8_t  is_class_specific; uint16_t automagic_id; /* 1 + 11 bits      */
    uint8_t  low_quality_id;  /* quality 1, 3 bits                  */
    uint8_t  superior_id;     /* quality 3, 3 bits                  */
    uint16_t magic_prefix, magic_suffix;      /* quality 4, 11+11   */
    uint16_t set_id;                          /* quality 5, 12 bits */
    uint8_t  rare_name1, rare_name2;          /* 6/8/9: 8 bits each */
    uint16_t rare_affix[6];                   /* 6 slots: 1 + 11 bits each */
    uint8_t  rare_affix_present;              /* bitmask of the 6 slots    */
    uint16_t unique_id;                       /* quality 7, 12 bits */
    uint16_t runeword_id;                     /* 12 bits            */
    uint8_t  runeword_unk;                    /* 4 bits             */
    char     personal_name[D2R_D2S_MAX_NAME + 1]; /* 7-bit chars + NUL */
    uint8_t  has_tome; uint8_t tome_bits;     /* 5 bits for tbk/ibk */
    uint8_t  timestamp_bit;                   /* 1 bit ("realm data")   */
    uint8_t  has_defense;  uint32_t defense;  /* armor: stat 31 Save Bits */
    uint8_t  has_durability;                  /* armor + weapons        */
    uint32_t max_durability;                  /* stat 73 Save Bits      */
    uint32_t durability;                      /* stat 72 Save Bits, only
                                                 when max_durability > 0 */
    uint8_t  has_quantity; uint16_t quantity; /* 9 bits, if stackable   */
    uint8_t  total_sockets;                   /* 4 bits, if socketed    */
    uint8_t  set_list_mask;                   /* 5 bits, set quality only */

    uint32_t mod_count;                       /* main property list   */
    d2r_d2s_mod *mods;
    uint32_t set_mod_count[D2R_D2S_MAX_SET_LISTS];
    d2r_d2s_mod *set_mods[D2R_D2S_MAX_SET_LISTS]; /* index = mask bit  */
    uint32_t runeword_mod_count;
    d2r_d2s_mod *runeword_mods;

    uint8_t  pad_bits;       /* the 0..7 alignment bits after the record,
                                kept so non-zero padding round-trips      */

    /* Filled by the parser: array index of the item whose socket holds
     * this one, or 0xFFFFFFFF for a top-level item. */
    uint32_t socket_of;
} d2r_d2s_item;

typedef struct d2r_d2s_doc {
    d2r_d2s_header hdr;
    d2r_d2s_charstate ch;

    uint32_t stat_count;
    d2r_d2s_stat *stats;              /* file order                     */
    uint8_t  stat_pad_bits;           /* alignment bits after 0x1FF      */

    /* Item arrays hold each top-level item followed immediately by its
     * socketed children (sockets_filled of them, socket_of set). */
    uint32_t item_count;
    d2r_d2s_item *items;

    /* Corpse: "JM" + u16 count; per corpse 12 bytes (u32 unknown, u32 x,
     * u32 y) + its own JM list. Only 0 or 1 corpse is supported. */
    uint16_t corpse_count;
    uint8_t  corpse_unknown[12];
    uint32_t corpse_item_count;
    d2r_d2s_item *corpse_items;

    /* Expansion characters (status bit 5) end with "jf" [merc list] "kf". */
    uint8_t  has_expansion_tail;
    uint32_t merc_item_count;         /* list present iff hdr.merc_seed  */
    d2r_d2s_item *merc_items;

    uint8_t  has_golem;               /* "kf" flag byte                  */
    uint32_t golem_item_count;        /* golem item + its children       */
    d2r_d2s_item *golem_items;
} d2r_d2s_doc;

/* ------------------------------------------------------------------ *
 * Item traits: which optional fields an item code carries. The caller
 * derives them from Armor.txt (armor), Weapons.txt (weapon), the
 * "stackable" column, tome codes (tbk/ibk) and the ItemTypes "ques"
 * equivalence (quest).
 * ------------------------------------------------------------------ */
typedef struct d2r_d2s_item_traits {
    uint8_t armor;      /* defense + durability                      */
    uint8_t weapon;     /* durability                                */
    uint8_t stackable;  /* 9-bit quantity                            */
    uint8_t tome;       /* 5-bit field                               */
    uint8_t quest;      /* quest-difficulty field, 1-bit socket count */
} d2r_d2s_item_traits;

typedef struct d2r_d2s_item_db {
    void *ud;
    /* Return 1 and fill *out when the code is known, 0 when unknown
     * (legacy parsing permits unknown codes with no optional fields). */
    int (*lookup)(void *ud, const char code[5], d2r_d2s_item_traits *out);
} d2r_d2s_item_db;

/* ------------------------------------------------------------------ *
 * Checksum
 * ------------------------------------------------------------------ */
uint32_t d2r_d2s_checksum(const uint8_t *buf, size_t len);
/* Fix the checksum in place. Returns D2R_D2S_OK or ERR_ARG. */
int d2r_d2s_fix_checksum(uint8_t *buf, size_t len);
/* Verify magic, version, size field and checksum of a raw buffer. */
int d2r_d2s_verify(const uint8_t *buf, size_t len);

/* ------------------------------------------------------------------ *
 * Parse. strict != 0: MAGIC/VERSION/SIZE/CHECKSUM mismatches, a missing
 * "w4" tag and trailing bytes are errors. strict == 0: header problems
 * are only reported through doc->hdr (oracle mode for damaged saves).
 * On failure *doc is always left freeable with d2r_d2s_free().
 * ------------------------------------------------------------------ */
int d2r_d2s_parse(const uint8_t *buf, size_t len,
                  const d2r_d2s_stat_schema *schema,
                  const d2r_d2s_item_db *db,
                  int strict, d2r_d2s_doc *doc);
/* Additive policy API: flags=0 is identical to d2r_d2s_parse().
 * REJECT_UNKNOWN_ITEMS requires lookup to return 1 for every non-ear code,
 * including simple items and socket children in every container. A missing
 * db/lookup cannot recognize a non-ear code; ears never require a lookup.
 * Rejection returns ERR_UNKNOWN_ITEM before consuming code-dependent fields.
 * This policy is independent of strict header validation. Unsupported flags
 * return ERR_ARG. On failure *doc remains freeable; pass an empty document
 * (free any previous contents first), as with d2r_d2s_parse(). */
#define D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS 0x01u
int d2r_d2s_parse_ex(const uint8_t *buf, size_t len,
                     const d2r_d2s_stat_schema *schema,
                     const d2r_d2s_item_db *db,
                     int strict, unsigned flags, d2r_d2s_doc *doc);
void d2r_d2s_free(d2r_d2s_doc *doc);

/* Serialize. The size field is always written as the true length; the
 * checksum field is written verbatim from hdr.checksum, so call
 * d2r_d2s_fix_checksum() on the output to make it loadable. */
int d2r_d2s_save(const d2r_d2s_doc *doc, const d2r_d2s_stat_schema *schema,
                 uint8_t *buf, size_t cap, size_t *written);
/* Exact serialized length (also validates schema/limits). */
int d2r_d2s_measure(const d2r_d2s_doc *doc, const d2r_d2s_stat_schema *schema,
                    size_t *len_out);

/* Raw stat value by id, or NULL. */
const d2r_d2s_stat *d2r_d2s_stat_find(const d2r_d2s_doc *doc, uint32_t id);

#ifdef __cplusplus
}
#endif
#endif /* D2R_D2S_H */
