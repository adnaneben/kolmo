/* SPDX-License-Identifier: Apache-2.0 */
#include <stdint.h>
#include <stddef.h>
extern int kg_mode;
size_t kp_limit(const uint8_t *, size_t, uint8_t *, size_t, size_t);
size_t old_limit(const uint8_t *, size_t, uint8_t *, size_t, size_t);
size_t kg_tight(const uint8_t *, size_t, uint8_t *, size_t, size_t, unsigned);
size_t kg_route(const uint8_t *, size_t, uint8_t *, size_t, size_t);
void kg_note(size_t, int);
size_t kg_live(void);
size_t kg_calls(void);
