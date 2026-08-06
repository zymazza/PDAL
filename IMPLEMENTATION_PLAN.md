# PDAL-GPU implementation plan

This plan refines the phase queue in `spec.md` into reviewable vertical slices.
The default acceptance contract is exact compatibility with the pinned
upstream PDAL oracle; see `docs/testing-strategy.md` and decision D0002.

## Execution status — 2026-08-06

- Fork topology: complete. `gpu-main` is based on and tracks
  `upstream/master` at `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2` (PDAL
  2.10.0); `origin` is the hosted `zymazza/PDAL` fork, whose `master` points to
  the same commit.
- Build spine: host debug, ASan/UBSan, CUDA debug, CUDA release, and CI presets
  exist. CUDA 13.3 compilation is green for SM 86/89/90 plus compute-90 PTX.
  Host-access runs enumerate the installed GeForce RTX 4090 as SM 8.9 with
  25,280,839,680 bytes; managed workspace runs require explicit host-device
  access because the default sandbox masks NVIDIA devices.
- Core slice: the generated 132-dimension catalog, checked coordinate model,
  lazy SoA batch, host allocator, CUDA stream-ordered pool, LAS 1.0–1.4 header
  view, host/CUDA XYZ transpose/repack paths, and pinned CUDA staging allocator
  are implemented.
- Exactness: the default, option-free LAS `translate` path is native for the
  conservative envelope in D0004. Its deterministic host conversion maps
  formats 0–3 and 6–8 to the exact PDAL 2.10 default format-7 bytes; every
  other CLI behavior delegates to the sibling pinned PDAL binary. Input and
  output are now mapped, so the host path writes into the final-sized backing
  store without whole-file vector copies. Canonical format-7/8 records use an
  exact 36-byte copy-and-summary path. Differential coverage includes every
  native source format, NaN payloads, color, nonzero offsets/scales, empty
  input, unknown trailing record bytes, a forced multithreaded case,
  malformed-header fallback, success/failure diagnostics, and dynamic
  metadata.
- Validation: release differential tests are green on a 21,970,934-point,
  790,953,999-byte derived local LAS through both the mapped Release and
  ASan/UBSan CLIs. Host Debug/Release and sanitizer suites register 47 unit
  checks: 46 pass and only the opt-in local-corpus case skips. CUDA
  Debug/Release register 60 checks: 59 pass on the RTX 4090 and only the same
  opt-in corpus case skips. The pinned process differential suite passes 21
  CTest cases, including native assign, mixed assign/ferry fusion, host-math,
  and conservative fallback. Its generated case expands formats 0–3 and 6–8
  into translation, ferry, and assign matrices. Deterministic malformed-header
  regression tests prove impossible VLR/EVLR counts are rejected before
  allocation. All CUDA kernel families pass memcheck, initcheck, racecheck,
  and synccheck on the physical GPU with zero reported errors or hazards.
- Performance: same-machine tuning trials across 2, 4, 5, 6, 8, 12, and 24
  workers selected five for the canonical copy path. Clean benchmark B0002 at
  commit `90e18d976` records a 0.140319 s median, 5.6368 GB/s, and 156.58
  million points/s on the 21.97-million-point case: 39.485x the pinned PDAL
  median with the same output hash.
- CUDA translation: the complete format-7 pack kernel, integer bounds/return
  reductions, bounded pinned staging, and multi-chunk assembly compile for the
  production architecture matrix. Its all-format, scan-angle, chunk-boundary,
  host-equivalence, and Compute Sanitizer gates pass on the RTX 4090. It
  remains behind the D0005 experimental CLI gate pending a same-machine
  performance win over the mapped host path.
- P1 planner and point-program slice: pipeline arrays and
  `{pipeline:[...]}` objects
  compile into typed reader/filter/writer DAGs with explicit tags/inputs,
  descriptors, reverse liveness, host/device edge counts, touched-column byte
  estimates, and strict fallback reporting. `filters.assign` now has a pinned
  grammar-compatible postfix compiler and exact ordered host VM; its bounded
  CUDA VM covers the proven arithmetic/logical subset. Ferry mappings lower to
  the same program, so arbitrary adjacent assign/ferry chains execute in one
  logical-value LAS pass. Custom intermediate dimensions are supported when
  the default writer ignores them; layout widening and lossy reader/writer
  boundaries delegate to pinned PDAL. Clean benchmark B0004 at commit
  `ae49f86f3` records a 0.775411 s median, 1.0200 GB/s, and 28.3346 million
  points/s for a five-stage fused assign/ferry pipeline: 11.041x the pinned
  oracle median with the same output hash.
- Corpus: the ignored `build/local-corpus.json` currently indexes 4,550 files
  (152,501,521,208 bytes), including 217 LAS/LAZ/COPC candidates across eight
  valid header strata and four deliberately or accidentally truncated files.

## F0 — Fork and baseline

Status: fork topology complete; full upstream test-baseline capture remains.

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
copy path, and conservative CLI selection are complete. A full CUDA writer is
integrated behind an experimental gate and compiles, but device-runtime
exactness, CUDA sanitizer, overlap, and performance gates require the reference
GPU runner. The mapped-host checkpoint is recorded in B0002.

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
exact assign expression VM, ferry lowering, adjacent one-pass fusion, native
LAS selection, deterministic generated oracle matrices, and RTX 4090
correctness/sanitizer gates are implemented. The broader stage catalog,
device-resident LAS integration, roofline profiling, and P1 exit benchmark
remain.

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
