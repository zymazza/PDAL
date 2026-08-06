# Decisions

This log is append-only. New entries may supersede older ones but must not edit
their historical text.

## D0001 — Upstream-backed implementation branch

- Date: 2026-08-05
- Status: accepted
- Context: The project specification calls for a ground-up CUDA-native engine,
  while the requested starting point is a fork of PDAL.
- Decision: Seed `gpu-main` from `PDAL/PDAL` master and keep the official
  repository as `upstream`. Build `pdg` alongside the pinned upstream code so
  it remains available as the conformance oracle and CPU fallback. New public
  APIs live under the `pdg` namespace and spec-defined directories; they do not
  masquerade as an endorsed upstream PDAL release.
- Consequences: The initial tree is larger than a clean-room repository, but
  exact differential testing, fallback coverage, attribution, and upstream
  synchronization are substantially safer. Public naming remains a release
  gate.

## D0002 — Byte-for-byte compatibility is the default contract

- Date: 2026-08-05
- Status: accepted; supersedes conflicting compatibility language in spec v0.1
- Context: Spec v0.1 permits reordered output, floating atomic
  nondeterminism, and tiered numeric/statistical agreement. The project owner
  subsequently required the final product to be bit-for-bit identical to
  current PDAL outputs.
- Decision: Pin a specific upstream PDAL commit and execution environment as
  the oracle. Default mode must reproduce all observable bytes and failures.
  When an exact CUDA path does not yet exist, use the pinned host fallback.
  Potentially faster reordering, approximate math, or nondeterministic atomics
  are allowed only in an explicit `--fast` mode with separately labeled tests
  and benchmarks.
- Consequences: Some GPU algorithms will need fixed operation order, integer
  accumulation, deterministic tie-breaking, or host execution and may miss the
  original speed targets. Optimization now means maximum throughput under the
  exactness constraint. The oracle is deliberately pinned because the phrase
  "current PDAL" is otherwise non-reproducible as upstream changes.

## D0003 — PDG-only CLI commands use an explicit namespace boundary

- Date: 2026-08-05
- Status: accepted
- Context: The product needs diagnostics and benchmarking commands that have
  no upstream PDAL equivalent, while standard PDAL invocations—including no
  arguments and `--version`—are part of the exact compatibility surface.
- Decision: Standard PDAL commands and flags retain oracle behavior. Product
  extensions are explicit command names, currently `pdg version` and
  `pdg doctor`, with future `pdg bench` and `--fast` behavior documented before
  activation. They are not presented as byte-compatible PDAL invocations.
- Consequences: Scripts can use normal PDAL syntax and receive exact fallback
  behavior during incremental delivery. Product diagnostics remain available
  without silently shadowing a standard flag.

## D0004 — Native execution is gated by a proven compatibility envelope

- Date: 2026-08-05
- Status: accepted
- Context: Upstream LAS behavior includes not only record conversion but also
  warnings for malformed-yet-readable headers, VLR/EVLR handling, SRS rules,
  overwrite semantics, and option-dependent defaults. Accelerating a broader
  input set before reproducing those observables would violate D0002.
- Decision: The first native path handles only the default three-argument
  `translate` form, absent output, uncompressed `.las` input, no VLRs or
  EVLRs, valid format/version combinations, formats 0–3 and 6–8, and the
  required WKT flag for formats 6–8. Everything else executes the pinned PDAL
  oracle. Expansion requires a differential test that proves output,
  diagnostics, and status for the new boundary.
- Consequences: The accelerated surface starts deliberately narrow but is
  safe by construction. Generated malformed cases guard fallback selection,
  while valid generated and real-corpus cases guard the native path. The
  envelope can grow monotonically without weakening default compatibility.

## D0005 — CUDA LAS translation remains experimental until the GPU gate runs

- Date: 2026-08-05
- Status: accepted
- Context: This workstation compiles CUDA 13.3 code but its NVIDIA driver does
  not expose a device. Enabling an unmeasured GPU path by default could make
  the already-fast exact host path slower or ship a device-only correctness
  defect.
