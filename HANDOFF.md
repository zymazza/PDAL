# P1.5 resident-execution handoff

Date: 2026-08-07

This is an operational handoff, not a specification. If anything here conflicts
with `spec.md` or `DECISIONS.md`, those two files are the sole source of truth.
Read `AGENTS.md`, `spec.md`, `IMPLEMENTATION_PLAN.md`, `DECISIONS.md`,
`docs/testing-strategy.md`, and `docs/stage-coverage.md` before resuming.

## Clean stopping point

- Branch: `p1.5/v5-tiled-residency`
- V5/E3 implementation checkpoint: `2885f7379` (`Qualify natural
  over-budget resident tiling`)
- Parent checkpoints:
  - `36c9d0709` — D0059 executor-aligned boundary placement accounting
  - `54565e05c` — D0058 resumable resident host boundaries
  - `4f08decd9` — D0057 calibrated direct resident LAS execution
- Nothing from this branch has been merged. No catalog-wide stage port was
  added.
- No build, test, sanitizer, profiler, or corpus process was left running.
- The next implementation slice has not been started.

Create the next branch from the handoff branch tip. Do not resume breadth-first
stage ports before P1.5 closes.

## Milestone state

- D1: the planner/allocator liveness contract is implemented. D0058 exercises
  it across a real unsupported-stage spill/resume boundary.
- D2: only the first cardinality-preserving, descriptor-declared fusion slice
  is implemented. The next slice must extend this architecture rather than add
  a stage-local round trip.
- D3: implemented for current pipeline classes with fixed, benchmark-selected
  two-lane defaults. D0060 proves natural multi-tile lane reuse.
- D4: the frozen calibration matrix remains 52/52 and E5 is satisfied for that
  matrix, but D4 remains open. The generic boundary executor deliberately
  reports that its selected device calibration does not yet match the executor
  compute residual.
- V4/E2: satisfied by D0059 with planned and observed spill/upload crossings.
- V5/E3: satisfied by D0060 for the generic resident point-program machinery.
- V7: satisfied; the small negative control selects host.
- Still open: completion of V1, V2, V3, V6, E1, E4, E6, E7, B1, and B2, plus
  D4 closure. Shared-index neighborhood and kNN tiling are not qualified by
  D0060.

P1.5 remains open. Production defaults remain unchanged/off for the diagnostic
`pdg resident` path, and no new automatic-selection or public GPU-native
coverage claim follows from D0060.

## D0060 result

The V5 process uses the hash-pinned local fixture:

- Path: `build/bench-data/download-3101-nosrs.las`
- SHA-256: `2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`
- Size: 790,953,999 bytes
- Points: 21,970,934

It runs two assign/ferry/expression regions around seeded
`filters.randomize`, using a lower-only 256-MiB validation budget. Reported
facts were:

- hypothetical untiled device working set: 1,757,674,720 bytes
- bounded peak: 20,971,520 bytes
- fixed tile capacity: 131,072 points
- tiles: 168
- configured/active lanes: 2/2
- lane reuses: 166
- output SHA-256:
  `d1788a838a2518147534fc4d89419b555f0e719e9eebdf73ce66496ab7431870`

The complete LAS, stdout, stderr, and exit status matched pinned PDAL
standard-mode execution exactly. Two physical runs completed in 79.11 and
79.40 seconds. These are validation timings, not B1/B2 benchmark evidence, so
`BENCHMARKS.md` was intentionally not changed.

`PDG_TEST_RESIDENT_VRAM_BUDGET_BYTES` is a hidden test control. It is accepted
only after direct-executor decline and successful all-region rewrite-envelope
validation, may only lower the normal budget, and must remain ignored by the
direct calibrated path. Invalid values must fail before output replacement.

## Validation already completed

- Host focused lane: 29/29.
- Physical CUDA focused lane: 32/32, including the three resident context
  tests.
- Leak-disabled ASan/UBSan lane: 40/40.
- Compute Sanitizer memcheck, initcheck, racecheck, and synccheck: clean for
  all three resident context tests.
- Frozen placement audit: 52/52.
- V4 mixed-boundary exact process: clean, 78.10 seconds.
- V5 natural over-budget exact process: clean twice, 79.11 and 79.40 seconds.
- Direct exact control: clean, 10.55 seconds; it ignored an intentionally
  invalid generic-only budget override.
- V7 host negative control: clean, 0.67 seconds.
- Final post-test checks: Python byte-compilation, C++ formatting validation,
  and `git diff --check` all clean.

The final post-V5 edits only strengthened Python assertions for
`selected_device_calibration_matches_executor == false` and
`rewrite_executable == true`, removed inherited scheduler test knobs, and
updated documentation. Product code was unchanged after the two physical V5
runs.

## Resume recipe

1. Confirm the branch tip and a clean worktree:

   ```sh
   git switch p1.5/v5-tiled-residency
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

3. If revalidation is needed, run one heavy lane at a time. The physical V5
   gate can be reproduced with:

   ```sh
   PDG_LOCAL_LAS_FILE="$PWD/build/bench-data/download-3101-nosrs.las" \
   PDG_LOCAL_LAS_SHA256=2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9 \
   ctest --test-dir build/pdg-cuda-release \
     -R '^pdg_resident_placement_v5_gpu$' --output-on-failure
   ```

   The same CTest binary registers `v7`, `v4`, `v5`, and `direct` process
   gates. They are serialized, have resource guards, and skip with code 77 if
   the required physical fixture/profile is unavailable.

4. Start the next test-first branch, suggested name:
   `p1.5/v1-resident-expression`.

5. Complete V1's cardinality-changing expression case through the resident
   interface. The test must first capture the pinned PDAL oracle and prove
   `where`/`where_merge`, cardinality, ordering, and deterministic-mode fusion
   legality from descriptors. Do not introduce planner stage-name case
   analysis or an avoidable host round trip. Keep V7 and the direct terminal
   bridge as controls.

6. After V1, proceed to the resident shared-index work for V2/V3, then V6
   dirty-index rebuild accounting. Profile and record B1/B2 only when their
   acceptance definitions can be met; standalone round-trip data remains D4
   calibration only.

## Known guardrails and traps

- The generic executor's executor-declared boundary facts and lane-aware VRAM
  estimate must remain distinct from the frozen direct-LAS calibration.
- `untiled_device_bytes` is diagnostic; bounded active-lane peak memory still
  determines placement.
- The V5 untiled oracle is pinned PDAL standard-mode whole-view execution, not
  an additional whole-view CUDA allocation. This was intentional to avoid a
  risky duplicate 1.76-GB pinned/device allocation.
- D0060 closes generic point-program tiling only. Do not infer
  approximatecoplanar, shared-neighborhood, or LOF residency from it.
- Do not update placement coefficients or bless outputs without the evidence
  required by `spec.md` and `DECISIONS.md`.
- Keep the large fixture local and hash-registered. Never commit, upload,
  rename, or modify it.
- Preserve the one-heavy-lane rule, CUDA `-j1`, ordinary host `-j2` maximum,
  8-GiB `MemAvailable` floor, and bounded temporary outputs.
- No Vast.ai budget has been spent for this slice.
