# PDAL-GPU implementation plan

This plan refines the phase queue in `spec.md` into reviewable vertical slices.
The default acceptance contract is exact compatibility with the pinned
upstream PDAL oracle; see `docs/testing-strategy.md` and decision D0002.

## Execution status — 2026-08-06

- Fork topology: complete. `gpu-main` is based on and tracks
  `upstream/master` at `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2` (PDAL
  2.10.0); `origin` is the hosted `zymazza/PDAL` fork, whose `master` points to
  the same commit.
- Build spine: host debug, ASan/UBSan, CUDA debug, CUDA release, published
  upstream PDAL tests, and CI presets exist. CUDA 13.3 compilation is green for
  SM 86/89/90 plus compute-90 PTX. Host-access runs enumerate the installed
  GeForce RTX 4090 as SM 8.9 with 25,280,839,680 bytes; managed workspace runs
  require explicit host-device access because the default sandbox masks
  NVIDIA devices.
- Core slice: the generated 132-dimension catalog, checked coordinate model,
  lazy SoA batch, host allocator, CUDA stream-ordered pool, LAS 1.0–1.4 header
  view, host/CUDA XYZ transpose/repack paths, and pinned CUDA staging allocator
  are implemented.
- Full-PDAL execution shell: `pdg` exposes every command and all 122 drivers in
  the configured fork (84 filters, 24 readers, and 14 writers). Specialized
  whole-pipeline paths run first; otherwise compatible point-local regions are
  replaced inside the original PDAL `PipelineManager`; every other command or
  graph uses the sibling pinned PDAL implementation with its original argv.
  Functional availability therefore no longer depends on native CUDA stage
  count. `docs/stage-coverage.md` reports functional and accelerator coverage
  separately, as required by D0011.
- Exactness: the default LAS path maps input/output and converts formats 0–3
  and 6–8 to exact PDAL 2.10 default format-7 bytes. Canonical format-7/8
  records use an exact 36-byte copy-and-summary path. The hybrid executor fuses
  contiguous assign/ferry/expression/range/single-bounds-crop regions while
  retaining every surrounding PDAL stage in-process. Its packed streaming
  boundary transfers each AoS batch once, transposes only touched fields,
  preserves custom device intermediates, and repacks only writes. The direct
  CUDA LAS path also fuses
  ordered predicates, stable compaction, exact bounds/return recount, and
  final-size truncation. Unproven options, layout widening, reader order, or
  conversion failures delegate before output is emitted.
- Validation: Host Debug and Release each register 101 tests (100 pass and the
  opt-in local LAS corpus case skips); CUDA Debug and Release each register 142
  (141 pass on the RTX 4090 and the same opt-in case skips). The CUDA build has
  51 process differential entries, including reader matrices across LAS/LAZ,
  BPF, PLY, PCD, text, and sorted COPC; ordered range/expression/crop cases;
  explicit fallback boundaries; and generated formats 0–3 and 6–8.
  ASan/UBSan passes all 65 configured host checks (64 pass and the opt-in case
  skips), and seven crop process cases match with a libasan-first instrumented
  candidate. Memcheck, initcheck, and synccheck cover the 24-test broad CUDA
  matrix plus the new crop predicate; racecheck covers its 22-test lane plus
  crop. All tools report zero errors or hazards. The separate
  `pdal-upstream-tests` preset builds the modified fork with `WITH_TESTS=ON`;
  all 142 configuration-dependent tests from PDAL's published procedure pass,
  including the remote STAC/EPT/COPC fixtures.