- Decision: Compile a complete CUDA record converter for canonical 0.01-scale,
  zero-offset inputs in the D0004 formats. It uses bounded pinned staging,
  stream-ordered device allocations, integer min/max and return-count
  reductions, and full format-7 record emission. The public CUDA API and
  device test matrix are available now; CLI selection requires the internal
  `PDG_EXPERIMENTAL_CUDA_TRANSLATE` environment gate. Automatic selection is
  prohibited until the RTX 4090 lane passes exact differential tests,
  memcheck/racecheck/initcheck/synccheck, and same-machine performance trials.
- Consequences: CUDA development and CI compilation continue without risking
  default behavior. A missing driver or runtime error under the experimental
  CLI gate falls back to the exact native host path. The first implementation
  is deliberately bounded and single-stream; overlap and automatic thresholds
  follow profile evidence rather than assumption.

## D0006 — Reader robustness uses deterministic generated matrices

- Date: 2026-08-06
- Status: accepted
- Context: Reader robustness still needs adversarial boundary coverage, but
  mutation-based campaigns create avoidable workflow and review friction for
  this geospatial performance project.
- Decision: Use declarative structure-aware generators, exhaustive field
  boundary matrices, sanitizers, read-only corpus replay, and named regression
  recipes. Each case has bounded input size and work, a fixed seed or explicit
  byte recipe, and oracle-consistent acceptance/rejection criteria.
- Consequences: Failures remain exactly reproducible and reviewable without a
  mutation engine. Weekly stress expands enumerated combinations and fault
  injection; parser changes cannot land without preserving every prior named
  regression.

## D0007 — Exact host translation maps files and specializes canonical records

- Date: 2026-08-06
- Status: accepted
- Context: The first exact host writer allocated complete input and output
  vectors and decoded every field even when a LAS 1.4 format-7/8 record already
  matched the default 36-byte output layout. Those copies and conversions were
  the measured bottleneck on the 21.97-million-point reference case.
- Decision: Map regular LAS input read-only and translate directly into a
  final-sized adjacent output mapping. Publish the output only after successful
  completion, preserving the oracle's no-overwrite behavior. For format 7 or 8
  with 0.01 XYZ scales and zero offsets, copy the first 36 record bytes exactly
  while reducing raw integer bounds and return counts. Keep the general field
  conversion for all other supported inputs. Embed the pinned oracle commit in
  observable PDAL writer metadata for `WITH_PDG` builds. Same-machine trials of
  2, 4, 5, 6, 8, 12, and 24 workers select five as the canonical-copy default;
  `PDG_NATIVE_WORKERS` remains an internal measurement override.
- Consequences: The native path avoids whole-file input/output vectors and
  reaches the specification's host-throughput target in exploratory testing.
  Automatic, single-worker, and many-worker output hashes are identical, and
  both Release and ASan/UBSan match the pinned PDAL bytes on the 790,953,999-byte
  case. Other machines may retune the internal worker override until a portable
  topology-aware policy is implemented.

## D0008 — The first P1 ferry path uses a conservative logical-value envelope

- Date: 2026-08-06
- Status: accepted
- Context: `filters.ferry` looks like a byte copy, but upstream preparation
  resolves the source and destination layout types to a common type. This can
  widen even an existing standard destination. Filters also observe reader
  logical values before the LAS writer quantizes coordinates and scan angles;
  applying ferry after producing canonical format-7 records is exact only when
  those source values survive canonicalization.
- Decision: Compile pipeline JSON into a typed DAG with ordered ferry programs,
  reverse dimension liveness, residency transitions, transfer counts, and
  byte estimates. The first native CLI pipeline envelope is exactly one
  default `readers.las -> filters.ferry -> writers.las` chain within D0004.
  It accepts only standard dimensions already present in the reader layout,
  mappings that leave upstream's resolved destination type unchanged, modern
  scan-angle sources, and original XYZ sources whose scale is 0.01 and offset
  is zero. Scan-angle destinations, custom dimensions, widening mappings,
  legacy scan-angle sources, rewritten-coordinate sources, and other pipeline
  shapes use the pinned PDAL fallback. Coordinate destinations remain native;
  bounds and logical return histograms are recomputed when affected.
