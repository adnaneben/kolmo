/* SPDX-License-Identifier: Apache-2.0
 * Phase 4I C. One bounded block, disjoint buffers. See README.md for IC.
 * All choices use exact byte costs, including the exception positions.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { LIMIT = 1 << 21, MAX_WIDTH = 32, HEADER = 10 };
enum { RAW, CONSTANT, VALUE_MAP, VALUE_GAPS, STEP_MAP, STEP_GAPS };

typedef struct {
    uint8_t tag, seed, step;
    size_t errors, bytes;
} Column;

static uint32_t checksum(const uint8_t *s, size_t n) {
    uint32_t v = UINT32_MAX;
    for (size_t i = 0; i < n; i++) {
        v ^= s[i];
        for (unsigned b = 0; b < 8; b++)
            v = (v >> 1) ^ (v & 1 ? UINT32_C(0xedb88320) : 0);
    }
    return ~v;
}

static size_t octets(size_t v) {
    return v < 128 ? 1 : v < 16384 ? 2 : 3;
}

static uint8_t peak(const uint32_t h[256]) {
    unsigned best = 0;
    for (unsigned i = 1; i < 256; i++)
        if (h[i] > h[best]) best = i;
    return (uint8_t)best;
}

static uint8_t error_at(const uint8_t *x, size_t i, size_t w, const Column *c) {
    int base = c->tag >= STEP_MAP ? x[i - w] + c->step : c->seed;
    return (uint8_t)(x[i] - base);
}

/* x points at the first byte of this column. All bounds are in rows. */
static void price(const uint8_t *x, size_t rows, size_t w, Column c, Column *best) {
    size_t first = c.tag >= STEP_MAP;
    size_t shared = 2 + first + c.errors;  /* tag, seed, [step], residuals */
    if (shared >= best->bytes) return;
    c.bytes = shared + (rows - first + 7) / 8;
    if (c.bytes < best->bytes) *best = c;
    c.tag++;  /* bitmap -> gaps */
    c.bytes = shared + octets(c.errors);
    size_t from = first;
    for (size_t r = first; r < rows && c.bytes < best->bytes; r++) {
        if (error_at(x, r * w, w, &c)) {
            c.bytes += octets(r - from);
            from = r + 1;
        }
    }
    if (c.bytes < best->bytes) *best = c;
}

static Column choose(const uint8_t *x, size_t rows, size_t w) {
    Column best = {RAW, 0, 0, 0, 1 + rows};
    if (rows == 1) return best;
    uint32_t changes[256] = {0};
#ifndef I4C_NO_MODAL
    uint32_t values[256] = {0};
    values[x[0]]++;
#endif
    for (size_t r = 1; r < rows; r++) {
        uint8_t next = x[r * w];
        changes[(uint8_t)(next - x[(r - 1) * w])]++;
#ifndef I4C_NO_MODAL
        values[next]++;
#endif
    }
    if (changes[0] == rows - 1)
        return (Column){CONSTANT, x[0], 0, 0, 2};
#ifndef I4C_NO_MODAL
    uint8_t seed = peak(values);
    price(x, rows, w, (Column){VALUE_MAP, seed, 0, rows - values[seed], 0}, &best);
#endif
    uint8_t step = peak(changes);
    price(x, rows, w, (Column){STEP_MAP, x[0], step, rows - 1 - changes[step], 0}, &best);
    return best;
}

static int put_number(uint8_t **p, const uint8_t *end, size_t v) {
    do {
        if (*p == end) return 0;
        *(*p)++ = (uint8_t)((v & 127) | (v >= 128 ? 128 : 0));
        v >>= 7;
    } while (v);
    return 1;
}

static int emit(const uint8_t *x, size_t rows, size_t w, Column c, uint8_t *p) {
    const uint8_t *end = p + c.bytes;
    *p++ = c.tag;
    if (c.tag == RAW) {
        for (size_t r = 0; r < rows; r++) *p++ = x[r * w];
        return p == end;
    }
    *p++ = c.seed;
    if (c.tag == CONSTANT) return p == end;
    size_t first = c.tag >= STEP_MAP;
    if (first) *p++ = c.step;
    uint8_t *map = NULL;
    if (c.tag & 1) {
        if (!put_number(&p, end, c.errors)) return 0;
    } else {
        size_t span = (rows - first + 7) / 8;
        if (span > (size_t)(end - p)) return 0;
        map = p;  /* already zeroed */
        p += span;
    }
    size_t from = first;
    for (size_t r = first; r < rows; r++) {
        uint8_t e = error_at(x, r * w, w, &c);
        if (!e) continue;
        if (map) map[(r - first) / 8] |= (uint8_t)(1u << ((r - first) & 7));
        else if (!put_number(&p, end, r - from)) return 0;
        if (p == end) return 0;
        *p++ = e;
        from = r + 1;
    }
    return p == end;
}

