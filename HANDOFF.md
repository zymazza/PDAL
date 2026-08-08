# P1.5 resident-execution handoff

Date: 2026-08-08

This is an operational handoff, not a specification. If anything here conflicts
with `spec.md` or `DECISIONS.md`, those two files are the sole source of truth.
Read `AGENTS.md`, `spec.md`, `IMPLEMENTATION_PLAN.md`, `DECISIONS.md`,
`docs/testing-strategy.md`, and `docs/stage-coverage.md` before resuming.

## Clean stopping point

- Branch: `p1.5/endpoint-fusion`
- Endpoint-fusion checkpoint: `66d0bfd23` (D0063/B0014 records) on
  implementation checkpoint `e48e67ad6`
- Parent checkpoints:
  - `3e3e45e20` — D0062/B0013 row-backed boundary packing
  - `85200da9b` — B0012 first resident B2 acceptance lanes
  - `a564faf18` — D0061 cardinality-changing resident expression (V1)
- Nothing from this branch has been merged. No catalog-wide stage port was
  added.
- No build, test, sanitizer, profiler, or corpus process was left running.
- The next implementation slice has not been started.

Create the next branch from the handoff branch tip. Do not resume breadth-first
stage ports before P1.5 closes.

## Milestone state

- D1: the planner/allocator liveness contract is implemented and exercised
  across a real spill/resume boundary (D0058).
- D2: the cardinality-preserving fusion slice (D0052) and the declared
  cardinality-changing expression case (D0061) are implemented. Feature-kernel
  prologue/epilogue fusion into neighborhood producers/consumers remains open.
- D3: implemented for current pipeline classes with fixed, benchmark-selected
  two-lane defaults; the cardinality-changing region uses the
  `OrderedPointProgram` class with the same default.
- D4: the frozen calibration matrix remains 52/52 and E5 is satisfied for that
  matrix, but D4 remains open. The generic boundary executor deliberately
  reports `selected_device_calibration_matches_executor=false`, and the
  predicate's compute residual is explicitly unmeasured.
- V1: satisfied. Both the assign/ferry chain and the cardinality-changing
  expression case run through the resident interface (D0052 + D0061).
- V4/E2: satisfied by D0059. V5/E3: satisfied by D0060. V7: satisfied.
- Still open: V2, V3, V6, E1, E4, E6, E7, B1, B2, and D4 closure.
  Shared-index neighborhood and kNN tiling are not qualified by D0060 or
  D0061.

P1.5 remains open. Production defaults remain unchanged/off for the diagnostic
`pdg resident` path, and no new automatic-selection or public GPU-native
coverage claim follows from D0061, D0062, B0012, or B0013.

## D0062/B0013 result

B0012 recorded the first B2 acceptance lanes for the resident interface and
showed the mixed class losing at 0.885x; planner-owned
`host_boundary_phase_seconds` attributed 16.1 s of the 41.0 s candidate to
per-field host packing against about 2 ms of device waits. D0062 rebuilds
the boundary on physical rows: resident-selected executions run against a
dedicated row-backed `pdal::PointTable` (the manager's `ColumnPointTable`
rewrites dimension offsets into column ordinals at finalize), the packed
tile layout is the physical row layout behind a fail-closed
offset-partition guard in `bindLayout`, and lanes serialize one row per
point with a single copy. Clean B0013 re-runs the three lanes with
byte-identical artifacts: direct control 19.577x, expression class 1.448x,
and mixed class 2.879x (from 0.885x), with `upload_pack` at 0.807 s and
`spill_publish` at 1.169 s on the diagnostic mixed run. The host was
power-cycled between B0012 and B0013 after the RTX 4090 dropped off the
PCI bus on a reboot; check `lspci -d 10de:` before treating a failed
`nvidia-smi` as sandbox masking.

## D0061 result

The V1 process uses the hash-pinned local fixture:

- Path: `build/bench-data/download-3101-nosrs.las`
- SHA-256: `2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`
- Size: 790,953,999 bytes
- Points: 21,970,934

One resident region runs the fused assign/ferry chain, a declared
`Intensity <= 10000` expression, and one post-predicate assignment. Reported
facts were:

- input cardinality 21,970,934; observed output cardinality 14,671,481, equal
  to the pinned oracle's survivor count
- 168 tiles of 131,072 points; two configured/active lanes; 166 lane reuses
- predicted peak 21,233,664 bytes; observed peak 19,922,944 bytes
- every planned boundary byte equals its observation; the spill prediction is
  exactly one keep-mask byte per input point above the upload prediction
- output SHA-256:
  `6c1d5110402adcd869547ed9071d8f87186e134d21733b44c35d6d932951fc74`

The complete LAS, stdout, stderr, and exit status matched pinned PDAL exactly
in two physical runs (16.31 and 16.28 seconds; validation timings, not B1/B2
evidence). A where/where_merge-bearing expression control on the small fixture
is rejected by declared descriptor semantics
(`non_cardinality_preserving_stage`) and delegates exactly.

Recorded process-gate output hashes are point-in-time evidence: `writers.las`
embeds the UTC file-creation day-of-year, so candidate and pinned-oracle bytes
drift together across a UTC midnight while byte-identity assertions stay
valid. This run recorded UTC day 220; D0060's V5 hash was day-219 bytes.

## Validation already completed