- Performance: same-machine tuning trials across 2, 4, 5, 6, 8, 12, and 24
  workers selected five for the canonical copy path. Clean benchmark B0002 at
  commit `90e18d976` records a 0.140319 s median, 5.6368 GB/s, and 156.58
  million points/s on the 21.97-million-point case: 39.485x the pinned PDAL
  median with the same output hash. Clean benchmark B0005 at commit
  `11a90bef9` records the option-free exact fused CUDA pipeline at 0.460080 s,
  1.7192 GB/s, and 47.7546 million points/s: 18.835x pinned PDAL, again with
  identical status, streams, size, and output SHA-256. The current ordered
  filtering checkpoint measures 17.347x for an all-pass range and 11.495x for
  a selective range retaining 3,045,832 points, with exact output hashes. The
  generic packed hybrid path measures 1.439x on the same five-assignment/range
  workload; the next clean benchmark record will promote these exploratory
  reports into `BENCHMARKS.md`.
- CUDA translation: the complete format-7 pack kernel, integer bounds/return
  reductions, bounded pinned staging, and multi-chunk assembly compile for the
  production architecture matrix. Its all-format, scan-angle, chunk-boundary,
  host-equivalence, and Compute Sanitizer gates pass on the RTX 4090. Pure
  translation remains behind the D0005 experimental CLI gate because the
  mapped host copy path is faster. The same two-lane pipeline now executes
  ordered expression/range/crop predicates, CUB-stable compaction, post-filter
  bounds and return histograms, and exact final-size output. D0010/D0011
  automatically select CUDA only for a measured, sufficiently large and
  compute-heavy fused point-program envelope.
- P1 planner and point-program slice: pipeline arrays and
  `{pipeline:[...]}` objects
  compile into typed reader/filter/writer DAGs with explicit tags/inputs,
  descriptors, reverse liveness, host/device edge counts, touched-column byte
  estimates, and strict fallback reporting. `filters.assign` now has a pinned
  grammar-compatible postfix compiler and exact ordered host VM; its bounded
  CUDA VM covers the proven arithmetic/logical subset. Ferry mappings lower to
  the same program, so arbitrary adjacent assign/ferry chains execute in one
  logical-value LAS pass. The exact CUDA implementation translates input
  records, transposes only touched canonical columns, executes the ordered
  program, recounts logical returns, repacks records, and streams positioned
  output through two overlapping lanes without returning intermediates to
  host memory. Custom intermediate dimensions are supported when the default
  writer ignores them; layout widening and lossy reader/writer boundaries
  delegate to pinned PDAL. B0004 records the host checkpoint and B0005 records
  the faster automatically selected CUDA checkpoint with the same oracle
  output hash. D0011 extends that slice into the in-process hybrid executor and
  ordered filter/compaction path rather than treating a standalone LAS chain
  as the product architecture.
- Corpus: the ignored `build/local-corpus.json` currently indexes 4,550 files
  (152,501,521,208 bytes), including 217 LAS/LAZ/COPC candidates across eight
  valid header strata and four deliberately or accidentally truncated files.

## F0 — Fork and baseline

Status: fork topology and the 142-test published baseline are complete for the
available dependency set; the full optional-plugin matrix remains.

- Seed `gpu-main` from the current `PDAL/PDAL` default branch and retain the
  official repository as `upstream`.
- Pin the exact oracle commit, compiler/dependency manifest, locale, timezone,
  and command-line environment.
- Create the remote fork when GitHub authentication is available; configure it
  as `origin` without changing `upstream`.
- Add agent guidance, decisions, benchmarks, compatibility policy, and corpus
  provenance rules.
- Capture unmodified upstream build/test results before enabling PDG targets.

Exit: the upstream commit is reproducible, local branch topology is correct,
and a fresh session has enough written guidance to continue safely.

## P0 — Executable scaffold and exact LAS vertical slice

Status: in progress. The exact mapped host writer, canonical modern-record
copy path, conservative CLI selection, device-runtime exactness, CUDA
sanitizers, overlap profiling, and full-PDAL fallback shell are complete on the
reference RTX 4090. Pure translation remains host-selected because it wins its
same-machine gate; compute-heavy assign/ferry/expression/range/crop regions
have a separate automatic CUDA envelope. The mapped-host checkpoint is B0002,
the first fused CUDA checkpoint is B0005, and D0011 defines the broader
execution architecture.