size_t i4c_enc(const uint8_t *x, size_t n, uint8_t *out, size_t cap) {
    if (!x || !out || n <= HEADER + 2 || n > LIMIT || cap < HEADER + 2) return 0;
    size_t best = n, width = 0;
    Column plan[MAX_WIDTH], trial[MAX_WIDTH];
    for (size_t w = 1; w <= MAX_WIDTH && w <= n; w++) {
        size_t total = HEADER;
        if (total + 2 * w >= best) break;
        for (size_t j = 0; j < w; j++) {
            trial[j] = choose(x + j, 1 + (n - 1 - j) / w, w);
            total += trial[j].bytes;
            if (total >= best) break;
        }
        if (total < best) {
            best = total;
            width = w;
            memcpy(plan, trial, w * sizeof(Column));
        }
    }
    if (!width || best > cap) return 0;
    uint8_t *buf = calloc(best, 1);
    if (!buf) return 0;
    buf[0] = 'I';
    buf[1] = 'C';
    for (unsigned i = 0; i < 3; i++) buf[2 + i] = (uint8_t)(n >> (8 * i));
    buf[5] = (uint8_t)width;
    uint32_t crc = checksum(x, n);
    for (unsigned i = 0; i < 4; i++) buf[6 + i] = (uint8_t)(crc >> (8 * i));
    size_t offset = HEADER;
    for (size_t j = 0; j < width; j++) {
        if (plan[j].bytes > best - offset ||
            !emit(x + j, 1 + (n - 1 - j) / width, width, plan[j], buf + offset)) {
            free(buf);
            return 0;
        }
        offset += plan[j].bytes;
    }
    if (offset == best) memcpy(out, buf, best);
    free(buf);
    return offset == best ? best : 0;
}

/* Exception counts and skips are smaller than 2^21. */
static int number(const uint8_t **p, const uint8_t *end, size_t *v) {
    *v = 0;
    for (unsigned shift = 0; shift < 21; shift += 7) {
        if (*p == end) return 0;
        unsigned b = *(*p)++;
        *v |= (size_t)(b & 127) << shift;
        if (b < 128) return shift == 0 || b != 0;
    }
    return 0;
}

static int read_column(const uint8_t **p, const uint8_t *end,
                       uint8_t *x, size_t rows, size_t w) {
    if (end - *p < 2) return 0;
    unsigned tag = *(*p)++;
    if (tag > STEP_GAPS) return 0;
    if (tag == RAW) {
        if (rows > (size_t)(end - *p)) return 0;
        for (size_t r = 0; r < rows; r++) x[r * w] = *(*p)++;
        return 1;
    }
    uint8_t seed = *(*p)++;
    if (tag == CONSTANT) {
        for (size_t r = 0; r < rows; r++) x[r * w] = seed;
        return 1;
    }
    size_t first = tag >= STEP_MAP, span = rows - first;
    uint8_t step = 0;
    if (first) {
        if (!span || *p == end) return 0;
        x[0] = seed;
        step = *(*p)++;
    }
    /* Scatter nonzero residuals into the zeroed destination first. */
    if (tag & 1) {
        size_t count, from = first;
        if (!number(p, end, &count) || count >= span) return 0;
        for (size_t i = 0; i < count; i++) {
            size_t skip;
            if (!number(p, end, &skip) || skip >= rows - from) return 0;
            from += skip;
            if (*p == end || !**p) return 0;
            x[from * w] = *(*p)++;
            from++;
        }
    } else {
        size_t bytes = (span + 7) / 8, count = 0;
        if (bytes > (size_t)(end - *p)) return 0;
        const uint8_t *map = *p;
        *p += bytes;
        if ((span & 7) && (map[bytes - 1] >> (span & 7))) return 0;
        for (size_t i = 0; i < span; i++) {
            if ((map[i / 8] >> (i & 7)) & 1) {
                if (*p == end || !**p) return 0;
                x[(first + i) * w] = *(*p)++;
                count++;
            }
        }
        if (count >= span) return 0;
    }
    for (size_t r = first; r < rows; r++) {
        int base = first ? x[(r - 1) * w] + step : seed;
        x[r * w] = (uint8_t)(base + x[r * w]);
    }
    return 1;
}

int i4c_dec(const uint8_t *src, size_t z, uint8_t *out, size_t n) {
    if (!src || !out || n > LIMIT || z < HEADER + 2 || z >= n) return 1;
    if (src[0] != 'I' || src[1] != 'C') return 1;
    for (unsigned i = 0; i < 3; i++)
        if (src[2 + i] != (uint8_t)(n >> (8 * i))) return 1;
    size_t w = src[5];
    if (!w || w > MAX_WIDTH || w > n || z < HEADER + 2 * w) return 1;
    uint32_t crc = 0;
    for (unsigned i = 0; i < 4; i++) crc |= (uint32_t)src[6 + i] << (8 * i);
    uint8_t *tmp = calloc(n, 1);
    if (!tmp) return 1;
    const uint8_t *p = src + HEADER, *end = src + z;
    for (size_t j = 0; j < w; j++) {
        if (!read_column(&p, end, tmp + j, 1 + (n - 1 - j) / w, w)) {
            free(tmp);
            return 1;
        }
    }
    int ok = p == end && checksum(tmp, n) == crc;
    if (ok) memcpy(out, tmp, n);
    free(tmp);
    return !ok;
}
