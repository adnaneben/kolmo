/* The plan of a block: transform and its parameters, chosen by plan/planner.c. */
typedef struct { int t, a, b, c; fset_t *fs; img_plan_t img; rec_plan_t *rec; int wide; int experimental_dna, experimental_table, experimental_pcm; uint32_t kgw; int verify; int lines; int packed; int fastf; int fdw, fdh;   /* fdw, fdh: with fastf 2, the declared float width and head when the analysis chose another width (0: the plan's own); lines: blocks end at line ends (KOLMO_T_COLUMNS); kgw: IMG8 or DEC64 row bytes; verify: code graph blocks plainly too, keep the smaller; packed: compressed content (plan/meta.c), stored when the probe finds it incompressible; fastf: 1 levels 1-2, a declared tensor type: graph leaves for speed (kg_encode_fast; b = 16 | element width, 1 for none); 2 levels 3 and up, a declared float type under the float graph: kg_encode_fast tried too, the smaller kept */
    int cmp; uint8_t *cmpz; size_t cmpzn, cmpn;   /* ultra: table columns under codec 25 (cmpz: the coded block, when the planner's sample was the whole block) */
#ifdef KOLMO_FRONTIER
    frontier_lags lags;
#endif
} plan_t;   /* tp/tbl: a=delim b=quotes c=k-1 | shuf: a=w b=ch c=delta; fs: formulas (encoder) */