### P0.1 Build spine

- Add opt-in `WITH_PDG` integration without breaking the upstream PDAL build.
- Require CMake 3.28 for PDG targets, C++20, Ninja presets, CUDA >= 12.4, and
  SM 86/89/90 real code plus PTX.
- Add `libpdg`, `pdg`, unit tests, differential tests, and benchmark target
  groups. Make host-only validation possible when a GPU driver is unavailable.
- Add formatting, warnings-as-errors for PDG, ASan/UBSan preset, CUDA compile
  checks, and CI jobs for host, CUDA-container compile, and self-hosted GPU.

### P0.2 Core data model

- Implement the canonical dimension registry with PDAL names/types and typed
  custom dimensions. String lookup ends at plan time.
- Implement exact LAS XYZ scale/offset metadata and checked global/local
  coordinate conversion.
- Implement lazy structure-of-arrays `PointBatch` columns, capacity/size/ghost
  invariants, and explicit host/device residency.
- Implement RAII streams/events, pinned buffers, and the stream-ordered device
  pool. Add allocation accounting and a 20 GiB planning ceiling.

### P0.3 LAS oracle and GPU path

- Cover LAS 1.0–1.4 and point formats 0–10, including VLRs, EVLRs, Extra Bytes,
  waveform fields, CRS records, and malformed/truncated cases.
- Capture upstream `pdal translate` output as the oracle. Decode fixed-stride
  records into touched SoA columns, then repack on device.
- Preserve or reproduce every header and record byte in compatibility mode.
  Diagnose any non-semantic writer bytes rather than normalizing them away.
- Pipeline pinned host buffers across upload/compute/download streams.

### P0.4 Differential corpus runner

- Discover local LAS/LAZ/COPC fixtures without modifying or committing them.
- Hash and stratify fixtures by version, point format, record count, CRS/VLR
  traits, scale/offset, bounds, and corruption status.
- Compare files, metadata, diagnostics, and exit status byte-for-byte; emit a
  field-aware first-difference report and a small named regression recipe.

Exit: `pdg translate in.las out.las` matches the pinned upstream PDAL output
byte-for-byte across the P0 matrix, CI is green, and parse/repack benchmarks are
recorded. The performance target remains at least 5 GB/s on the reference rig.

## P1 — Per-point planner, fusion, and exact reductions

Status: in progress. Typed DAG planning, liveness/residency accounting, the
exact expression VM, assign/ferry lowering, expression/range predicates,
single-bounds 2D/3D crop, stable host/CUDA compaction, adjacent one-pass fusion,
native LAS selection, and deterministic generated oracle matrices are
implemented. Compatible regions now execute inside otherwise unchanged PDAL
pipelines through a bounded batch-stream interface, while the direct LAS route
uses two-lane overlap, exact filtered output, and profile-guided selection. The
remaining P1 stage families and 70%-of-roofline exit gate are not complete;
hardware-counter access was unavailable, so no roofline percentage is claimed.

1. Parse PDAL pipeline JSON into a typed DAG and stage descriptors.
2. Implement dimension liveness, residency transitions, VRAM estimation,
   tiling, ghost ownership, and stats reporting.
3. Implement expression parsing and a typed bytecode VM. Match upstream
   parsing, coercion, NaN, error, and `where`/`where_merge` behavior exactly.
4. Fuse adjacent per-point operations while retaining the oracle operation
   order in compatibility mode.
5. Deliver assign/ferry/colorinterp/transformation, bbox crop and compaction,
   decimation/head/tail/locate/iqr/mad, sort/order/randomize, partitions,
   merge, stats/info/expressionstats, and the `pdg bench` verb.
6. Add strict and fast benchmark lanes; never compare one mode against the
   other as if they had identical semantics.

Exit: all P1 artifacts match the oracle; fused pointwise chains reach 70% of
applicable DRAM roofline on the reference GPU or carry a decision record.

