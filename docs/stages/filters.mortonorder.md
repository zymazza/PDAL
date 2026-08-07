# filters.mortonorder

`filters.mortonorder` is implemented as an exact global permutation over PDAL
X/Y values. Ordinary mode reproduces the pinned upstream most-significant-bit
coordinate comparator. Reverse mode reproduces its `sqrt(point_count)` grid,
16-bit Morton interleave, full 32-bit reversal, and ascending multimap
traversal. Equal codes retain source insertion order.

## Exact compatibility status

The in-process replacement accepts the Boolean `reverse` option and returns a
new point view in exactly the same cases as upstream, including the different
empty-view behavior of ordinary and reverse modes. It preserves all point
dimensions, spatial reference, and attachments by applying the permutation to
the original view.

Degenerate bounds and nonfinite coordinates intentionally use a copied,
attributed version of the pinned upstream host algorithm. `where`,
`where_merge`, non-Boolean option encodings, unknown options, tagged or
branched graphs, and unproven reader-order boundaries remain on unchanged
PDAL. This keeps option parsing, failures, implementation-defined casts, and
tie behavior inside the oracle implementation when an exact radix key cannot
be proved.

## CUDA qualification status

Inside the exact device envelope, ordinary Morton order is represented by a
62-bit interleaved key whose X bit has the same priority as upstream's
comparator. Reverse order uses the exact 32-bit reversed code. CUDA generates
one key per point, then reuses the stable CUB key/index ordering primitive so
duplicate codes preserve input order.

The device envelope requires finite, nondegenerate bounds, finite logical
double X/Y values inside those bounds, and no more than `INT_MAX` points. It is
physically qualified for explicit use in both ordinary and reverse modes.
Automatic selection awaits a clean-tree repeated release benchmark and a
conservative threshold; smaller inputs retain host execution.
Host-selected execution now goes directly to the upstream-equivalent
comparator and does not allocate or populate the CUDA staging batch.

## Verification

Host properties compare key order directly with the upstream comparator and
pin the reverse 4-by-4 traversal. A 15-case complete-process matrix covers
ordinary/reverse order, duplicate coordinates, color records, sequential
Morton stages, following predicates, empty views, 198,975-point multi-batch
input, degenerate axes, fallbacks, and failures. The same matrix is clean under
ASan/UBSan with libasan preloaded into both processes.

The physical CUDA regression compares every key bit and the complete stable
permutation for 131,103 points in both modes. Both ordinary and reverse
complete-process differentials are byte-identical, and the shared Morton/
ordering property suite reports zero errors under memcheck, initcheck, and
synccheck and zero racecheck hazards. A read-only 21,970,934-point Snow Road Twin
LAS followed by `filters.head` produces the oracle's exact 5,865-byte output
(SHA-256
`61638be4f61d806608c4ac6df4da0e0715915d0347b1dcf68b57afe1bf898c6e`).

Dirty-tree end-to-end diagnostics show the ordinary-mode crossover rather
than assuming it: CUDA is 0.524x PDAL at 250,000 points and 1.052x at
1,000,000. At 4,000,000 points, five measured samples are 1.481x PDAL while
the exact PDG host path is 1.022x, making CUDA about 1.45x the fastest host
choice. One-shot trials at 21,970,934 ADKLR points, 5,114,283 snow-road-twin
points, and 36,772,046 VEIL LAZ points are exact at 1.936x, 1.578x, and
2.032x. Reverse mode at 4,000,000 points is exact at 1.682x PDAL versus 0.997x
for PDG host. These retained reports are positive diagnostics, not an accepted
release selector while the tree is dirty.
