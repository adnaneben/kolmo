/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_P4B_TRANSFORM_H
#define KOLMO_P4B_TRANSFORM_H
#include <stdint.h>
enum { B4_MAX=128<<20 };
int b4_sa(const uint8_t *, int32_t *, int, int);
int b4_forward(const uint8_t *, uint8_t *, int32_t *, int, int, int32_t *, int);
int b4_inverse(const uint8_t *, uint8_t *, int32_t *, int, int, const int32_t *, int);
#endif