- Consequences: Every accepted mapping can execute over the proven canonical
  writer without changing what the filter observed. The envelope is narrower
  than the ferry kernel's numeric capability, but unsupported cases remain
  exactly correct through fallback. Host execution covers every numeric
  physical type and preserves mapping order. The CUDA ordered program compiles
  for the production architecture matrix and has device equivalence tests, but
  automatic device selection waits for the physical-GPU sanitizer and
  performance gate.

## D0009 — Ordered point stages share one exact expression program

- Date: 2026-08-06
- Status: accepted; extends D0008 and records the physical-GPU correctness
  outcome required by D0005
- Context: Upstream `filters.assign` evaluates statements in declaration order
  through double-valued expressions, preserves an existing destination when a
  numeric cast fails, and exposes parser, NaN, coordinate, and layout details
  that a conventional optimizing expression compiler could change. Adjacent
  assign and ferry stages would also decode and pack the same point repeatedly
  if implemented as independent loops. CUDA transcendental functions and even
  unconstrained NaN arithmetic are not automatically byte-identical to the
  host implementation.
- Decision: Compile assign expressions to a typed postfix program and lower
  ordered ferry mappings into that same representation. The host VM implements
  the complete pinned grammar and math-function set. A bounded CUDA VM accepts
  only the arithmetic, comparison, logical, and classification operations
  proven bit-identical on the reference GPU; coordinates, transcendental
  functions, excessive stack/program sizes, and unproven operations select the
  exact host VM. CUDA double operations use explicit round-to-nearest
  intrinsics, division-by-zero emits the pinned quiet-NaN bits, and unary
  negation toggles the IEEE-754 sign bit explicitly. Linear native LAS
  pipelines lower every adjacent assign/ferry stage into one program and make
  one logical-value batch pass after canonical translation. Inputs whose
  original coordinate or scan-angle semantics cannot survive canonicalization
  still use pinned PDAL.
- Consequences: Ordered dependencies and custom intermediate dimensions fuse
  without changing observable output, while unsupported syntax and pipeline
  shapes retain exact fallback. The native CLI point-program slice currently
  uses the mapped host batch path; the CUDA VM is available for device-resident
  batches and planner selection without forcing a transfer that has not yet
  won a profile gate. On the GeForce RTX 4090 (SM 8.9), Debug and Release CUDA
  suites match host bytes, including signed zero, subnormals, extrema,
  infinities, quiet/signaling NaNs and payloads. Compute Sanitizer memcheck,
  initcheck, racecheck, and synccheck report zero errors or hazards. D0005's
  device-correctness prerequisite is satisfied, but automatic CUDA LAS
  translation remains experimental until same-machine performance trials show
  a win over the mapped host path.

## D0010 — Fuse exact point programs on device and select CUDA conservatively

- Date: 2026-08-06
- Status: accepted; extends D0005 and D0009
- Context: Standalone record translation and a one-instruction ferry do too
  little work to repay CUDA startup, pinned-memory, PCIe, and output costs on
  the reference machine. The five-stage assign/ferry program crosses over near
  12 million points, while the existing host path still wins small inputs and
  simple programs. Returning canonical records to host between translation,
  expression evaluation, and packing would also erase most device benefit.
- Decision: Fuse default LAS translation, canonical AoS-to-touched-SoA
  transpose, the exact ordered assign/ferry VM, logical ReturnNumber recount,
  and canonical repack into one chunk pipeline. Custom intermediates remain in
  device SoA storage. Multi-chunk point programs alternate two independent
  pinned/device allocation pools and streams; a single-chunk job allocates one
  lane. Use 131,072-point chunks and emit completed regions through a
  synchronous sink contract. The CLI copies those regions into a bounded
  four-buffer queue whose worker performs positioned writes while subsequent
  GPU work proceeds; the exact header is emitted last and publication remains
  atomic/no-overwrite.
- Decision: Automatic CUDA selection is limited to exact-supported inputs with
  at least 16,000,000 points, five assignments, 28 VM instructions, no more
  than five written dimensions, and no more than six unique touched
  dimensions. The 16-million threshold preserves margin above the measured
  crossover. Internal force/require/disable environment switches remain for
  differential and tuning gates, but option-free users get host execution for
  simple translation, simple ferry, smaller inputs, unsupported operations,
  or any unproven layout semantics.
