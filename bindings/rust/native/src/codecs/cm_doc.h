/* Document contexts of codec 7 model 4 (codecs/cm.c; streams whose context mask has bit 0, CM4_DOC): PDF and PostScript
 * content. SPEC.md, "Model 4, document contexts", is the normative text; docs/DOC-MODEL.md has the measurements.
 *
 * A byte-at-a-time lexer follows the syntax: whether the byte lies in a string (literal or hexadecimal), the token outside
 * strings (number, /name, operator), the last two operators, the last name, the operands since the last operator. From it:
 *   - the word contexts (6, 12, 13) see the letters of strings only, so a word continues across the kerning numbers of
 *     a TJ array, "(prin)26(ted)", and across operators where the strings carry their own spaces;
 *   - contexts 25-31 depend on the regime of the byte:
 *       in a string: orders 2 to 6 over the string bytes alone, the byte before a kerning number with that number, the
 *         font name with order 2;
 *       outside: the token so far with the last operator and operand index (or the last name), the same with two
 *         operators, the token last seen in this place, the number two back (the same axis of a coordinate pair), the
 *         number this place would hold after the same step again (2a - b of its last two values, as text), the byte
 *         before the string with the token (kerning), the last two numbers;
 *       binary data (a quarter of the recent bytes are not text): model 4's binary contexts, which the text set lacks
 *         (sparse bytes, the record contexts, the expected byte with order 1);
 *       an sfnt font program (TrueType, OpenType: found by its header, tables followed by the directory): the binary
 *         contexts with the table's own record length (2 for the 16-bit tables, 4 for hmtx and a long loca, the device
 *         record of hdmx, 16 in the directory), and in contexts 8 and 9 the previous record and the record after the
 *         same step again (2a - b), by table and column.
 *   - the second mixer's weight set is chosen by the regime (string, number, name or operator, other; in binary data
 *     the column) in place of the top two bits of the last byte.
 * Any byte sequence is valid input: on other data the states are arbitrary but the same when encoding and decoding. */
#define CM_DOC_SLOTS 1024       /* places remembered (operator and operand index, or name) */
#define CM_DOC_TOK 16           /* token bytes kept */
#define CM_DOC_STRMAX 1024      /* a longer literal string is binary data: the string state ends */
#define CM_DOC_FT 64            /* sfnt tables followed */
typedef struct cm_doc_s {
    uint32_t str, esc, hexp, sl, tn, nosp;                 /* string: depth (256: hexadecimal), after '\', after '<', length, text bytes, letters since a space */
    uint32_t op1, op2, name, lname, arg, tok, tlen, tcls;  /* last operators, last name, the last token was a name, operands, token hash, length, class */
    uint32_t key, key2, slot, pm, qm, ni, n1, n2, kern, t4, t8, st, rg, bs;
    uint8_t cur[CM_DOC_TOK], num[4][CM_DOC_TOK];
    uint8_t prev[CM_DOC_SLOTS][CM_DOC_TOK], q[CM_DOC_SLOTS][CM_DOC_TOK];
    int32_t v[CM_DOC_SLOTS]; uint8_t vd[CM_DOC_SLOTS];
    /* sfnt */
    int64_t fc, fend;                                      /* start of the font (or candidate), its end */
    uint32_t fs, fnt, fti, fr, ftag, fcol, floca;          /* 0 none, 1 header, 2 directory, 3 tables; tables; current table; its record length, tag, column; loca's record */
    struct { uint32_t off, end, tag; } ft[CM_DOC_FT];
} cm_doc_t;

