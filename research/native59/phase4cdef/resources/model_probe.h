/* SPDX-License-Identifier: Apache-2.0
 * Instrument only M4's scratch allocation to force peak overlap. */
#include "probe.h"
void *rx_calloc(size_t count,size_t size);
#undef calloc
#define calloc rx_calloc
