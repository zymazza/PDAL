# P1.5 resident-execution handoff

Date: 2026-08-08

This is an operational handoff, not a specification. If anything here conflicts
with `spec.md` or `DECISIONS.md`, those two files are the sole source of truth.
Read `AGENTS.md`, `spec.md`, `IMPLEMENTATION_PLAN.md`, `DECISIONS.md`,
`docs/testing-strategy.md`, and `docs/stage-coverage.md` before resuming.

## Clean stopping point

- Branch: `p1.5/v6-dirty-index-rebuild`
- V6/E4/E6 checkpoint: the branch tip (D0068 and B0015 records) on V3
  checkpoint `032af19bf`
- Parent checkpoints:
  - `66d0bfd23` — D0063/B0014 endpoint fusion, on implementation checkpoint
    `e48e67ad6`; D0064/D0065 (ordered-point-program calibration and the
    provenance waiver) follow it on the same branch line
  - `3e3e45e20` — D0062/B0013 row-backed boundary packing
  - `85200da9b` — B0012 first resident B2 acceptance lanes
  - `a564faf18` — D0061 cardinality-changing resident expression (V1)
- Nothing from this branch has been merged. No catalog-wide stage port was
  added.
- No build, test, sanitizer, profiler, or corpus process was left running.
- P1.5 is complete (D0071): every validation load, exit criterion, and
  benchmark class holds with recorded evidence. ncu profiling runs
  unprivileged through the R610 capability grant
  (`/dev/nvidia-caps/nvidia-cap4324`; `RmProfilingAdminOnly=1` stays set).
- D0072 (post-P1.5 slice): the whole-view attach boundary is row-backed,
  measured, and closed as an optimization surface; the resident
  neighborhood lanes' measured bottleneck is `knnGatherKernel`
  (IMPLEMENTATION_PLAN item 1). Attach boundary loops report into
  `host_boundary_phase_seconds`;
  `PDG_DISABLE_NEIGHBORHOOD_ROW_BOUNDARY` /
  `PDG_REQUIRE_NEIGHBORHOOD_ROW_BOUNDARY` force and prove the paths.
- D0073: the uniform-grid kNN gather is rebuilt around the measured
  FP64-pipe roofline (Morton-ordered queries, register quick reject,
  contiguous sorted candidates, certified float prefilter), 2.2-3.4x on
  the 4M kernels, byte-exact throughout.
  `PDG_DISABLE_KNN_DISTANCE_PREFILTER` forces the exact path; kNN device
  indexes now carry 36 B/point of sorted candidate copies behind the
  `knnCandidateArrays` config flag (planner estimate 112 B/point), and
  the kNN launchers fail closed without them.
- D0079: filters.optimalneighborhood is native and resident (device
  adjacency + host-threaded exact sweep; the entropy's std::log stays
  host-side per the transcendental precedent; 27 models, audit 99/99;
  5.062x byte-exact 22M lane). The §7.5 flagship family is complete.
- D0078: filters.estimaterank is native and resident (device covariances
  + host-threaded oracle JacobiSVD; computeRankExact transcription; 26
  models, audit 93/93). JacobiSVD has no device annotations — a device
  decomposition cannot be oracle-exact without a proven bit-exact
  replica.
- D0077: the shared-index executor observes every attach transfer and
  its six models carry resident-executor provenance (audit 87/87);
  `selected_device_calibration_matches_executor` is true for whole-view
  executions and stays false for boundary_batch until that executor gets
  its own calibration. All four post-P1.5 roadmap items are closed.
- D0076: the fused-program JIT specializes all admitted LAS formats;
  `PDG_DEBUG_FUSED_JIT` dumps the NVRTC log/source on compile failure;
  keep the identity source minimal (helpers emit conditionally).
- D0075: normal/eigenvalues/covariancefeatures/nndistance execute under
  the resident planner (first catalog-port tranche, 3.96-4.36x
  byte-exact lanes, audit 88/88 over 25 models). The resident CLI's log
  leader is `pdal pipeline` — stage warnings are byte-exact stderr
  contract; never rename it back.