#define CM_DOC_WS(c) ((c) == 32 || (c) == 10 || (c) == 13 || (c) == 9 || (c) == 0 || (c) == 12)
#define CM_DOC_DELIM(c) ((c) == '(' || (c) == ')' || (c) == '<' || (c) == '>' || (c) == '[' || (c) == ']' || (c) == '{' || (c) == '}' || (c) == '/' || (c) == '%')
#define CM_DOC_HEX(c) (((c) >= '0' && (c) <= '9') || (((c) | 32) >= 'a' && ((c) | 32) <= 'f'))
#define CM_DOC_TAG(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))
static inline uint32_t cm_doc_be(const uint8_t *p, int k) { uint32_t v = 0; for (int i = 0; i < k; i++) v = v << 8 | p[i]; return v; }
static inline void cm_doc_wbreak(cm_t *m) { if (m->word) { m->word2 = m->word1; m->word1 = m->word; m->word = 0; } }
static inline void cm_doc_text(cm_doc_t *d, uint32_t c) { d->t8 = d->t8 << 8 | d->t4 >> 24; d->t4 = d->t4 << 8 | c; d->kern = 0; d->tn++; }

/* a number token ended in this place: the text of the number that would follow after the same step again (2a - b for
 * its last two values a, b, in a's notation), kept for context 30. Fixed point, up to 6 decimals, 9 digits. */
static inline void cm_doc_extrap(cm_doc_t *d, uint32_t l) {
    const uint8_t *t = d->cur; uint32_t i = 0, dec = 0, dot = 0, nd = 0; int64_t v = 0; const int neg = t[0] == '-';
    uint8_t *q = d->q[d->slot];
    if (neg || t[0] == '+') i++;
    const int lead0 = i < l && t[i] == '.';                   /* ".5": no digit before the point */
    for (; i < l; i++) {
        if (t[i] == '.' && !dot) dot = 1;
        else if (t[i] >= '0' && t[i] <= '9' && nd < 9) { v = v * 10 + (t[i] - '0'); nd++; dec += dot; }
        else break;
    }
    memset(q, 0, CM_DOC_TOK);
    if (i < l || !nd || dec > 6 || d->tlen > CM_DOC_TOK) { d->vd[d->slot] = 255; return; }   /* not a plain number */
    if (neg) v = -v;
    if (d->vd[d->slot] <= 6) {
        int64_t a = v, b = d->v[d->slot]; uint32_t da = dec, db = d->vd[d->slot];
        while (da < db) { a *= 10; da++; }
        while (db < da) { b *= 10; db++; }
        int64_t e = 2 * a - b; uint32_t de = da;
        if (!(dec && t[l - 1] == '0')) while (de > 0 && e % 10 == 0) { e /= 10; de--; }   /* the writer drops trailing zeros */
        if (e > -1000000000 && e < 1000000000) {
            uint8_t tmp[24]; uint32_t k = 0, o = 0; uint64_t u = (uint64_t)(e < 0 ? -e : e);
            do { tmp[k++] = (uint8_t)('0' + u % 10); u /= 10; } while (u || k <= de);
            if (e < 0) q[o++] = '-';
            for (uint32_t j = k; j-- > 0; ) {
                if (j + 1 == de && o < CM_DOC_TOK) q[o++] = '.';
                if (j == k - 1 && de == k - 1 && lead0 && tmp[j] == '0') continue;
                if (o < CM_DOC_TOK) q[o++] = tmp[j];
            }
        }
    }
    d->v[d->slot] = (int32_t)v; d->vd[d->slot] = (uint8_t)dec;
}

