/* SPDX-License-Identifier: Apache-2.0 */
#ifndef NATIVE_P3_FILTERS_H
#define NATIVE_P3_FILTERS_H
#include "pipeline.h"
/* Internal entry points. Inputs checked by pipeline. */
size_t p3_hash_bytes(size_t n);
size_t p3_copies(const uint8_t *x,size_t n,uint8_t *res,void *table);
int p3_expand(const uint8_t *res,size_t m,uint8_t *x,size_t n);
unsigned p3_period(const uint8_t *x,size_t n);
size_t p3_lanes(const uint8_t *x,size_t n,uint8_t *res,unsigned period);
int p3_weave(const uint8_t *res,size_t m,uint8_t *x,size_t n);
#endif
