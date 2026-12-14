/* SPDX-License-Identifier: Apache-2.0 */
#ifndef N59_COMPACT_H
#define N59_COMPACT_H
#include <stdint.h>
#include <stddef.h>
/* Overwrites the column. Requires disjoint 4n bytes of work. */
int n59_invert(uint8_t *column,size_t n,uint32_t primary,void *work,size_t bytes);
#endif
