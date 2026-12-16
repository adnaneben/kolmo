# F · review of the integrated private calls

Source review for the [private build](../private.py), [gate](../integrate.h)
and [service](../service.c). This review is separate from the KLZH2
experiment. The KLZH2 tickets and heap instrumentation are **absent**
from these services. No measurements of integrated heap or footprint
are implied. Recheck the formulas if the selected sources or flags change.

## Heap requested by one private body

Let n be the actual byte length at the primitive, at most 2,097,152.
Let c be the capacity passed to the primitive **after** the private
one-byte arm. Exclude the caller's input, destination, stack and allocator
overhead. These bounds use the local little-endian LP64 layout with
four-byte unsigned and eight-byte pointers and size_t.

| Body | Encode requests | Decode requests | Largest encode at 2 MiB | Largest decode at 2 MiB |
|---|---:|---:|---:|---:|
| [B, HB1](../../phase4h/b/sort.c) | 13n + 133,848 | 5n + 133,788 | 27,396,824 | 10,619,548 |
| [E, E1](../b/b.c) | n + 4,587,548 | n | 6,684,700 | 2,097,152 |
| [C, IC](../c/c.c) | at most min(c, n−1) | n | 2,097,151 | 2,097,152 |

- HB1 has exactly one chunk at these positive lengths. In
  [the model](../../phase4h/b/runs.h), Range takes 56 bytes. Model uses
  133,120 bytes for levels, 512 for byte lists, 36 for scalar fields,
  four for alignment and 112 for two ranges. Its total is 133,784.
  Encode also takes 12(n+1) for order work and n+52 for a temporary
  stream, including space for all 16 sample slots. Decode takes 4(n+1)
  for inverse work plus n for staging. These are the default sources
  without trial instrumentation.
- E1 is compiled with depth one, including the additional 393,216 bytes
  for pair heads and links. The full Work and n-byte staging requests
  precede checking the individual epoch costs. An expensive decline can
  consume the whole allocation. E2 would add 131,072 bytes.
- IC finds the best size before allocating its exact body. Even an
  n−1 byte body can be materialized and then discarded when the wrapper
  accounts for the arm indicator. The decoder's zeroed staging costs n.

Thus 13n + 8 MiB covers the above private encoder allocations when n
is the actual primitive input. Likewise 5s + 8 MiB covers these decoder
allocations when s bounds the actual output length. At transformed
calls, establish the relationship between the outer length, slack,
the inner call length and any simultaneous buffers separately. The
2 MiB limit is checked on the private call itself. The formulas alone
do not establish a cap across every planner or service path.

## Additional charges and isolation checks

For the explicit single-block route, the caller in [lab.py](../lab.py)
offers 2n+4,096 destination bytes. The 52-byte wrapper and one-byte tag
are inside that capacity. Add the original n bytes. At 2 MiB the sum
for these two buffers and HB1 encode alone is 33,692,376 bytes. The
manual route in i4_system requires the configured 1 GiB cap, writes a
fixed 64 MiB request through kmem_code and bypasses ordinary block
admission. Read the actual rounded field through the decoder API.
A fixed declaration provides no proof of a minimal or sufficient
whole-job cap. Keep the incumbent comparison build separate.

- Include the gate's 2,048-entry uint32 table (8,192 bytes of automatic
  storage), codec stack frames, worker stack reservations and runtime
  costs. The event log has 1,024 six-field records (49,152 bytes) plus
  its counter in the service source. Account for active instrumentation
  and copies. Respect serialized service entry and reject incomplete
  logs. Event count alone cannot prove worker concurrency.
- Charge current winners, unsuccessful trials, transform and inverse
  buffers, offset tables, checksums, helper allocations, retained caches
  and all simultaneously active calls. A maximum over alternatives is
  sufficient only for scratch known to be disjoint in lifetime. Check
  allocation failure, cancellation, partial starts and release at join.
- For independence, inspect actual build inputs and symbols as well as
  executed routes, nested calls, aliases and unsupported paths. Keep
  optional static retry off. Separate the private magic and codec ID from
  production, verify stock rejection of private frames and keep historical
  reads on their supported path. Disabled rebuilds provide no evidence
  about complete nested restoration.
- Verify exact-cap and one-byte-short public file, buffer and stream
  paths, same-cap reads across supported thread counts, byte identity,
  cleanup and physical peaks under controlled pressure before making a
  whole-service claim. No proposed change to shipping budgets or #150.
