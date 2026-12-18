"""Recreate a reversible research patch against pinned main. Write only in a temporary copy."""
import difflib, sys
import pathlib
import subprocess
base="8e2d15029a09eebb9060f473a774c944774304c8"
path="src/core/compress.c"
before=subprocess.check_output(["git","show",base+":"+path],text=True)
def change(source,old,new):
    if source.count(old)!=1: raise ValueError(old)
    return source.replace(old,new)
s=change(before,"""    sq_layout_free(t, tn); t = NULL;
    if (m != MAP_FAILED) { munmap(m, n); m = MAP_FAILED; }
    {   /* the normal path first, into memory */""","""    /* P4B. Decide eligibility while the first layout is still live.
     * Do not retain it across normal coding. Keep the unmodified normal
     * frame as fallback and honour the test force flag. */
    const size_t zl_first = sql_probe(t, tn), zr_first = sql_probe(s, n);
    const int try_again = sql_force_route ||
        (uint64_t)zl_first * 256 <= (uint64_t)zr_first * KOLMO_SQL_PROBE;
    sq_layout_free(t, tn); t = NULL;
    if (m != MAP_FAILED) { munmap(m, n); m = MAP_FAILED; }
    {   /* the normal path first, into memory */""")
s=change(s,"    if (best <= HDR + IDX + 4 + 1) goto normal;","    if (!try_again || best <= HDR + IDX + 4 + 1) goto normal;")
s=change(s,"""    if (t) {
        /* the probe: the size probe (KLZH2 1, common.h) of the layout against that of the database */
        size_t zl = sql_probe(t, tn), zr = sql_probe(s, n);
        if ((uint64_t)zl * 256 > (uint64_t)zr * KOLMO_SQL_PROBE && !sql_force_route) { sq_layout_free(t, tn); t = NULL; }
        else sum = blk_sum(s, n);
    }""","""    if (t) sum = blk_sum(s, n);""")
if "--ultra-only" in sys.argv:
    s=change(s,"    if (ultra && in && srb_buf_need(tn)", """    const int gif_u = ultra && st.rebuilt[SRB_K_GIF] &&
        n >= 6 && (!memcmp(s, "GIF87a", 6) || !memcmp(s, "GIF89a", 6));
    if (ultra && in && !gif_u && srb_buf_need(tn)""")
else:
    s=change(s,"    if (in) z = compress_impl(t, -1, tn, in, -1, ic, &qn);","""    /* P4B. A GIF with a complete level-9 nested candidate can omit
     * the second nested pass. Its format and the plain comparison stay. */
    const int gif9 = ultra && in9 && st.rebuilt[SRB_K_GIF] &&
        n >= 6 && (!memcmp(s, "GIF87a", 6) || !memcmp(s, "GIF89a", 6));
    if (in && !gif9) z = compress_impl(t, -1, tn, in, -1, ic, &qn);""")
print("".join(difflib.unified_diff(before.splitlines(True),s.splitlines(True),"a/"+path,"b/"+path)),end="")