- D0074: the kNN device walk stops at a shell budget (default 32,
  `PDG_KNN_DEVICE_SHELL_BUDGET`); declared-incomplete rows are repaired
  exactly on the host by every consumer (eigen family pre-existing;
  NNDistance and statistical outlier per-row; LOF via the two-hop
  closure on the new `neighborNeighborStatus` output of `knnLofValues`).
  22M gather 32.2 s -> 0.49 s; B0017 lanes 3.962x / 8.459x byte-exact.
  A one-shell budget in tests routes everything through the repairs and
  must stay bit-identical — keep that differential passing whenever the
  repair predicates change.

Create the next branch from the handoff branch tip. Do not resume breadth-first
stage ports before P1.5 closes.

## Milestone state

- D1: the planner/allocator liveness contract is implemented and exercised
  across a real spill/resume boundary (D0058).
- D2: cardinality-preserving fusion (D0052), the declared cardinality-changing
  expression case (D0061), and declared compacting writer-prologue endpoint
  fusion (D0063) are implemented. Feature-kernel prologue/epilogue fusion into
  neighborhood producers/consumers remains open.
- D3: implemented for current pipeline classes. Point-program regions use
  fixed, benchmark-selected two-lane defaults; delegated shared-index
  neighborhood regions use a planner-verified single-tile/one-lane
  `whole_view_neighborhood` schedule (D0066). The kNN scheduler class stays
  prohibited until exact tiling exists.
- D4: the frozen 52-row matrix is untouched; D0064 adds the measured
  `ordered-point-program` residual for the fused-endpoint executor (audit
  58/58, `selected_device_calibration_matches_executor` true for that
  executor). The generic boundary executor and the shared-index neighborhood
  executor still honestly report `false` pending their own calibrations.
- V1: satisfied (D0052 + D0061). V2: satisfied (D0066). V3: satisfied
  (D0067) — both shared neighborhood families (approximatecoplanar and
  LOF) execute under the resident planner byte-exactly through the
  delegated whole-view shared-index/shared-kNN interface.
- V6/E4: satisfied (D0068) — a host reprojection between two delegated
  neighborhood regions runs byte-exactly with predicted == observed == 2
  index builds reported in --stats.
- V4/E2: satisfied by D0059. V5/E3: satisfied by D0060. V7: satisfied.
- E5: satisfied for the frozen matrix and the D0064/D0067 extensions
  (audit 64/64). E6: satisfied (B0015 — resident approximatecoplanar
  1.809x and LOF 4.576x, byte-exact).
- E1: satisfied (D0071) — NVRTC-specialized fused kernels stream at
  89.4% of DRAM peak, byte-exact. E7/B1: recorded (D0069/D0070/D0071).
- Nothing in P1.5 remains open. kNN tiling stays prohibited until exact
  tiling exists (unchanged; it was never a P1.5 item).

P1.5 remains open. Production defaults remain unchanged/off for the diagnostic
`pdg resident` path, and no new automatic-selection or public GPU-native
coverage claim follows from D0061–D0067 or B0012–B0014.

## D0064/D0065 result

D0064 calibrates the fused-endpoint ordered executor as the measured
`ordered-point-program` placement model (host_fixed ≈ 9.73 ms,
host_ns_per_point ≈ 366.6, minimum_device_points 1,000,000) from clean
`ordered-expression-{1m..22m}` rows whose raw reports live under
`build/benchmarks/`. The audit is 58/58 and the calibration-match flag for
`direct_ordered_las` flipped true the proper way. D0065 marks the seven
reboot-destroyed D0049 raw reports
`physical_file: lost-to-environment-2026-08-08-host-reboots`;
`verify_placement_calibration.py --require-all` reports
`verified 57/64 unique raw reports; missing 0; waived-lost 7` and still fails
on any unmarked missing file. Raw reports must be stored under
`build/benchmarks/`, never `/tmp`.

## D0066 result (V2)

