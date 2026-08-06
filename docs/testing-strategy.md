# Compatibility and performance testing strategy

## Acceptance contract

The primary oracle is upstream PDAL at the commit recorded in
`cmake/pdg-oracle.cmake`. Given identical inputs, pipeline/options,
environment, and dependency versions, default `pdg` behavior must match:

- output file bytes;
- output ordering and dimension representation;
- metadata and JSON bytes;
- stdout and stderr bytes;
- exit status and failure boundary.

This is stricter than semantic point equality. If exact acceleration is not
available, compatibility mode runs the pinned host implementation. An explicit
`--fast` lane may trade exact bytes for the tolerances in `spec.md`, but its
outputs and benchmark results are labeled separately.

## Reproducible oracle

Every oracle capture records:

- PDAL commit and `pdal --version` output;
- complete build options and dependency versions;
- compiler, libc, CPU, CUDA toolkit, driver, and GPU identifiers;
- locale, timezone, environment allowlist, working directory, and umask;
- input SHA-256, byte size, and provenance/license class;
- pipeline bytes, argv, stdin bytes, and random seed;
- stdout/stderr, exit status, wall time, and output SHA-256.

Runs use `LC_ALL=C`, `TZ=UTC`, a fixed working directory shape, a frozen
`CLOCK_REALTIME`, fixed seeds, and controlled thread counts unless the test
intentionally varies one. Monotonic clocks remain live for timing. No test
normalizes timestamps, VLRs, metadata, NaNs, or point order: unexplained bytes
are part of the compatibility contract.

## Differential harness

For each case the harness creates isolated oracle and candidate directories,
runs the pinned `pdal` and `pdg` commands, and compares all observable
artifacts. On failure it reports:

1. the first differing output, byte offset, and a bounded hex context;
2. the producing pipeline stage, where stage-bisection can determine it;
3. for LAS/LAZ/COPC, the decoded header field, VLR/EVLR record, chunk, point
   index, dimension, raw bytes, scale/offset, and decoded values;
4. the smallest named fixture and pipeline that reproduce the difference;
5. the environment manifest and exact rerun command.

Golden manifests store hashes and small redistributable outputs. Large or
restricted golden artifacts remain in local object storage and are addressed
by content hash. A golden may be regenerated only when the pinned oracle is
intentionally updated.

## Corpus design

### Public committed fixtures

Keep tiny, redistributable cases that cover:

- LAS versions 1.0–1.4 and point formats 0–10;
- zero/one/max record counts and boundary integer coordinates;
- negative/global offsets, unusual scales, and extreme valid bounds;
- every standard field, Extra Bytes types, CRS VLRs, EVLRs, waveform data,
  multiple returns, scan flags, synthetic/key/withheld/overlap bits;
- NaNs, infinities, signed zero, subnormals, ties, duplicate XYZ, and stable
  sort boundaries where the format permits them;
- valid LAZ chunk sizes, COPC hierarchy shapes, and spatial query boundaries;
- deliberately truncated, inconsistent, oversized, and previously failing
  files.

Synthetic fixtures are generated from declarative recipes so the intended raw
bytes and edge condition are reviewable.

### Local large corpus

Discover read-only candidates beneath `/home/zy/dev` and
`/home/zy/Downloads`, especially ADKLR, VEIL, snow-road-twin, LAS/LAZ/COPC,
PLY/PCD, raster, and vector datasets. A generated, Git-ignored manifest records
only path, size, hash, detected format, key metadata, and provenance class.

Stratify rather than merely sample at random: retain at least one fixture per
format/version/point-format/CRS/scale/size/order/density/compression feature,
plus the largest and smallest members. Restricted or uncertain data is never
copied, published, or uploaded.

Regenerate the ignored local manifest without modifying the source corpus:

```sh
python3 scripts/pdg/discover_corpus.py \
  /home/zy/dev/adklr /home/zy/dev/veil \
  /home/zy/dev/snow-road-twin /home/zy/Downloads \
  --output build/local-corpus.json --hash-max-bytes 67108864
```

The manifest probes only the public header for LAS/LAZ/COPC files and records
malformed-header status and strata by version, point format, record width, and
compression. It never records file contents. Exercise a selected uncompressed
LAS through the native SoA transpose/repack test with:

