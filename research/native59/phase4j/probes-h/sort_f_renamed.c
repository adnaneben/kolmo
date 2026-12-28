/* SPDX-License-Identifier: Apache-2.0
 * CLAUDE 2026-12-17 (lane H): new file, not Codex code. The reference sorter for sa_cmp.c: probes-h/sort_f.c is a
 * verbatim copy of phase4j/sort.c at claude/p4j-f 64a28fa7 (lane A's C1-C8 on Codex's P4B1 sorter), compiled here
 * with its entry points renamed f_*, so that one program can link it next to the current sort.c. */
#define b4_sa f_b4_sa
#define b4_forward f_b4_forward
#define b4_forward_col f_b4_forward_col
#define b4_inverse f_b4_inverse
#include "sort_f.c"
