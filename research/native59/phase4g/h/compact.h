/* SPDX-License-Identifier: Apache-2.0
 * Private overlay for phase4c/model/model.c. One map per MIX call.
 * The original hash slot (not the tag or key) determines aliases.
 */
enum { PREFIXES = 17, MAP_SIZE = 256 * PREFIXES };
typedef struct { uint16_t slot, tag; } Entry;

static size_t narrow(size_t s) { return s < MAP_SIZE ? s : MAP_SIZE; }

static size_t page_count(size_t s) {
    /* Bank 0, banks 1/8/9, then 2..7. */
    return PREFIXES + 3 * narrow(s) + 6 * s;
}

/* The first s entries of the initially zero match predictor are available
 * until the first byte. Restore all touched entries before using it. */
static void make_map(Entry *map, uint32_t *last, size_t s) {
    unsigned count = 0;
    for (unsigned key = 0; key < 256; ++key) {
        for (unsigned q = 0; q < PREFIXES; ++q) {
            unsigned byte = q ? 15 + q : 1;
            uint32_t k = scatter(key * 33 + byte);
            uint32_t *id = last + (k & (s - 1));
            if (!*id) *id = ++count;
            map[PREFIXES * key + q] = (Entry){(uint16_t)(*id - 1), (uint16_t)(k >> 16)};
        }
    }
    memset(last, 0, s * sizeof *last);
}

static Page *lookup(Page *bank, const Entry *map, size_t s, unsigned j,
                    uint32_t key, unsigned byte, uint16_t *tag) {
    if (map && (j < 2 || j >= 8)) {
        unsigned q = byte == 1 ? 0 : byte - 15;
        Entry e = map[PREFIXES * key + q];
        *tag = e.tag;
        /* For key 0 these 17 original slots are distinct even at s=1024.
         * The first 17 entries consequently have IDs 0..16. */
        if (!j) return bank + e.slot;
        unsigned b = j == 1 ? 0 : j - 7;
        return bank + PREFIXES + b * narrow(s) + e.slot;
    }
    uint32_t k = scatter(key * 33 + byte);
    *tag = (uint16_t)(k >> 16);
    size_t base = map ? PREFIXES + 3 * narrow(s) + (j - 2) * s : j * s;
    return bank + base + (k & (s - 1));
}