```sh
PDG_LOCAL_LAS_FILE='/absolute/path/from/the/manifest.las' \
  build/pdg-host-debug/bin/pdg_unit_tests \
  --gtest_filter=LocalLasCorpus.OptionalUncompressedFileRoundTripsExactly
```

Use `scripts/pdg/differential.py` for LAS, LAZ, and malformed representatives;
reports remain below the selected build directory and contain hashes and
bounded first-difference context, not input payloads.

The committed generated matrix creates deterministic raw LAS cases at test
time rather than blessing writer-produced fixtures. It covers every currently
native source format, coordinate rounding, flags, all modern scan-angle input
values, quiet-NaN payloads, zero points, enough points to cross the host worker
boundary, unregistered trailing bytes, and a malformed format-6 header that
must select fallback. Each supported format also runs an ordered assign
program with a custom intermediate, arithmetic, conditions, failed casts,
format-specific GPS/color/scan-angle fields, and return-summary changes:

```sh
cmake --build build/pdg-host-release \
  --target pdg_differential_prerequisites
ctest --test-dir build/pdg-host-release \
  -R pdg_native_translate_generated_matrix --output-on-failure
```

`PDG_REQUIRE_NATIVE=1` is an internal test guard: a case fails with status 125
instead of silently succeeding through fallback. It is used only by cases
inside the proven native envelope.

## Test families

### 0. Published upstream PDAL suite

PDAL's published testing procedure builds its configuration-dependent unit,
application, and plugin tests and runs `ctest` from the build directory. Keep
that suite distinct from PDG unit and differential tests: it proves the fork
has not regressed upstream behavior, while the stricter PDG harness proves
candidate/oracle byte identity. The maintained equivalent is:

```sh
cmake --preset pdal-upstream-tests
cmake --build --preset pdal-upstream-tests
ctest --preset pdal-upstream-tests
```