- Host Debug: full 325-test tree passes with the expected corpus skip.
- Physical SM-89 CUDA Release: full 457-test tree passes with only the corpus
  and fixture-gated process skips; the four resident context tests include
  the new cardinality-changing regression (survivor ordering across lane
  reuse, an empty-survivor tile, the unpublished dead intermediate, and
  mask-inclusive lane/probe/peak accounting).
- Compute Sanitizer memcheck, initcheck, racecheck, and synccheck: clean for
  all four resident context tests.
- Leak-disabled ASan/UBSan tree: 318 registrations pass with the expected
  corpus skip.
- Frozen placement audit: 52/52; calibration manifest: 58/58 raw reports.
- V1 exact process: clean, 15.19 seconds at the D0062 checkpoint.
- V4 mixed-boundary exact process: clean, 45.30 seconds (was 74.71).
- V5 natural over-budget exact process: clean, 46.40 seconds (was 76.17).
- Direct exact control: clean, 10.07 seconds. V7 host negative control:
  clean, 0.64 seconds.
- Clean B0013 lanes: exact artifacts identical to B0012 under frozen time.
- Final post-test checks: Python byte-compilation, clang-format validation,
  and `git diff --check` all clean.

`pdg_resident_pipeline_process` previously asserted `profile_not_exact` for
its two-assignment control; that reason only occurs without a usable CUDA
profile, and the exact SM-89 machine reports the same fail-closed decision as
`outside_calibration_envelope`. The assertion now accepts both (D0061); no
product behavior changed.

## Resume recipe

1. Confirm the branch tip and a clean worktree:

   ```sh
   git switch p1.5/endpoint-fusion
   git status --short
   git log -3 --oneline
   ```

2. Recheck resources before any heavy lane. Use approved host-device access
   for `nvidia-smi`; a sandbox-local `cudaErrorNoDevice` or failed
   `nvidia-smi` is not evidence that the RTX 4090 is absent.

   ```sh
   free -h
   nvidia-smi
   ```

3. If revalidation is needed, run one heavy lane at a time. The physical V1
   gate can be reproduced with:

   ```sh
   PDG_LOCAL_LAS_FILE="$PWD/build/bench-data/download-3101-nosrs.las" \
   PDG_LOCAL_LAS_SHA256=2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9 \
   ctest --test-dir build/pdg-cuda-release \
     -R '^pdg_resident_placement_v1_gpu$' --output-on-failure
   ```

   The same CTest binary registers `v7`, `v4`, `v5`, `v1`, and `direct`
   process gates. They are serialized, have resource guards, and skip with
   code 77 if the required physical fixture/profile is unavailable.

4. Start the next test-first branch, suggested name:
   `p1.5/d4-fused-endpoint-calibration`. Per the accepted sequencing
   (D0063), D4 calibration of the fused-endpoint `direct_ordered_las`
   executor precedes V2: append measured residuals to the SM-89 profile
   under D0054/D0055 discipline using the retained B0013/B0014 raw reports
   plus any required clean supplemental rows, extend the audit, and make
   `selected_device_calibration_matches_executor` true for that executor
   without touching the frozen 52-row matrix. Only then begin
   `p1.5/v2-resident-shared-index` (scope unchanged).

5. Complete V2: approximatecoplanar and the shared neighborhood family
   through the resident shared-index interface, requalifying
   approximatecoplanar under resident execution toward E6. The planner's
   shared-index lifetime accounting (D0051) and the resumable boundary
   contract (D0058) must own index residency; do not add stage-local index
   rebuilds or an avoidable host round trip. Keep V7, the direct terminal
   bridge, and the V1 expression gate as controls.

6. After V2, complete V3 (LOF only through resident shared-kNN), then V6
   dirty-index rebuild accounting. Profile and record B1/B2 only when their
   acceptance definitions can be met; standalone round-trip data remains D4
   calibration only.

## Known guardrails and traps

- A declared cardinality change must terminate the selected resident chain:
  later tiles address original-view offsets. The rewrite, runtime placement,
  and preflight all enforce this from descriptor flags and payload shape,
  never stage names.
- One declared predicate per region; dropped rows publish nothing, and dead
  in-region writes are planner-released before the spill and never published.
- The keep mask is planner-owned lane storage: one byte per tile point in
  the lane allocation, the preflight probe, the spill boundary fact
  (transfer and staging = record stride + 1), and the placement peak. Keep
  the context and placement sides symmetric if either changes.
- The generic executor's executor-declared boundary facts and lane-aware VRAM
  estimate must remain distinct from the frozen direct-LAS calibration; the
  predicate compute residual is explicitly uncalibrated and D4 stays open.
- `untiled_device_bytes` is diagnostic; bounded active-lane peak memory still
  determines placement.
- D0061 closes generic point-program cardinality change only. Do not infer
  approximatecoplanar, shared-neighborhood, or LOF residency from it.
- Do not update placement coefficients or bless outputs without the evidence
  required by `spec.md` and `DECISIONS.md`.
- Keep the large fixture local and hash-registered. Never commit, upload,
  rename, or modify it.
- Preserve the one-heavy-lane rule, CUDA `-j1`, ordinary host `-j2` maximum,
  8-GiB `MemAvailable` floor, and bounded temporary outputs.
- No Vast.ai budget has been spent for this slice.
