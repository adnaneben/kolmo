/* Page statistics of the columnar route (codec 57): for each Parquet file, how many pages kc_transform split, how
 * many Snappy pages it re-created byte for byte (and in which variant), and the layout size. One TSV row per file:
 * file bytes pages plain snappy snappy_exact snappy_bytes snappy_exact_bytes keep other_codec layout variants
 * (layout 0: the route does not apply). Build: make build/kcol-stats. */
#include "kolmo.c"
int main(int argc, char **argv) {
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb"); if (!f) { perror(argv[a]); continue; }
        fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
        uint8_t *s = malloc(n > 0 ? (size_t)n : 1);
        if (!s || fread(s, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(s); continue; }
        fclose(f);
        kc_stats st; memset(&st, 0, sizeof st); size_t tn = 0;
        uint8_t *t = kc_transform(s, (size_t)n, &tn, &st, 0, NULL);
        printf("%s\t%ld\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%zu\t", argv[a], n, (unsigned long long)st.pages,
               (unsigned long long)st.plain, (unsigned long long)st.snappy, (unsigned long long)st.snappy_exact,
               (unsigned long long)st.snappy_bytes, (unsigned long long)st.snappy_exact_bytes, (unsigned long long)st.keep,
               (unsigned long long)st.other_codec, t ? tn : 0);
        for (int v = 0; v < SNP_NVAR; v++) printf("%s%d", v ? "," : "", st.var_hist[v]);
        printf("\n");
        const char *dd = getenv("KCOL_DUMP");                   /* KCOL_DUMP=path: write the last file's layout there */
        if (t && dd) { FILE *o = fopen(dd, "wb"); if (o) { fwrite(t, 1, tn, o); fclose(o); } }
        kc_free_layout(t, tn); free(s);
    }
    return 0;
}
