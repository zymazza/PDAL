# filters.sort

`filters.sort` is implemented as an exact global permutation over typed PDAL
dimension values. Host execution uses the same pass order and
`std::sort`/`std::stable_sort` choice as the pinned PDAL implementation. This
matters for duplicate values, NaNs, signed zero, and multi-dimension requests:
PDAL sorts the first listed dimension normally and then stable-sorts each
later dimension, so the final listed dimension is the primary key.

## Exact compatibility status

The replacement accepts `dimension` or `dimensions`, `ASC`/`DESC`, and
`NORMAL`/`STABLE`, including string arrays for multiple dimensions. It gathers
keys in their physical PDAL types rather than converting 64-bit integers to
double, preserves the point view and its spatial reference/attachments, and
applies the resulting permutation without copying point records.

`where`/`where_merge`, missing or invalid dimensions/options, tagged or
branched graphs, and unproven reader-order boundaries execute through unchanged
PDAL. Empty views remain empty. The host path intentionally retains the
oracle's behavior for floating NaNs rather than imposing a total order that
PDAL does not use.

## CUDA qualification status

The CUDA implementation performs stable CUB key/index radix passes and keeps
the full permutation on device until completion. A single `STABLE` key is
exact with duplicate values, including the documented stable treatment of
positive and negative zero. `NORMAL` and multi-key requests are published from
CUDA only when the final key is tie-free; otherwise the candidate discards the
device permutation and runs the exact host algorithm before changing the
view. NaN keys also use host execution. This conservative envelope avoids
pretending CUB's deterministic tie order is the same as PDAL's implementation-
defined normal-sort tie order.

The exact device envelope is physically qualified, but automatic standalone
CUDA selection remains disabled because it does not beat the optimized host
path by a safe margin. Device ordering remains available to resident plans
that can retain the permutation and avoid the host publication boundary.

## Verification

Host units pin stable ties in both directions, PDAL's multi-pass priority,
encoded coordinate keys, and CUDA eligibility. The physical CUDA tests compare complete
131,103-point stable, unique-normal, and multi-key permutations and verify that
normal ties are rejected before publication. A 20-case complete-process matrix
covers defaults, aliases, directions, both algorithms, duplicate/integer/NaN
keys, multi-pass and repeated dimensions, custom intermediates, point-filter
chains, empty and 198,975-point inputs, fallbacks, and failures.
The full process matrix is clean under ASan/UBSan with libasan preloaded into
both processes. A stable Classification sort over a read-only 21,970,934-point
local LAS followed by `filters.head` produces the oracle's exact 5,865-byte
output (SHA-256
`f0961728c852e64d6d9e1106525913aa2361ea3348ca87f897d3a92f1f020885`).

On the RTX 4090, the direct ordering suite is clean under memcheck, initcheck,
racecheck, and synccheck, and the forced stable-sort process differential is
byte-identical. Dirty-tree end-to-end diagnostics reject CUDA below the large
range (0.477x pinned PDAL at 250,000 points and 0.921x at 1,000,000). At
4,000,000 points ten samples measure 1.375x PDAL for CUDA but 1.593x for the
exact host path. At 21,970,934 points five samples measure 1.808x PDAL for
CUDA and 1.796x for host, only about a 0.7% device edge. That is not enough to
justify standalone automatic GPU selection.
