/* SPDX-License-Identifier: Apache-2.0 */
#ifndef KOLMO_KSA_REFINE_H
#define KOLMO_KSA_REFINE_H
#include <stdint.h>
#include <stddef.h>

/* Disjoint n-byte input, n-word output and 8-byte aligned malloc workspace.
 * Empty inputs permit NULL pointers. The scratch size excludes output and
 * fixed stack. SIZE_MAX denotes unsupported lengths. Zero means success. */
size_t ksa_refine_bytes(uint32_t n);
int ksa_refine(const uint8_t *src, uint32_t n, uint32_t *sa,
               void *work, size_t bytes);
#endif
