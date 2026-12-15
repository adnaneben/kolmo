/* SPDX-License-Identifier: Apache-2.0
 * Independent prefix doubling. The extra terminal is a real row and a
 * virtual character. Also supports the distinct cyclic test domain.
 */
static unsigned key(const Byte *s, unsigned n, unsigned i) {
    return i == n ? 0 : s[i] + 1u;
}

/* work has 3*(n+1) words. Positive n only. */
static Word *order(const Byte *s, unsigned n, int cyclic, Word *work) {
    unsigned m = n + !cyclic;
    Word *a = work, *b = a + m, *r = b + m;
    unsigned count[4096] = {0};
    for (unsigned i = 0; i < m; ++i) ++count[key(s,n,i)];
    for (unsigned i = 1; i <= 256; ++i) count[i] += count[i-1];
    for (unsigned i = m; i--;) a[--count[key(s,n,i)]] = i;
    unsigned groups = 0;
    for (unsigned j = 0; j < m; ++j) {
        if (j) groups += key(s,n,a[j]) != key(s,n,a[j-1]);
        r[a[j]] = groups;
    }

    for (unsigned d = 1; d < m && groups+1 < m; d <<= 1) {
        /* Already sorted by second key after rotating the indices. */
        for (unsigned j = 0; j < m; ++j) a[j] += (a[j] < d ? m : 0u) - d;
        for (unsigned shift = 0; groups >> shift; shift += 12) {
            unsigned bins = (groups >> shift) + 1;
            if (bins > 4096) bins = 4096;
            memset(count, 0, bins * sizeof *count);
            for (unsigned j = 0; j < m; ++j)
                ++count[(r[a[j]] >> shift) & 4095];
            for (unsigned j = 1; j < bins; ++j) count[j] += count[j-1];
            for (unsigned j = m; j--;) {
                unsigned p = a[j];
                b[--count[(r[p] >> shift) & 4095]] = p;
            }
            Word *tmp = a; a = b; b = tmp;
        }
        groups = 0;
        b[a[0]] = 0;
        for (unsigned j = 1; j < m; ++j) {
            unsigned p = a[j-1], q = a[j];
            unsigned u = p+d, v = q+d;
            if (u >= m) u -= m;
            if (v >= m) v -= m;
            groups += r[p] != r[q] || r[u] != r[v];
            b[q] = groups;
        }
        Word *tmp = r; r = b; b = tmp;
    }
    if (cyclic && groups+1 < m) {
        /* Equal rotations are ordered by increasing start, explicitly. */
        for (unsigned j = m; j--;) b[r[a[j]]] = j;
        for (unsigned i = 0; i < m; ++i) a[b[r[i]]++] = i;
    }
    return a;
}

static void column(const Byte *s, unsigned n, Word *work, Byte *last, Word *sample,
                   unsigned step) {
    Word *a = order(s,n,0,work);
    unsigned k = 0;
    for (unsigned j = 0; j <= n; ++j) {
        unsigned p = a[j];
        if (p < n && p % step == 0) sample[p/step] = j;
        if (p) last[k++] = s[p-1];
    }
}

/* Consecutive strips walk backwards together. Invalidate a link immediately
 * after using it. This detects a repeated visit even across sampled chains. */
static int recover(Byte *s, unsigned n, Word *link, const Word *sample, unsigned step) {
    unsigned count[256] = {0};
    for (unsigned i = 0; i < n; ++i) ++count[s[i]];
    unsigned pos = 1;
    for (unsigned c = 0; c < 256; ++c) {
        unsigned f = count[c]; count[c] = pos; pos += f;
    }
    unsigned strips = (n-1)/step+1, left[SAMPLES], row[SAMPLES];
    for (unsigned j = 0; j < strips; ++j) {
        if (!sample[j] || sample[j] > n) return 0;
        left[j] = j+1 == strips ? n : (j+1)*step;
        row[j] = j+1 == strips ? 0 : sample[j+1];
    }
    link[sample[0]] = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned c = s[i];
        link[i+(i >= sample[0])] = (count[c]++ << 8) | c;
    }
    for (unsigned t = 0; t < step && t < n; ++t) {
        for (unsigned j = 0; j < strips; ++j) {
            if (left[j] == j*step) continue;
            unsigned k = row[j];
            Word edge = link[k];
            if (!edge) return 0;
            link[k] = 0;
            s[--left[j]] = (Byte)edge;
            row[j] = edge >> 8;
        }
    }
    for (unsigned j = 0; j < strips; ++j)
        if (row[j] != sample[j]) return 0;
    return 1;
}
