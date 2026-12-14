/* SPDX-License-Identifier: Apache-2.0 */
#ifndef NATIVE59_P4_COPIES_H
#define NATIVE59_P4_COPIES_H
#include <stddef.h>
#include <stdint.h>
/* Phase 3 filter 1 encoder substitution. Requires n bytes of destination
 * and p3_hash_bytes(n) aligned workspace, all buffers disjoint. Zero
 * means declined, as in p3_copies. Decode with unchanged p3_expand. */
size_t p4_copies(const uint8_t *x,size_t n,uint8_t *res,void *table);
#endif