## P2 — Shared spatial engine and feature family

1. Build fp32 local frames from exact int32 coordinates, Morton codes, CUB
   radix ordering, compact cell tables, and planner-managed index lifecycle.
2. Implement the uniform grid and LBVH behind the one device query API.
3. Implement stable covariance, eigensolver, SVD, prefix covariance, Philox,
   and fixed-order exact-mode reductions with independent math tests.
4. Deliver normal/eigen/feature filters, outlier/LOF, sampling,
   neighborclassifier/radiusassign, duplicate labeling, scan lines, voxel
   filters, and reprojection/projpipeline.
5. Benchmark uniform ALS, clustered TLS, and mixed density for G1. Run
   continental-scale exact/error fixtures for G6.

Exit: the exact lane passes; `normal` meets the 100 M-point target; G1 and G6
are recorded with raw benchmark and accuracy artifacts.

## P3 — Terrain, grids, clustering, geometry, and raster output

- Deliver SMRF, PMF, CSF, ELM, skewness balancing, DEM/HAG, grid decimation,
  cluster/DBSCAN, polygon crop/overlay/distance, faceraster, hexbin,
  `writers.gdal`, and `ground`/`density`.
- Use deterministic integer or fixed-order accumulation in compatibility mode.
  Fast atomics stay behind `--fast` when their bytes differ.
- Test tiles alone and mosaicked, with boundary-heavy halo/seam cases and exact
  raster metadata/block-layout checks.

Exit: `dtm.json` matches the oracle byte-for-byte in strict mode, qualitative
and statistical invariants are also green, and the reference run is <= 30 s.

## P4 — LAZ, COPC, EPT, other native I/O, and bridge

- Build chunk-parallel lazperf decode/encode with ordered assembly in exact mode.
- Implement COPC hierarchy pushdown, halo selection, range reads, and writer.
- Implement EPT, PLY, PCD, text, and the explicit libpdal bridge.
- Decide G2 and G5 from cold-cache, same-machine trials. Preserve every
  third-party license and record lazperf provenance.

Exit: exact I/O corpus passes, decode saturates host cores while uploads
overlap, COPC spatial/resolution queries match, and gates are recorded.

## P5 — Heavy/global algorithms and full catalog

- Deliver registration, global sampling/clustering, M3C2, surface/mesh stages,
  global metrics, time/pose/georeference stages, and all specified CPU/plugin
  fallbacks.
- Implement explicit spill/merge algorithms for datasets larger than VRAM and
  test the same dataset under multiple tile/budget configurations.
- Decide G3 and G4 only against the stated criteria.

Exit: every catalog entry is native or has a tested/documented fallback, and
default outputs remain oracle-identical.

## P6 — APIs, packaging, conformance, and release

- Add Python builder and pipeline API, CUDA Array Interface, DLPack, GIL
  release, and explicit host copies.
- Publish per-stage parity/fallback/performance pages and a generated
  conformance report.
- Build reproducible packages, SBOM, notices, deterministic regression corpus,
  benchmark bundle, and release CI. Resolve the public naming gate before
  publication.

Exit: `v0.1.0` packages install in clean supported environments, the exact
conformance suite and sanitizers pass, and every headline speedup links to a
reproducible benchmark record.

## Cross-cutting test lanes

- `unit`: pure parsing, math, registry, planner, and invariant tests.
- `diff-smoke`: tiny public fixtures and first-byte/field diagnostics per PR.
- `gpu-pr`: exact replay plus compute-sanitizer on a self-hosted GPU.
- `nightly-corpus`: stratified local corpus, option/pipeline combinatorics,
  performance regression, and repeated determinism runs.
- `weekly-stress`: exhaustive generated boundary matrices, large out-of-core
  data, fault injection, cold-cache I/O, and cross-toolkit/compiler matrix.

Implementation proceeds in phase order. Resequencing across phases requires an
append-only `DECISIONS.md` entry.