- Evidence: B0005 records 0.460080 s and 47.7546 million points/s for the
  automatically selected exact CUDA pipeline, 18.835x pinned PDAL, with all
  warmup and measured output hashes identical. The selector matrix records a
  1.023x CUDA/host result at 12 million points and 1.195x at 16 million; a
  full-size simple ferry reaches only 0.544x. Nsight Systems attributes 43.220
  ms to all kernels and roughly 220 ms to positioned writes in the profiled
  fused range, supporting overlap and the bounded writer rather than further
  VM specialization as the immediate optimization. Nsight Compute hardware
  counters returned `ERR_NVGPUCTRPERM`; system profiling security was not
  weakened, and no DRAM-roofline percentage is claimed.
- Consequences: The default gains a measured GPU speedup only where both
  exactness and performance are established; every other case retains the
  pinned-or-native host fallback. Expanding the selector requires a clean
  same-machine break-even matrix and new exact process differentials. The
  large all-format program test remains in normal, memcheck, initcheck, and
  synccheck lanes. Racecheck uses a compact four-launch regression that forces
  both lanes to drain and be reused, because instrumenting the exhaustive
  matrix took more than nine minutes without increasing concurrency coverage.

## D0011 — Make the PDAL fork the product and accelerate regions within it

- Date: 2026-08-06
- Status: accepted; extends D0010 and supersedes any interpretation of its
  narrow selector as the product boundary
- Context: A fast whole-pipeline LAS special case is valuable, but it is not a
  satisfactory architecture for a GPU-accelerated PDAL tool. Users must be
  able to run the complete configured PDAL catalog now, combine accelerated
  and unaccelerated stages in one graph, and gain GPU coverage monotonically
  without waiting for every long-tail stage to be ported. Sending canonical
  records back to host between every accelerated filter would preserve
  functionality but lose most device benefit. Functional availability and
  GPU-native implementation coverage therefore need separate, explicit
  accounting.
- Decision: The forked PDAL library, pipeline manager, applications, drivers,
  and plugins are the execution shell. The `pdg` entry point exposes every
  configured command: it tries a proven specialized path, then an in-process
  hybrid rewrite, then executes the sibling pinned `pdal` binary with the
  original argv. The hybrid rewriter replaces only compatible contiguous
  point-local regions and leaves every surrounding PDAL stage, option, edge,
  and failure boundary intact. A small `BatchStreamable` extension lets such a
  region consume a bounded `FixedPointTable` batch without forcing standard
  mode. Packed AoS records cross the CUDA boundary once; only touched fields
  are transposed, custom intermediates stay in device SoA storage, and only
  written fields are repacked.
- Decision: The first hybrid-native region contains ordered
  `filters.assign`, `filters.ferry`, `filters.expression`, and `filters.range`.
  The direct LAS implementation uses the same operation order plus stable CUB
  compaction, original-index gathering, post-filter bounds and logical-return
  summaries, two independent stream/allocation lanes, and exact final-file
  truncation. Type-widening ferry, unstable input order, unsupported options,
  or any preparation/layout mismatch delegate before data execution. Stage
  coverage documentation must always report both configured functionality and
  GPU-native coverage; a host fallback is never labeled CUDA-native.
- Evidence: The configured executable exposes the same 122 drivers as PDAL
  (84 filters, 24 readers, and 14 writers). The modified fork passes all
  142 published upstream tests, including remote STAC/EPT/COPC integration.
  Host and CUDA reader matrices match exact LAS output through LAS/LAZ, BPF,
  PLY, PCD, text, and sorted COPC inputs. The packed generic hybrid path reaches
  1.439x pinned PDAL on the large five-assignment/range workload. The direct
  ordered path reaches 17.347x for an all-pass range and 11.495x while stably
  retaining 3,045,832 points; output SHA-256 values match the oracle. All CUDA
  primitive families and a compact selective four-launch/two-lane integration
  case pass memcheck, initcheck, synccheck, and racecheck with zero findings.
