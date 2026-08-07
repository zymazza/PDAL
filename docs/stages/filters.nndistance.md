# `filters.nndistance`

Status: exact host replacement and shared-index CUDA implementation for both
distance modes in a bounded option envelope; automatic CUDA selection is not
yet performance-qualified.

The native envelope accepts `1 <= k < 64` and the case-insensitive modes
`kth` and `avg`. As in upstream PDAL, the query point occupies neighbor zero,
so the planner requests `k + 1` points and writes one binary64 `NNDistance`
value without changing point order or view identity. Device execution also
requires at least `k + 1` input points. `k=0`, `k >= 64`, too-small views,
`where`/`where_merge`, invalid option types or modes, unknown options, and
unproven layouts retain the unchanged upstream stage.

Compatibility mode preserves the upstream arithmetic sequence exactly.
`kth` applies one square root to the final squared distance. `avg` starts with
binary64 zero, adds `sqrt(distance[i])` serially for `i=1..k`, then performs
one division by `k`. The CUDA kernel uses explicit round-to-nearest binary64
square root, addition, and division instructions and is compiled without
floating-point contraction. Equal-distance ties are safe for this stage
because only distance values are observed; an incomplete bounded-grid search
is rejected before publication. The adaptive Morton BVH can prove completion
across sparse gaps while retaining the same candidate-distance arithmetic.

`NNDistance` is written directly into the PointView-owned resident device SoA
batch. Consecutive compatible neighborhood filters share the same XYZ upload
and planner-owned spatial index. An immediately following exact assign/ferry
program can consume `NNDistance` without uploading it again; only the
program's written columns return to the host. The current transactional stage
contract still publishes `NNDistance` to the host PointView once, and
kNN residency remains whole-view. The deterministic core/ghost executor added
for radius-bounded queries does not prove kNN completeness; adaptive kNN
tiling remains separate P2 work.

## Verification

Host units compare `kth` and `avg` against the literal upstream serial
operation order and cover empty input, null outputs, unsupported `k`, ties,
fixed rows, sparse incomplete grids, and exact Morton-BVH completion. The
4,099-point physical CUDA property runs both modes through both index backends
and compares every value and status byte with the host implementation.

A 13-case process matrix covers defaults, explicit modes and `k`,
case-insensitive parsing, duplicate/equal-distance inputs, insufficient and
empty views, both native-envelope boundaries, conditional fallback, invalid
mode, and string-valued `k`. A composed fixture runs
`normal -> nndistance(kth) -> ferry -> nndistance(avg)` and requires both
shared-index reuse and direct resident-column consumption; its complete LAS
artifact is byte-identical to upstream on the RTX 4090. That pipeline is clean
under memcheck, initcheck, racecheck, and synccheck, and its matrix/composition
are clean under ASan/UBSan with leak detection.

The complete current gates pass 243 executions plus one opt-in corpus skip in
244 Host Debug registrations, 344 plus the same skip in 345 physical CUDA
Release registrations, a green 244-test ASan/UBSan preset (243 executions plus
the skip), and all 142 published PDAL tests. This is correctness and residency evidence,
not a speed claim. Automatic selection remains disabled until a same-machine,
complete-process break-even matrix passes on real ALS, TLS, and mixed-density
corpora.