The test preset is intentionally sequential. Several upstream tests share
files below `test/temp` and are not safe under an unrestricted `ctest -j` run.
Remote STAC, EPT, and COPC cases also require access to their published HTTP
and S3 fixtures. On 2026-08-06 the dependency set in this preset registered
142 tests, all of which passed in one sequential run. See the
[upstream testing guide](https://pdal.io/en/2.9.0/project/testing.html).

### 0.1 Full-tool and execution-boundary conformance

Treat the tool as more than its current native-stage count. Every release gate
must validate all three execution outcomes independently:

1. an exact whole-pipeline specialized path;
2. an exact in-process graph containing both unchanged PDAL stages and one or
   more accelerated regions;
3. an exact untouched-PDAL command fallback.

Snapshot `pdg --drivers` and compare its configured filter/reader/writer names
to the sibling `pdal --drivers` output. For each application verb, retain a
success case, an option/usage failure, and an I/O failure. Hybrid tests place a
point program before, between, and after non-native stages, and require the
same output bytes, streams, exit status, and failure boundary as the original
graph. A region is not considered covered merely because a fully specialized
LAS pipeline passed.

Only genuinely linear, single-reader graphs are currently eligible for an
in-process rewrite. Tagged stages, explicit `inputs`, multiple readers, and
multiple writers retain the original graph wholesale. This is an exactness
boundary, not merely a parser limitation: standard-mode branches may share a
`PointView`, so grouping mutations into a replacement stage could change what
a sibling branch observes. Unit coverage must keep the linearity classifier
closed until branch ownership and aliasing receive explicit differentials.

The current reader matrix runs the same ordered
assign/expression/range/crop/ferry region through LAS/LAZ, BPF, PLY, PCD, and
text streaming readers. Standard mode adds sorted COPC. Generated pipeline
files use mode-specific directories so sorted and streaming matrices remain
race-free under parallel CTest. Unsupported input ordering or writer
execution-mode changes must select untouched PDAL rather than silently changing
point order.

### 1. Exact unit and serialization tests

Test registry mappings, option defaults, parser errors, numeric conversions,
header layouts, record packing, metadata emission, and CLI diagnostics against
literal expected bytes. Check endian, alignment, overflow, and aliasing cases.

### 2. Stage differential matrices

Generate valid option combinations for every stage, including defaults,
explicit defaults, boundary values, `where`, `where_merge`, custom dimensions,
empty views, multi-view pipelines, and error paths. Compare the full command
artifacts. Bisect multi-stage pipelines to identify the first divergence.

Include valid failures in the matrix. Preparation success alone is
insufficient: some PDAL conversions fail only when a particular point value is
written. The type-widening `ScanAngleRank=>Intensity` ferry regression, for
example, requires the hybrid candidate to preserve PDAL's runtime conversion
failure and empty output artifact. Test both sides of every eligibility edge so
conservative fallback cannot become accidental semantic expansion.

### 3. Metamorphic tests

These catch shared bugs even when both engines agree. Examples:

- identity transform/reprojection is byte-preserving where upstream is;
- split then merge respects the oracle's exact ordering;
- crop nesting and repeated idempotent filters have expected subset behavior;
- translated local coordinates preserve neighbor relations;
- tile-size/VRAM-budget changes do not change strict output;
- LAS decode/encode and SoA reorder/inverse-reorder preserve raw records;
- normals are unit length and voxel filters obey occupancy bounds.

### 4. Determinism and schedule perturbation

Run strict cases repeatedly while varying CUDA stream interleaving, upload
chunking, tile size, allocator reuse, host thread count, and warm/cold state.
Every strict artifact must retain the same hash. Randomized stages use a pinned
counter-based seed and are compared to the oracle's exact sequence.

### 5. Numeric boundary cases

Independently compare GPU math to integer or high-precision reference code at
condition-number extremes, eigenvalue multiplicities, nearly collinear/planar
neighborhoods, cancellation-heavy reductions, UTM-scale offsets, tile edges,
and radius/kNN tie distances. Exact mode also checks evaluation and reduction
order against the oracle.

### 6. Deterministic reader boundaries and I/O failure handling

Use declarative, structure-aware generators for every native reader. Enumerate
field boundaries and replay valid and previously failing corpus members with
pinned recipes and hashes. Require bounded memory, bounded work, no hangs, and
oracle-consistent acceptance/rejection. Simulate short reads, I/O errors,
allocation failures, invalid chunk tables, invalid hierarchies, and
cancellation at each async boundary. Every failure becomes a small named unit
or differential regression case.

### 7. Memory and concurrency correctness

- ASan/UBSan and leak checks for host code.
- compute-sanitizer memcheck, racecheck, initcheck, and synccheck for CUDA.
- stress stream/event lifetime, pool reuse, zero-sized allocations, OOM plan
  fallback, graph cancellation, and exceptions crossing API boundaries.
- assert halo points are queryable but never emitted and that index rebuild
  counts match planner expectations.

For an exact differential run with an ASan candidate, pass the compiler's
`libasan.so` path through `--candidate-preload`. This keeps the sanitizer
runtime first while the frozen-time shim follows it. The Linux shim uses
direct clock syscalls for non-realtime clocks so sanitizer initialization
cannot recurse through `dlsym`.

CUDA builds add a complete-output comparison against the exact host writer and
a generated matrix for formats 0–3 and 6–8. The matrix crosses staging chunk
boundaries, includes unregistered trailing record bytes and every int16 modern
scan-angle encoding, and compares the entire output vector. On machines
without a driver these device cases are explicitly skipped, while argument,
pinned-allocation, and zero-point/header behavior still run. The self-hosted
GPU lane additionally runs memcheck, initcheck, racecheck, and synccheck; a
compile-only result is never described as runtime validation.
The self-hosted CLI differential sets `PDG_REQUIRE_CUDA_TRANSLATE=1`, which
returns status 124 unless the exact CUDA path actually produced the candidate
artifact; this prevents an automatic host fallback from creating a false
positive GPU result.

The first P1 point-program lane checks the pinned PDAL `numericCast` contract
across all 100 source/destination physical type pairs, ordered dependencies,
empty sources, coordinate encoding, conversion-failure preservation, and exact
serial/parallel bytes. Whole-file process differentials cover LAS formats 0–3
and 6–8 with chained standard-field mappings, coordinate destinations, modern
scan angles, flags, colors, bounds, and return histograms. Named fallback cases
cover custom dimensions and upstream layout-type widening. Legacy scan-angle
sources and noncanonical original XYZ sources are rejected by native selection
because filters observe their pre-writer logical values.

Assign coverage adds the pinned expression grammar, all math/logical
functions, new-dimension zero initialization, ordered conditional writes,
malformed expressions, identical 1-vs-7-worker output, a five-stage
assign/ferry/assign process differential, and a full host-math process
differential. Expression/range coverage adds inclusive/exclusive bounds,
negated groups, NaNs, stable survivor order, all-pass, reject-all, selective,
empty-output, and post-filter header/bounds/return summaries. Crop coverage
adds inclusive 2D/3D boxes, `outside`, NaN coordinates, empty standard-mode
input, same-SRS input, direct and in-process execution, and conservative
fallback for multiple bounds, reprojection, malformed bounds, and geometry
variants. CUDA tests cover all destination types, ordered chains crossing
kernel launches, exact special values, raw unaligned packed fields, stable
compaction across every physical type, and generic/encoded coordinates. A
compact 1,025-point selective case forces four launches so both
stream/allocation lanes drain and are reused; it checks survivor order and
packed field values. On the RTX 4090 all device tests pass in Debug and
Release, and memcheck, initcheck, racecheck, and synccheck report zero errors
or hazards.

### 8. Performance and roofline tests

Benchmark exact and fast modes independently on the same machine and input.
Capture end-to-end time, stage time, overlap, bytes transferred, allocations,
index rebuilds, peak VRAM/RAM, throughput, and output hash. GPU kernel records
include ncu DRAM/SM throughput, occupancy, registers, spills, and roofline
percentage. I/O trials distinguish hot cache, cold cache, and storage limits.

Use robust statistics: warmup, at least 10 samples for short operations,
median plus p5/p95, CPU affinity, fixed clocks where available, and a noisy-run
rejection rule chosen before measurement. Per-PR smoke rejects regressions over
5%; nightly data retains raw samples for trend analysis.

For the default LAS translation slice,
`scripts/pdg/benchmark_translate.py` enforces exact process streams, status,
output size, and output SHA-256 on every warmup and measured invocation. It
alternates oracle/candidate order and records raw samples, executable hashes,
the Git working-tree snapshot hash, CMake flags, input/pipeline hashes, cache
state, CPU/GPU/toolkit/storage data, median, p5/p95, and throughput. A report is
not written if any exactness check fails.

Passing `--pipeline path.json` to the same runner benchmarks a pipeline instead
of `translate`. The runner replaces only the first reader and final writer
filenames for each isolated invocation, hashes the normalized pipeline, and
retains the same exactness precondition and alternating measurement order.

The native CLI maps read-only input and writes directly into a caller-owned,
mapped output that remains unpublished until translation succeeds. Unit tests
initialize that output with nonzero bytes, require exact equality with the
vector-returning API, reject an incorrectly sized output span, and compare
automatic, one-worker, and many-worker results. The generated format-7 case
uses 131,073 points and an arithmetic scan-angle sequence spanning every
16-bit encoding. A 21,970,934-point local format-7 case is also compared in
both Release and host-sanitizer builds before performance results are recorded.

## Pipeline coverage generation

Maintain a stage/option interaction model rather than attempting an exhaustive
Cartesian product. Pairwise combinations cover ordinary interactions; targeted
three-way cases cover `where`/tiling/custom-dimension and
ordering/randomness/writer combinations. Real pipelines include DTM, feature,
denoise, downsample, COPC query, reprojection, and cross-cloud metrics.

Coverage is tracked across stages, options, point formats, dimension types,
execution modes, residency transitions, tile/halo paths, fallbacks, readers,
writers, and error categories. A stage is not complete if only its happy-path
kernel ran.

## CI cadence

- Every change: formatting, static checks, the published upstream PDAL suite,
  host unit tests, tiny differential smoke, and CUDA compilation.
- GPU pull request lane: exact stage replay, deterministic repeats, narrow
  performance smoke, memcheck, and racecheck for changed kernels.
- Nightly: stratified local corpus, all reference pipelines, full performance
  regression, multiple tile budgets, and PDAL baseline replay.
- Weekly: exhaustive generated boundary matrices, out-of-core stress, I/O
  failure simulation, cold-cache I/O, and supported compiler/toolkit matrix.

CI publishes machine-readable manifests and failure bundles but never raw
restricted input data.
