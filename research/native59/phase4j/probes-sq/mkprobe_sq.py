#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# mkprobe_sq.py: apply lane SQ's probe switches to a SCRATCH copy of phase4j (never to the committed sources).
#
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only (ROUND10.md section 3 "Lane SQ": "Probes in probes-sq/
# only, applied to scratch trees (git archive 895f715b) with DQ's mkdq.sh 'plain' method"). Every edit is an exact text
# substitution that must match the stated number of times (the script stops otherwise), and every inserted line is
# inside #ifdef SQ_* / DQ_*, so a build without those switches compiles exactly p4j-r9's statements (checked by
# comparing __text sections with otool -t: probes-sq/textcmp.sh).
#
# Switches:
#   SQ_K4  (decision 10, "the K4 rule"): pjm_segments(n) keeps K in {1, 2, 3, 4, 8}: a block that the rule
#          n / PJM_SEG_BYTES would cut into 5, 6 or 7 segments is cut into 4 instead (8 and up stay SEG_MAX = 8).
#          Why: at 4 threads, 5-7 equal segments take two rounds of the team (the fifth to seventh segment run
#          after the first four), while 4 segments take one. Both directions call pjm_segments(), so encoder and
#          decoder of the same build agree; frames of this build decode only with this build. Used with
#          -DPJM_SEG_BYTES=(1u<<20) (oracle p4j-sq-o1mK4).
#   DQ_HT  (decision 9, the HT arm of slot 2): lane DQ's probe, copied unchanged from claude/p4j-dq e09a9711
#          probes-dq/mkprobe.py: choose_depths() and depths_from_counts() take the optimal alphabetic tree on the same
#          floored weights (Garsia and Wachs, "A new algorithm for minimum cost binary trees", SIAM J. Comput. 6(4),
#          1977; phase 1 in the quadratic form of Knuth, TAOCP vol. 3, 2nd ed., section 6.2.2) instead of bisect();
#          where its deepest leaf is deeper than LEAN_MAXD = 21, bisect() as today. Encoder only (floor 12 = today's
#          FLOOR_SHIFT); every decoder reads any complete alphabetic code (tree_from_depths()).
# Usage: mkprobe_sq.py DIR   (DIR = a scratch copy of research/native59/phase4j at 895f715b)
import sys, os

d = sys.argv[1]


def sub(path, old, new, count=1):
    p = os.path.join(d, path)
    s = open(p).read()
    k = s.count(old)
    if k != count:
        sys.exit(f"mkprobe_sq: {path}: expected {count} match(es), found {k}: {old[:70]!r}")
    s = s.replace(old, new)
    open(p, "w").write(s)


# ---------------------------------------------------------------- SQ_K4 (pjm.c, pjm_segments)
sub("model/pjm.c",
    "size_t pjm_segments(size_t n) {\n    size_t k = n / PJM_SEG_BYTES;\n    return k < 1 ? 1 : k > SEG_MAX ? SEG_MAX : k;\n}\n",
    "size_t pjm_segments(size_t n) {\n    size_t k = n / PJM_SEG_BYTES;\n"
    "#ifdef SQ_K4\n"
    "    /* CLAUDE 2026-12-27 (lane SQ): PROBE ONLY (not a codec change). K in {1, 2, 3, 4, 8}: 5-7 segments -> 4. */\n"
    "    if (k > 4 && k < SEG_MAX) k = 4;\n"
    "#endif\n"
    "    return k < 1 ? 1 : k > SEG_MAX ? SEG_MAX : k;\n}\n")
print("mkprobe_sq: SQ_K4 applied")

# ---------------------------------------------------------------- DQ_HT (pjm.c), lane DQ's probe unchanged
HT_FN = r'''#ifdef DQ_HT
/* CLAUDE 2026-12-26 (lane DQ): PROBE ONLY (not a codec change). The optimal alphabetic tree on the weights bisect()
 * gets (already floored): Garsia and Wachs, "A new algorithm for minimum cost binary trees", SIAM J. Comput. 6(4),
 * 1977; phase 1 in the quadratic form of Knuth, TAOCP vol. 3, 2nd ed., section 6.2.2: find the first consecutive
 * x, y, z with x <= z, merge x and y, re-insert the sum after the nearest element to its left that is >= the sum;
 * phase 2 reads the leaf levels, which tree_from_depths() turns into the canonical alphabetic code. Locals only
 * (segments are coded on several threads). Deeper than LEAN_MAXD: bisect(), as today.
 * CLAUDE 2026-12-27 (lane SQ): copied unchanged into probes-sq/mkprobe_sq.py for the HT arm on p4j-r9's tree. */
static void dq_ht(const uint64_t *w, const int *syms, int ns, uint8_t *depth, unsigned *deepest) {
    uint64_t wt[260];
    int node[260], par[512];
    unsigned dep[512];
    int len = 0, next = ns;
    wt[len] = ~(uint64_t)0; node[len++] = -1;
    for (int i = 0; i < ns; i++) { wt[len] = w[syms[i]]; node[len++] = i; }
    wt[len] = ~(uint64_t)0; node[len++] = -1;
    while (len > 3) {
        int j = 1;
        while (!(wt[j] <= wt[j + 2])) j++;
        const uint64_t s = wt[j] + wt[j + 1];
        const int nn = next++;
        par[node[j]] = nn;
        par[node[j + 1]] = nn;
        memmove(&wt[j], &wt[j + 2], (size_t)(len - j - 2) * sizeof wt[0]);
        memmove(&node[j], &node[j + 2], (size_t)(len - j - 2) * sizeof node[0]);
        len -= 2;
        int k = j - 1;
        while (wt[k] < s) k--;
        memmove(&wt[k + 2], &wt[k + 1], (size_t)(len - k - 1) * sizeof wt[0]);
        memmove(&node[k + 2], &node[k + 1], (size_t)(len - k - 1) * sizeof node[0]);
        wt[k + 1] = s;
        node[k + 1] = nn;
        len++;
    }
    const int root = node[1];
    dep[root] = 0;
    for (int v = root - 1; v >= 0; v--) dep[v] = dep[par[v]] + 1;
    unsigned mx = 0;
    for (int i = 0; i < ns; i++) if (dep[i] > mx) mx = dep[i];
    if (mx > LEAN_MAXD) { bisect(w, syms, 0, ns, 0, depth, deepest); return; }
    for (int i = 0; i < ns; i++) depth[syms[i]] = (uint8_t)dep[i];
    *deepest = mx;
}
#endif
/* Encoder only: count run heads, choose the leaf depths. Returns 1 when a shaped tree is used. */
'''
sub("model/pjm.c", "/* Encoder only: count run heads, choose the leaf depths. Returns 1 when a shaped tree is used. */\n", HT_FN)
sub("model/pjm.c", "    bisect(w, syms, 0, ns, 0, shaped, &deepest);\n",
    "#ifdef DQ_HT\n    dq_ht(w, syms, ns, shaped, &deepest);\n#else\n    bisect(w, syms, 0, ns, 0, shaped, &deepest);\n#endif\n",
    count=2)
print("mkprobe_sq: DQ_HT applied")