/* sfnt: the header is 4 bytes of version, then numTables, searchRange, entrySelector (16 bits each, which must agree), rangeShift, then 16 bytes per table: tag, checksum, offset, length. */
static inline void cm_doc_font(cm_t *m, cm_doc_t *d) {
    const int64_t pos = m->pos; const uint8_t *buf = m->buf;
    if (d->fs == 0) {
        const uint32_t c4 = m->c4;
        if (pos >= 4 && (c4 == 0x00010000u || c4 == CM_DOC_TAG('O', 'T', 'T', 'O') || c4 == CM_DOC_TAG('t', 'r', 'u', 'e'))) { d->fs = 1; d->fc = pos - 4; }
        return;
    }
    const int64_t rel = pos - d->fc;
    if (d->fs == 1) {
        if (rel < 12) return;
        const uint32_t nt = cm_doc_be(buf + d->fc + 4, 2), sr = cm_doc_be(buf + d->fc + 6, 2), es = cm_doc_be(buf + d->fc + 8, 2);
        uint32_t lg = 0; while ((2u << lg) <= nt) lg++;
        if (nt < 1 || nt >= CM_DOC_FT || es != lg || sr != (16u << lg)) { d->fs = 0; return; }   /* (rangeShift is wrong in some subset fonts) */
        d->fs = 2; d->fnt = nt; d->fr = 16; d->ftag = 1; d->fend = d->fc + 12 + 16 * (int64_t)nt;
        d->str = 0; d->hexp = 0; d->tlen = 0; d->tok = 0;   /* the lexer rests until the font ends */
    }
    if (d->fs == 2) {
        d->fcol = (uint32_t)((rel - 12) & 15);
        if (pos < d->fend) return;
        uint32_t n = 0; int64_t end = rel;
        for (uint32_t i = 0; i < d->fnt; i++) {               /* the tables in file order (insertion sort); a table past 2^26 bytes is left out */
            const uint8_t *e = buf + d->fc + 12 + 16 * i; const uint32_t tag = cm_doc_be(e, 4), off = cm_doc_be(e + 8, 4), len = cm_doc_be(e + 12, 4);
            if ((tag & 0x80808080u) || ((tag - 0x20202020u) & 0x80808080u)) { d->fs = 0; d->fr = 0; d->ftag = 0; return; }   /* not a tag: not a font */
            if (off < (uint32_t)rel || off >= (1u << 26) || len >= (1u << 26) || !len) continue;
            uint32_t k = n++;
            while (k > 0 && d->ft[k - 1].off > off) { d->ft[k] = d->ft[k - 1]; k--; }
            d->ft[k].off = off; d->ft[k].end = off + len; d->ft[k].tag = tag;
            if ((int64_t)off + len > end) end = (int64_t)off + len;
        }
        d->fnt = n; d->fti = 0; d->fs = 3; d->fend = d->fc + ((end + 3) & ~(int64_t)3); d->floca = 2;
    }
    if (pos >= d->fend) { d->fs = 0; d->fr = 0; d->ftag = 0; return; }
    while (d->fti < d->fnt && rel >= d->ft[d->fti].end) d->fti++;
    if (d->fti >= d->fnt || rel < d->ft[d->fti].off) { d->fr = 1; d->ftag = 0; d->fcol = 0; return; }   /* padding between tables */
    const uint32_t tag = d->ft[d->fti].tag, to = (uint32_t)rel - d->ft[d->fti].off; uint32_t r;
    switch (tag) {
        case CM_DOC_TAG('g', 'l', 'y', 'f'): case CM_DOC_TAG('f', 'p', 'g', 'm'): case CM_DOC_TAG('p', 'r', 'e', 'p'): case CM_DOC_TAG('D', 'S', 'I', 'G'):
        case CM_DOC_TAG('E', 'B', 'D', 'T'): case CM_DOC_TAG('C', 'F', 'F', ' '): case CM_DOC_TAG('p', 'o', 's', 't'): case CM_DOC_TAG('L', 'T', 'S', 'H'):
        case CM_DOC_TAG('C', 'B', 'D', 'T'): case CM_DOC_TAG('s', 'b', 'i', 'x'): case CM_DOC_TAG('S', 'V', 'G', ' '): case CM_DOC_TAG('g', 'a', 's', 'p'): r = 1; break;
        case CM_DOC_TAG('h', 'm', 't', 'x'): case CM_DOC_TAG('v', 'm', 't', 'x'): r = 4; break;
        case CM_DOC_TAG('l', 'o', 'c', 'a'): r = d->floca; break;
        case CM_DOC_TAG('h', 'd', 'm', 'x'): r = to >= 8 ? cm_doc_be(buf + d->fc + d->ft[d->fti].off + 4, 4) : 2; if (r < 2 || r > 4095) r = 2; break;
        default: r = 2; break;
    }
    if (tag == CM_DOC_TAG('h', 'e', 'a', 'd') && to == 52) d->floca = cm_doc_be(buf + pos - 2, 2) == 1 ? 4 : 2;   /* indexToLocFormat */
    d->fr = r; d->ftag = tag; d->fcol = tag == CM_DOC_TAG('h', 'd', 'm', 'x') && to >= 8 ? (to - 8) % r : to % r;
}

