"""Generate a private encoder translation unit, refusing unpinned sources."""
from pathlib import Path
from hashlib import sha256
import sys

work = Path(sys.argv[1])
src = work / 'main/src/algo/pdfflate.c'
if sha256(src.read_bytes()).hexdigest() != '555d89c7a9505f6cee43f3d3a92f7232e5137ae5d977427df385a46d3915b893':
    raise RuntimeError('expected pinned pdfflate.c')
code = src.read_text()


def replace(old, new):
    global code
    if code.count(old) != 1:
        raise RuntimeError(old)
    code = code.replace(old, new)


replace('#include <string.h>', '#include <string.h>\n#include "meter.h"')
replace('    w.ref = comp;', '    meters.trials++;\n    w.ref = comp;')
replace('    static const int mem_order', '    meters.calls++;\n    static const int mem_order')
replace('int kolmo_pdfd_forward(', '#include "policy.h"\nstatic int scan(')
replace('    kolmo_pdfd_stats st;', '''    policy_state state = {0};
    meters.state_bytes = sizeof state;
    meters.scans++;
    kolmo_pdfd_stats st;''')
replace('        st.streams++;', '''        st.streams++;
        meters.inflated_streams++;
        meters.inflated_bytes += un;''')
replace('        if (used >= min_comp && un <= max_layout && layout - used <= max_layout - un) {',
        '''        int fits = used >= min_comp && un <= max_layout && layout - used <= max_layout - un;
        if (used >= min_comp && !fits) meters.skipped_layout++;
        if (!fits && policy >= HALF &&
            can_swap(&state, &st, opts, in, n, i, q, used, u, un, pos, body.cap, max_layout)) {
            meters.attempts++;
            /* Only a proved byte-exact result commits. On decline the first
             * layout, counters and recipe are still intact. The active
             * stream is last and both writers already have capacity. */
            if (find_setting(ws, u, un, in + q, used, kinds, &sh, &set, &work) ||
                (policy == PROVED && terminal_diff(in+q, used, u, un, q,
                    max_layout - un - (n - used), recipe.cap, &diff, &set))) {
                meters.swaps++;
                body.pos = recipe.pos = pos = count = 0;
                layout = n;
                st.rebuilt = 0;
                st.deflate_bytes = st.inflated_bytes = 0;
                have = 1;
                if (set.kind == PDFD_KIND_REFLATE) {
                    st.reflated++;
                    st.diff_bytes += set.dn;
                } else {
                    st.matched_kind[set.kind == PDFD_KIND_STORED ? PD_NSTRATEGY : set.strategy]++;
                    if (set.kind == PDFD_KIND_ZLIB) st.matched_mem[set.mem]++;
                }
            }
        }
        if (fits) {''')
replace('''            if (find_setting(ws, u, un, in + q, used, kinds, &sh, &set, &work)) {
                have = 1;''',
        '''            uint64_t before = work;
            if (policy >= HALF &&
                reuse_diff(&state.last, in, q, used, un, kinds,
                           max_layout - un - (layout - used), &set, &work)) {
                have = 1;
                st.reflated++;
                st.diff_bytes += set.dn;
            } else if (policy >= REPEAT ?
                       repeat_lookup(&state.settings,in,q,ws,u,un,used,kinds,&sh,&set,&work) :
                       find_setting(ws, u, un, in + q, used, kinds, &sh, &set, &work)) {
                have = 1;''')
replace('                ko.max_raw = un;', '                meters.krf_calls++;\n                ko.max_raw = un;')
replace('                        st.diff_bytes += dn;', '''                        st.diff_bytes += dn;
                        if (policy >= HALF && dn && dn <= sizeof state.last.data) {
                            state.last = (diff_slot){.q=q, .used=used, .un=un, .dn=dn,
                                                      .kinds=kinds, .charge=work-before};
                            memcpy(state.last.data, diff, dn);
                        }''')
replace('                st.rebuilt++;', '''                if (!st.rebuilt) state.first_i = i;
                st.rebuilt++;''')
replace('    free(file.buf); free(recipe.buf); free(body.buf);', '''    meters.work += work;
    meters.limit = work_max;
    meters.waste += waste;
    meters.layout = layout;
    meters.ceiling = max_layout;
    uint64_t allocated = file.cap + recipe.cap + body.cap;
    if (allocated > meters.allocated) meters.allocated = allocated;
    free(file.buf); free(recipe.buf); free(body.buf);''')
(work / 'overlay.c').write_text(code + '\n#include "driver.c"\n')