The planner rewrites a declared approximatecoplanar region into a
`HybridApproximateCoplanarStage` wrapper plus Ferry/Assign point-program
bridges carrying `pdg_resident_context`/`pdg_execution_region`; runtime
placement anchors the region on the measured `approximatecoplanar` model with
point-program bridge content at zero incremental cost (D0055 rule). The
resident context runs the region delegated: whole-view budget
`estimatedDeviceBytes(N) + N × 146` scratch bytes (96 cached eigensystem +
48 covariance scratch + 2 status), a hand-built single-tile/one-lane
schedule, region bracket events, and logical `boundary.bytesPerPoint`
boundary accounting. The exact D0045 shared-index path is mandatory — no
host fallback.

The v2 process gate (reader → approximatecoplanar(knn=8) →
ferry(Coplanar=>UserData) → writer over the hash-pinned fixture below)
reported executor `planner_resident_shared_index`, pipeline class
`whole_view_neighborhood`, item count 21,970,934, one tile, one lane, peak
lane 5,448,791,632 bytes within the 18,386,190,336-byte budget, and output
byte-exact against the pinned oracle (sha256
`46d9fc9f6df539f6da96b1f8c2d3cf8b298e2974a10256e03429e81be51fc142`,
point-in-time evidence — `writers.las` embeds the UTC creation day-of-year).
Per-transfer H2D/D2H observation at the neighborhood executor's memcpy sites
is deliberately deferred (D0066); the stats stay honest rather than
synthesized.

Fixture:

- Path: `build/bench-data/download-3101-nosrs.las`
- SHA-256: `2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`
- Size: 790,953,999 bytes
- Points: 21,970,934

## D0067 result (V3)

The engine primitive `knnLofValues` reproduces filters.lof's three passes
over one retained shared-kNN adjacency in upstream's literal binary64
operation order and reports per-row `neighborStatus` so consumers repair
exactly the two-hop tie closure on the compatibility KD3Index.
`PdgLofFilter` replicates upstream bit-for-bit on both paths — including
the stateful per-filter()-call minpts increment — and the planner compiles
`filters.lof` onto the measured `lof` model (`device_fixed_ns 583604713.6`,
`host_ns_per_point 7519.6`, floor 250,000 points; audit 64/64; six clean
forced-hybrid rows `build/benchmarks/lof-cal-*-86f2aeaf2.json`, 2.8–5.2x
over pinned PDAL). The v3 gate (reader → lof(minpts=10) →
assign(`UserData = 1 WHERE LocalOutlierFactor >= 1.2`) → writer over the
fixture below) reported `planner_resident_shared_index`,
`whole_view_neighborhood`, one tile/one lane, peak lane 5,668,500,972
bytes within budget, byte-exact output (sha256
`e21bbbec2aab920a0c05a3e7550d7a30046c525c1489f312ee59256b59839c9f`,
point-in-time). The v3 oracle needs roughly 22 GB host RAM (upstream's
adjacency map at 21.9M points) and a 3600 s CTest budget.

## Validation already completed (this slice)

- Host Debug: full 331-test tree passes with the expected corpus skip.
- Physical SM-89 CUDA Release: full 468-test suite passes with the corpus
  and fixture-gated skips. Caveat: exporting the 790 MB gate fixture as
  `PDG_LOCAL_LAS_FILE` to the whole suite activates the optional ≤128 MiB
  corpus smoke test and fails it by design; run the corpus test without
  that export (it then skips) and the GPU gates with it.
- All seven GPU process gates pass in one serial run (v7, v4, v5, v3, v2,
  v1, direct; exact per-gate timings in the D0067 records).
- Compute Sanitizer memcheck, initcheck, racecheck, and synccheck: clean
  over the resident-context, LOF wrapper, and shared-kNN engine tests.
- Leak-disabled ASan/UBSan tree: builds and passes with the expected corpus
  skip.
- Frozen placement audit: 64/64 with the six LOF rows. Calibration
  provenance: `verified 63/70 unique raw reports; missing 0; waived-lost 7`.