/* the lexer: byte c was appended (m->pos counts it) */
static inline void cm_doc_lex(cm_t *m, uint32_t c) {
    cm_doc_t *d = m->doc;
    d->bs = d->bs - (d->bs >> 4) + ((c < 9 || (c > 13 && c < 32) || c >= 127) ? 256 : 0);   /* about 4096 x the share of binary bytes lately */
    cm_doc_font(m, d);
    if (d->fs >= 2) { d->rg = 2; d->st = 4 + (d->fr > 1 ? d->fcol & 3 : 0); return; }
    d->rg = d->bs >= 1024;
    if (d->str == 256) {                                      /* in a hexadecimal string */
        if (CM_DOC_HEX(c)) cm_doc_text(d, c);
        else if (!CM_DOC_WS(c)) { d->str = 0; d->st = 3; }
        if (++d->sl > 4 * CM_DOC_STRMAX) { d->str = 0; d->st = 3; }
    } else if (d->str) {
        int text = 1;
        if (d->esc) d->esc = 0;
        else if (c == '\\') { d->esc = 1; text = 0; }
        else if (c == '(') { if (d->str < 4) d->str++; }
        else if (c == ')') { if (--d->str == 0) text = 0; }
        if (++d->sl > CM_DOC_STRMAX && d->str) { d->str = 0; text = 0; }
        if (text) {
            cm_doc_text(d, c);
            if (((c | 32) >= 'a' && (c | 32) <= 'z') || c >= 128) { m->word = (m->word + (c | 32) + 1) * 0x3D4D51CBu; if (d->nosp < 255) d->nosp++; }
            else { cm_doc_wbreak(m); if (c == ' ') d->nosp = 0; }
        }
        d->st = d->str ? 0 : 3;
    } else {
        int tokc = !CM_DOC_WS(c) && !CM_DOC_DELIM(c);
        if (d->hexp) {                                        /* after '<': a hexadecimal string unless "<<" */
            d->hexp = 0;
            if (CM_DOC_HEX(c)) { d->str = 256; d->st = 0; d->tn = 0; d->sl = 0; cm_doc_text(d, c); tokc = -1; }
        }
        if (tokc > 0) {
            if (!d->tlen) d->tcls = (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' ? 1 : 3;
            d->tok = (d->tok + c + 1) * 0x2F0B3A55u;
            if (d->tlen < CM_DOC_TOK) { d->cur[d->tlen] = (uint8_t)c; d->pm &= d->prev[d->slot][d->tlen] == c; d->qm &= d->q[d->slot][d->tlen] == c; }
            if (d->tlen < 255) d->tlen++;
            d->st = d->tcls == 1 ? 1 : 2;
        } else if (!tokc) {
            if (d->tlen) {                                    /* a token ends */
                const uint32_t l = d->tlen < CM_DOC_TOK ? d->tlen : CM_DOC_TOK; const int tex = d->nosp >= 64;   /* no space in the strings lately: spaces are kerns and moves */
                uint8_t *pv = d->prev[d->slot]; memcpy(pv, d->cur, l); if (l < CM_DOC_TOK) memset(pv + l, 0, CM_DOC_TOK - l);
                if (d->tcls == 1) {                           /* a number: an operand; with no spaces in the strings, three digits or more end a word */
                    uint32_t nd = 0; while (nd < l && ((d->cur[nd] >= '0' && d->cur[nd] <= '9') || d->cur[nd] == '-')) nd++;
                    if (tex && nd >= 3 + (uint32_t)(d->cur[0] == '-')) cm_doc_wbreak(m);
                    if (d->arg < 15) d->arg++;
                    d->kern = d->tok; d->n2 = d->n1; d->n1 = d->tok; d->lname = 0;
                    memcpy(d->num[d->ni & 3], pv, CM_DOC_TOK); d->ni++;
                    cm_doc_extrap(d, l);
                } else if (d->tcls == 2) { d->name = d->tok; d->lname = 1; if (d->arg < 15) d->arg++; }
                else { d->op2 = d->op1; d->op1 = d->tok; d->arg = 0; d->lname = 0; if (tex) cm_doc_wbreak(m); }
                d->tok = 0; d->tlen = 0;
                d->key = d->lname ? d->name * 0x9E3779B1u + 1 : (d->op1 + d->arg) * 0x85EBCA6Bu;
                d->key2 = (d->op1 * 0x9E3779B1u + d->op2) * 0x85EBCA6Bu + d->arg + (d->lname ? d->name : 0) * 0xC2B2AE35u;
                d->slot = cm_hmix(d->key) >> 22; d->pm = d->qm = 1;
            }
            d->st = 3;
            if (c == '(') { d->str = 1; d->esc = 0; d->st = 0; d->tn = 0; d->sl = 0; }
            else if (c == '<') d->hexp = 1;
            else if (c == '/') { d->tcls = 2; d->tok = 0x2F0B3A55u; d->cur[0] = '/'; d->tlen = 1; d->st = 2; d->pm = d->prev[d->slot][0] == '/'; d->qm = 0; }
        }
    }
    if (d->rg) d->st = 4 + (m->rlen ? (uint32_t)(m->pos % m->rlen) & 3 : 0);
}

/* contexts 25-31 (and 8, 9 in the 16- and 32-bit tables of a font) for the next byte */
static inline void cm_doc_ctx(cm_t *m) {
    cm_doc_t *d = m->doc; const uint32_t c4 = m->c4, c1 = c4 & 0xff, mask = m->mask;
    if (d->rg) {                                              /* binary data: model 4's binary contexts */
        const uint32_t pos = (uint32_t)m->pos; const uint8_t *buf = m->buf;
        const uint32_t font = d->rg == 2 && d->fr > 1, r = font ? d->fr : m->rlen, col0 = font ? d->fcol : r ? pos % r : 0, col = col0 > 4095 ? 4095 : col0;
        const uint32_t ab = r && pos >= r ? buf[pos - r] : 0, ab2 = r && pos >= 2 * r ? buf[pos - 2 * r] : 0, tg = font ? d->ftag * 0x2F0B3A55u : 0;
        m->h[25] = cm_hmix((c4 & 0xff00ff00u) * 0x9E3779B1u + 7);
        m->h[26] = cm_hmix((c4 & 0xffff0000u) * 0x9E3779B1u + 16);
        m->h[27] = cm_hmix((c4 & 0x0000ff00u) * 0x85EBCA6Bu + 17);
        m->h[28] = cm_hmix((ab << 16 | ab2 << 8 | (r ? 1u : 0u)) * 0x9E3779B1u + r * 0x85EBCA6Bu + tg + 18);
        m->h[29] = cm_hmix((ab << 8 | c1) * 0xC2B2AE35u + r * 0x9E3779B1u + (font ? col + 1 : 0) * 0x2545F491u + 19);
        m->h[30] = cm_hmix((col << 8 | c1) * 0x2545F491u + r * 0x85EBCA6Bu + tg + 20);
        if (font && (r == 2 || r == 4) && pos >= col0 + 2 * r) {   /* the last two records a, b; the record so far */
            const uint8_t *rec = buf + pos - col0; const uint32_t a = cm_doc_be(rec - r, (int)r), b = cm_doc_be(rec - 2 * r, (int)r);
            const uint32_t e = (2 * a - b) << (32 - 8 * r), cur = col0 ? cm_doc_be(rec, (int)col0) : 0;
            const uint32_t eb = e >> (24 - 8 * col0) & 0xff, en = col0 + 1 < r ? e >> (16 - 8 * col0) & 0xff : 0, em = col0 ? cur == e >> (32 - 8 * col0) : 1;
            m->h[8] = cm_hmix((eb << 16 | en << 8 | col0 << 1 | em) * 0x9E3779B1u + tg + 0x208);
            m->h[9] = cm_hmix(a * 0x85EBCA6Bu + cur * 0xC2B2AE35u + col0 + tg + 0x209);
            if (r == 2 && pos >= col0 + 8) {                  /* 16-bit tables: records of 4 and 6 bytes are common (glyph and value, anchors) */
                const uint32_t w2 = b, w3 = cm_doc_be(rec - 6, 2), w4 = cm_doc_be(rec - 8, 2), hi = col0 ? c1 : 256u, k = tg + (hi << 1 | col0);
                const uint32_t e2 = (2 * w2 - w4) & 0xffff, e2b = col0 ? e2 & 0xff : e2 >> 8, e2m = col0 ? c1 == e2 >> 8 : 1;
                m->h[25] = cm_hmix(w2 * 0x9E3779B1u + k * 0x85EBCA6Bu + 0x225);
                m->h[26] = cm_hmix(w3 * 0x9E3779B1u + k * 0xC2B2AE35u + 0x226);
                m->h[27] = cm_hmix((a << 16 | w2) * 0x85EBCA6Bu + k * 0x9E3779B1u + 0x227);
                m->h[28] = cm_hmix((w2 << 16 | w3) * 0xC2B2AE35u + k * 0x2545F491u + 0x228);
                m->h[29] = cm_hmix(((a >> 8) << 16 | (w2 >> 8) << 8 | w3 >> 8) * 0x9E3779B1u + k * 0x85EBCA6Bu + 0x229);
                m->h[30] = cm_hmix((e2b << 1 | e2m) * 0x2545F491u + k * 0x9E3779B1u + 0x230);
            }
        }
        return;
    }
    if (d->str) {                                             /* in a string: orders over the string bytes only */
        const uint32_t hx = d->str == 256, ph = hx ? (d->tn & 3) + 1 : 0;
        m->h[25] = cm_hmix(((hx ? d->t4 : d->t4 & 0xffffff) + ph) * 0x9E3779B1u + 0x125);
        m->h[26] = cm_hmix(cm_hmix(d->t4 * 0x9E3779B1u + ph) + (hx ? d->t8 : d->t8 & 0xff) * 0x85EBCA6Bu + 0x126);
        m->h[27] = cm_hmix(((hx ? d->t4 & 0xffff : d->t4 & 0xff) + ph) * 0x9E3779B1u + d->kern * 0x85EBCA6Bu + 0x127);
        m->h[28] = cm_hmix(cm_hmix(d->t4 * 0x85EBCA6Bu + ph) + (hx ? d->t8 & 0xffff : 0) * 0x9E3779B1u + 0x128);
        m->h[29] = cm_hmix(((hx ? d->t4 : d->t4 & 0xffff) + ph) * 0xC2B2AE35u + d->name * 0x9E3779B1u + 0x129);
        if (mask >> 30 & 1) m->h[30] = cm_hmix(cm_hmix(d->t4 * 0xC2B2AE35u + ph) + (hx ? d->t8 : d->t8 & 0xffff) * 0x2545F491u + 0x130);
        if (mask >> 31) m->h[31] = cm_hmix(((d->t4 & 0xffff) + ph) * 0x2545F491u + (d->tn < 3 ? d->tn + 1 : 0) * 0x9E3779B1u + 0x131);
    } else {
        const uint32_t pos = d->tlen < CM_DOC_TOK - 1 ? d->tlen : CM_DOC_TOK - 1, p1 = pos < CM_DOC_TOK - 1 ? pos + 1 : pos;
        const uint8_t *pv = d->prev[d->slot], *p2 = d->num[(d->ni + 2) & 3], *q = d->q[d->slot];
        m->h[25] = cm_hmix(d->key * 0x9E3779B1u + d->tok * 0x85EBCA6Bu + 25);
        m->h[26] = cm_hmix(d->key2 * 0xC2B2AE35u + d->tok * 0x9E3779B1u + 26);
        m->h[27] = cm_hmix(((uint32_t)pv[pos] << 16 | (uint32_t)pv[p1] << 8 | c1) * 0x9E3779B1u + (pos << 1 | d->pm) * 0x85EBCA6Bu + 27);
        m->h[28] = cm_hmix((d->t4 & 0xff) * 0x85EBCA6Bu + d->tok * 0xC2B2AE35u + 28);
        m->h[29] = cm_hmix(((uint32_t)p2[pos] << 16 | (uint32_t)p2[p1] << 8 | c1) * 0x9E3779B1u + pos * 0x85EBCA6Bu + 29);
        if (mask >> 30 & 1) m->h[30] = cm_hmix(((uint32_t)q[pos] << 16 | (uint32_t)q[p1] << 8) * 0x9E3779B1u + (pos << 1 | d->qm) * 0x85EBCA6Bu + 30);
        if (mask >> 31) m->h[31] = cm_hmix((d->n1 * 0x9E3779B1u + d->n2) * 0x2545F491u + d->tok * 0x85EBCA6Bu + 31);
    }
}
/* context 31 in binary data: the byte the match model expects, with order 1 (after the match model has moved) */
static inline void cm_doc_ctx_match(cm_t *m, uint32_t eb, uint32_t lq) {
    if (m->doc->rg && (m->mask >> 31)) m->h[31] = cm_hmix((eb << 3 | lq) * 0x9E3779B1u + (m->c4 & 0xff) * 0x85EBCA6Bu + 23);
}

/* The encoder's test for document content (never the decoder's: the stream's mask says which contexts it has). PDF
 * syntax in sixteen slices of 4 KiB: object ends, dictionary types, and page-content operators after an operand
 * ("12 Tf", ")Tj", "] TJ", "0 0 m"), at least one per 128 bytes sampled; or a stream that starts as PDF with fewer than
 * four slices of packed data (a PDF whose streams were inflated; one with deflated streams or images is coded as
 * before). Integer arithmetic only: the choice is the same on every platform. */
static int cm_doc_detect(const uint8_t *s, size_t n) {
    if (n < 64) return 0;
    size_t tot = 0, hits = 0; int packed = 0;
    for (int k = 0; k < 16; k++) {
        size_t st = n / 16 * k, mm = n - st < 4096 ? n - st : 4096;
        const uint8_t *p = s + st;
        for (size_t i = 1; i + 4 < mm; i++) {
            const uint8_t a = p[i - 1], b = p[i], c = p[i + 1], e = p[i + 2];
            if (b == 'T' && (c == 'j' || c == 'J' || c == 'f' || c == 'd' || c == 'D' || c == 'm') && (a == ')' || a == ']' || a == '>' || a == ' ' || a == '\n') && (e == ' ' || e == '\n' || e == '\r' || e == '[' || e == '(' || e == '/' || e == '<')) {
                if (a == ' ' || a == '\n') { const uint8_t z = i >= 2 ? p[i - 2] : 0; if (!((z >= '0' && z <= '9') || z == ')' || z == ']' || z == '>')) continue; }
                hits++;
            } else if (a >= '0' && a <= '9' && (b == ' ' || b == '\n') && (c == 'm' || c == 'l' || c == 'c' || c == 'g' || c == 'G' || c == 'w') && (e == ' ' || e == '\n' || e == '\r')) hits++;
            else if (a >= '0' && a <= '9' && (b == ' ' || b == '\n') && ((c == 'r' && e == 'e') || (c == 'r' && e == 'g') || (c == 'R' && e == 'G') || (c == 'c' && e == 'm')) && (p[i + 3] == ' ' || p[i + 3] == '\n' || p[i + 3] == '\r')) hits++;
            else if (b == 'e' && c == 'n' && e == 'd' && i + 6 <= mm && !memcmp(p + i, "endobj", 6)) hits += 4;
            else if (b == '/' && c == 'T' && e == 'y' && i + 5 <= mm && !memcmp(p + i, "/Type", 5)) hits += 2;
        }
        tot += mm;
        if (mm == 4096) {                                     /* a slice of packed data: nearly every byte value 8 times or more */
            uint16_t cnt[256] = {0}; int full = 0;
            for (size_t i = 0; i < mm; i++) cnt[p[i]]++;
            for (int v = 0; v < 256; v++) full += cnt[v] >= 8;
            packed += full >= 240;
        }
    }
    return hits * 128 >= tot || (packed < 4 && !memcmp(s, "%PDF-", 5));
}
