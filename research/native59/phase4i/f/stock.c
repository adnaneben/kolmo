/* SPDX-License-Identifier: Apache-2.0
 * Independent, unmodified stock translation units, outside the reservation. */
#include "records.h"
int main(void) {
    background();
    Record r;
    uint8_t x[MAX_N], y[MAX_Z], decoded[MAX_N], check[MAX_N], expected[MAX_Z];
    while (fread(&r, sizeof r, 1, stdin)) {
        assert(r.step < NSTEPS && r.n == steps[r.step].n && r.z <= MAX_Z);
        assert(fread(x, 1, r.n, stdin) == r.n);
        assert(fread(y, 1, r.z, stdin) == r.z);
        generate(check, steps[r.step], r.id);
        assert(!memcmp(check, x, r.n));
        size_t z = r.kind ?
            kolmo_klzh2_compress(x, r.n, expected, kolmo_klzh_bound(r.n), steps[r.step].level)
            : kolmo_krans_compress(x, r.n, expected, kolmo_krans_bound(r.n));
        if (!r.fault || r.z) assert(r.z == z && !memcmp(expected, y, z));
        if (r.z) {
            memset(decoded, 0, r.n);
            assert(!(r.kind ? kolmo_klzh2_decompress(y, r.z, decoded, r.n)
                            : kolmo_krans_decompress(y, r.z, decoded, r.n)));
            assert(!memcmp(decoded, x, r.n));
        }
        if (r.ok) {
            assert(r.z && fread(check, 1, r.n, stdin) == r.n);
            assert(!memcmp(check, x, r.n));
        } else assert(!r.z || r.fault);
    }
    assert(feof(stdin) && !ferror(stdin));
}
