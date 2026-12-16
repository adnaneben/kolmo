/* SPDX-License-Identifier: Apache-2.0 */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <pthread/qos.h>
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "vectors.h"
#include "klz.h"
#include "krans.h"

#if defined(NDEBUG)
#error "assertions required"
#endif

static void background(void) {
#ifdef __APPLE__
    assert(!pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0));
    assert(qos_class_self() == QOS_CLASS_BACKGROUND);
#endif
}

enum { MAX_Z = MAX_N + MAX_N / 8 + 1024 };
/* Private verification records. Kind 0 is KRANS and 1 is KLZH2. */
typedef struct {
    uint32_t kind, id, step, n, z, ok, fault, batch, attempt;
} Record;
_Static_assert(sizeof(Record) == 36, "nine little-endian uint32s");
