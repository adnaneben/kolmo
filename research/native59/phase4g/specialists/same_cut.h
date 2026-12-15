/* Isolated encoder experiment for pinned main. Test the *actual* stream
 * parser, including the kind of the single surviving segment. No heap.
 * With four slots mt_emit can still form a second segment. Its segment
 * count never decreases, so a single result is also single at MAXSEG.
 *
 * KCL1 excludes the ordinary prefix recognizers (including the overlarge
 * LE64 safetensors header). Decline ustar at +257 and magic that may
 * produce MK_PACKED away from byte zero. No tensor cut at U/5/9.
 * Thus the generic cut starts at [0,n) MK_DATA. Both trials also run
 * the same content segmentation where enabled. */
static int kc_same_cut(const uint8_t *t, size_t n) {
    if (kc_test_fail || mt_kcol_on || n < 16 || memcmp(t, "KCL1", 4) ||
        (n >= 1024 && !memcmp(t + 257, "ustar", 5)) || meta_packed(t, n)) return 0;
    uint64_t begin[4], end[4];
    uint32_t kind[4];
    mt_segs g = {begin, end, kind, 0, 4, MT_EXE_MIN, 0};
    mt_kcol_on = 1;
    int ok = mt_kcol(t, n, &g);
    mt_kcol_on = 0;
    return ok && g.k == 1 && !begin[0] && end[0] == n && kind[0] == MK_DATA;
}
