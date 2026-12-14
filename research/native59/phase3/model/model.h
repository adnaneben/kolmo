/* SPDX-License-Identifier: Apache-2.0 */
#ifndef N59_P3_MODEL_H
#define N59_P3_MODEL_H
#include <stddef.h>
#include <stdint.h>

/* Experimental BWT-column model. Disjoint buffers including 8-aligned
 * malloc workspace. Variant 0 mixes contexts, 1 is the count ablation.
 * Max column 128 MiB. Both APIs return 0 on success, -1 on error.
 * Discard incomplete output. Empty input has an empty representation. */
size_t p3_model_bytes(void);
int p3_model_encode(const uint8_t *in,size_t n,uint8_t *out,size_t cap,
                    size_t *written,void *work,size_t bytes,unsigned variant);
int p3_model_decode(const uint8_t *in,size_t len,uint8_t *out,size_t n,
                    void *work,size_t bytes,unsigned variant);
#endif
