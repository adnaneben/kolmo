/* SPDX-License-Identifier: Apache-2.0
 * Private PDF overlay. These checks apply only to the terminal swap. */
enum { FIRST_FIT, ORIGINAL, REUSE, ADMIT };
static int arm;
static struct {
    uint64_t budget, minimum, proposed, before_search, before_diff, after_proof;
} admission;

static int confirm(const kolmo_pdfd_kinds *caller, const uint8_t *in, size_t n,
                   size_t gate, uint64_t bytes) {
    kolmo_pdfd_kinds repeat;
    if (arm < REUSE) {
        meters.extra_census++;
        kolmo_pdfd_census(in, n, gate, NULL, &repeat);
        caller = &repeat;
    }
    /* Only the two fields independent of jpeg_gate matter. */
    return caller->streams == 2 && caller->flate == bytes;
}

/* Exactly one record, no Type 1 or font transform, complete trailing gap.
 * Inputs to this function have already passed 4G can_swap (n <= UINT32_MAX). */
static uint64_t prospective(size_t n, size_t used, size_t un, size_t record) {
    size_t recipe = uvar_len(1) + record;
    return (uint64_t)(n - used) + un + 4 + uvar_len(recipe) + recipe;
}

static int permit_search(const uint8_t *p, size_t n, size_t q, size_t used, size_t un) {
    /* find_setting can try a stored match only on this prefix. Stored
     * parameters cost >=2 bytes, zlib 3 and wrapped diff >=1+3. */
    size_t parameters = (p[2] & 0xfe) == 0 ? 2 : 3;
    size_t record = uvar_len(q) + uvar_len(un) + 1 + parameters;
    admission.minimum = prospective(n, used, un, record);
    if (arm != ADMIT || admission.minimum <= admission.budget) return 1;
    admission.before_search++;
    return 0;
}

static int permit_diff(size_t n, size_t q, size_t used, size_t un) {
    /* kreflate.c always wraps successful zlib diffs with two header
     * bytes and a flag. Never assume the typical size of a diff. */
    const pd_set least = {.kind = PDFD_KIND_REFLATE, .dn = 3};
    if (arm != ADMIT || prospective(n, used, un, record_len(q, un, &least)) <= admission.budget)
        return 1;
    admission.before_diff++;
    return 0;
}

static int permit_commit(size_t n, size_t q, size_t used, size_t un, const pd_set *set) {
    admission.proposed = prospective(n, used, un, record_len(q, un, set));
    if (arm != ADMIT || admission.proposed <= admission.budget) return 1;
    admission.after_proof++;
    return 0;
}