- Python byte-compilation, clang-format validation, and `git diff --check`
  all clean.

## Resume recipe

1. Confirm the branch tip and a clean worktree:

   ```sh
   git switch p1.5/v2-resident-shared-index
   git status --short
   git log -3 --oneline
   ```

2. Recheck resources before any heavy lane. A failed `nvidia-smi` after a
   reboot may be real hardware absence — check `lspci -d 10de:` first; the
   RTX 4090 dropped off the PCI bus once on 2026-08-08 and required a
   power cycle.

   ```sh
   free -h
   nvidia-smi
   ```

3. If revalidation is needed, run one heavy lane at a time. The physical V3
   gate can be reproduced with:

   ```sh
   PDG_LOCAL_LAS_FILE="$PWD/build/bench-data/download-3101-nosrs.las" \
   PDG_LOCAL_LAS_SHA256=2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9 \
   ctest --test-dir build/pdg-cuda-release \
     -R '^pdg_resident_placement_v3_gpu$' --output-on-failure
   ```

   The same CTest binary registers `v7`, `v4`, `v5`, `v3`, `v2`, `v1`,
   and `direct` process gates. They are serialized, have resource guards,
   and skip with code 77 if the required physical fixture/profile is
   unavailable. The v2 gate has a 900 s timeout and v3 a 3600 s timeout
   (their host oracles run full KD3 kNN over the 21.9M-point fixture; the
   v3 oracle also builds upstream LOF's ~22 GB adjacency map).

4. Start the next test-first branch, suggested name:
   `p1.5/v6-dirty-index-rebuild`. V6 places an XYZ-mutating stage between
   two neighborhood stages and must show predicted-versus-reported index
   rebuild counts in `--stats` (spec V6), on top of the planner's
   shared-index lifetime accounting (D0051) and invalidation contract.

5. Toward E6, requalify approximatecoplanar break-even under resident
   execution with a B lane once its acceptance definition can be met; the
   v2/v3 gates are validation evidence, not B1/B2 evidence. The retained
   LOF calibration lanes (2.8–5.2x) are D4 calibration data, not B2.

6. After V6: E1, E4, E7, and the remaining B1/B2 lanes.

## Known guardrails and traps

- A declared cardinality change must terminate the selected resident chain;
  the rewrite, runtime placement, and preflight enforce this from descriptor
  flags and payload shape, never stage names.
- One declared predicate per region; dropped rows publish nothing, and dead
  in-region writes are planner-released before the spill and never published.
- The keep mask is planner-owned lane storage: one byte per tile point in the
  lane allocation, the preflight probe, the spill boundary fact, and the
  placement peak. Keep the context and placement sides symmetric.
- Delegated neighborhood regions are whole-view: exactly one selected region,
  no cardinality change, no context lanes, and the scratch constant
  (`NeighborhoodExecutorScratchBytesPerPoint = 146`) must track the executor
  if its per-point footprint changes.
- Model anchoring: one measured non-point-program model per region;
  point-program content joins at zero incremental cost; two measured models
  in one region are `mixed_calibration_models` by design.
- `ColumnPointTable::finalize()` rewrites dimension offsets into column
  ordinals; resident-selected executions must keep running against the
  dedicated row-backed `pdal::PointTable` behind the fail-closed
  offset-partition guard.
- The shared-index neighborhood executor's
  `selected_device_calibration_matches_executor=false` is honest, not a bug;
  do not synthesize observation events to flip it.
- Do not update placement coefficients or bless outputs without the evidence
  required by `spec.md` and `DECISIONS.md`.
- Keep the large fixture local and hash-registered. Never commit, upload,
  rename, or modify it.
- Preserve the one-heavy-lane rule, CUDA `-j1`, ordinary host `-j2` maximum,
  8-GiB `MemAvailable` floor, and bounded temporary outputs. Raw reports
  live under `build/benchmarks/`, never `/tmp` (D0065).
- No Vast.ai budget has been spent for this slice.