- Consequences: PDAL functionality is usable before it is CUDA-native, while
  accelerated regions remain resident and can grow across the catalog. The
  specialized LAS path remains an important fast route, not the definition of
  the product. Subsequent work proceeds in reusable waves: remaining simple
  maps/culls/reductions, ordering, the shared spatial engine, spatial stage
  families, and broader native I/O. Claims such as “fully GPU-native PDAL” are
  prohibited until the coverage matrix actually shows that state.

## D0012 — Keep hybrid substitution out of shared-view DAGs

- Date: 2026-08-06
- Status: accepted; narrows D0011's first in-process compatibility envelope
- Context: PDAL standard-mode graph branches may share an input `PointView`.
  A replacement stage that groups several point mutations or selections can
  therefore change when a sibling branch observes those mutations, even if
  every operation is point-local and byte-exact in a linear pipeline. The
  initial rewriter classified tagged and explicit-input stages as non-linear
  but did not reject the whole rewrite when the original graph was already
  non-streamable.
- Decision: In-process point-program substitution requires a genuinely linear
  graph with exactly one reader and no more than one writer. Any tag, explicit
  `inputs`, implicit multi-reader graph, or multi-writer graph delegates the
  original pipeline before execution. Unknown or unstable reader ordering
  remains a separate conservative rejection. Branch acceleration may be
  reopened only after view ownership, execution order, and failure behavior
  have dedicated process differentials.
- Evidence: The linearity classifier now has tagged-stage and implicit
  multi-reader regressions. All 89 Host Release and 124 CUDA Release tests pass
  after the guard (one opt-in local-corpus test skips in each), and the 60-test
  ASan/UBSan unit lane is clean with that same skip.
- Consequences: The current hybrid path accelerates ordinary linear PDAL
  pipelines without claiming unproved DAG semantics. Non-linear pipelines
  retain complete functionality through unchanged PDAL, but are not yet
  counted as in-process GPU-native coverage.

## D0013 — Lower exact bounding-box crop to stable fused compaction

- Date: 2026-08-06
- Status: accepted; extends D0011's reusable point-selection wave
- Context: Bounding-box crop is a common spatial cull and a prerequisite for
  larger tiled and neighborhood pipelines. PDAL's full crop stage also supports
  multiple output views, assigned spatial references, reprojection, polygons,
  OGR geometry, and center/distance selection. Treating all of those forms as
  one kernel would mix distinct view, geometry, and error semantics before the
  shared spatial engine exists. Returning points to host merely to perform the
  common box test would break fusion with adjacent point programs.
- Decision: Compile exactly one parenthesized 2D or 3D bounds string and an
  optional Boolean `outside` into the existing ordered predicate VM. Preserve
  inclusive faces, BOX2D/BOX3D NaN behavior, input order, and exact post-filter
  LAS summaries. Fuse the predicate with adjacent assign, ferry, expression,
  range, and crop operations in both the direct LAS path and the in-process
  packed bridge. Multiple bounds, `a_srs`, centers, polygons, OGR options,
  tagged/branching graphs, malformed bounds, and all other crop forms execute
  through unchanged PDAL. Do not enable a crop-specific automatic CUDA path
  until a clean same-machine break-even matrix establishes its threshold.
- Evidence: Host tests cover inclusive 2D/3D faces, whitespace, outside
  inversion, NaNs, and unsupported grammar. Direct and hybrid Host/CUDA process
  differentials match complete artifacts with two-point CUDA chunks, selective
  output, same-SRS input, and empty standard-mode input. The generic reader
  matrix now crosses LAS, LAZ, BPF, PLY, PCD, text, and sorted COPC with crop in
  the fused region. Explicit multi-bounds, reprojection, and malformed cases
  match the original fallback. The crop device regression passes memcheck,
  initcheck, synccheck, and racecheck with zero findings, and the fork passes
  all 142 tests in the published upstream suite.
- Consequences: `filters.crop` is the fifth GPU-native filter envelope and the
  first spatial cull, while every extant crop form remains usable immediately.
  The next geometry expansion should reuse the planned shared spatial engine
  and add multi-view/process differentials rather than broadening this parser
  speculatively. Functional coverage and native coverage remain separately
  reported.
