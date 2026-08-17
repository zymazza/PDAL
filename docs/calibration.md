# Local placement calibration (`pdg calibrate`)

Status: shipped in D0277/B0277. Governing text: `spec.md` D4 and
`DECISIONS.md` D0277; this page is operational.

## Why it exists

Automatic device selection in `pdg pipeline` is a *performance* promise on
top of the exactness promise: a stage runs on the GPU only where a same-machine
measurement showed the complete process finishes sooner. The shipped build
carries exactly one such measurement — the embedded SM-89 profile
(`sm89-2026-08-07-pre-p1.5-matrix`, RTX 4090 / driver 610.43.03 / CUDA 13.3,
evidence in `test/data/pdg/placement-calibration-sm89.json`). Every other
machine therefore fails closed to the host path, even when it has a capable
GPU (B0275: forcing the hybrid on a rented RTX 4090 with another driver took
r6 from 2.7x to 11.2x, but nothing selected it by default).

`pdg calibrate` closes that gap without weakening the promise: it re-measures
the same calibration cases on the machine it runs on, with the same fitting
procedure that produced the embedded profile, and writes a profile keyed to
that exact machine. Nothing runs it implicitly; the runtime never times, fits,
or tunes anything.

## What it does

1. Identity. Reads the machine key: CUDA device 0 name, compute capability,
   NVIDIA kernel driver version, the CUDA toolkit the build was compiled with,
   the CPU model name, the logical CPU count, and the `pdg` version.
2. Reference check. If the embedded profile applies to this machine it says
   so and exits (use `--force` to write a local profile anyway).
3. Fixtures. Writes a deterministic synthetic lidar-like cloud (LAS 1.4,
   record format 7, 36-byte records, scan-ordered strips over a rolling
   terrain with a vegetation fraction, `pdg::SyntheticCloudGenerator`) at each
   requested size, or takes head subsets of `--input FILE` via the sibling
   `pdal translate --readers.las.count`.
4. Planner-owned coefficients. Measures CUDA cold start (fresh process),
   pageable host↔device transfer rates, kernel-launch+synchronize latency, and
   the shared kNN index build cost per persistent byte. The LAS packing rate
   is inherited from the reference profile (no independent probe yet); the
   residual fit absorbs it for every measured shape and the profile records
   the provenance.
5. Cases. For each placement model in the embedded plan (the shared
   neighborhood family — `normal`, `covariancefeatures`,
   `normal-covariancefeatures-compose`, `eigenvalues`, `eigen-family-compose`,
   `lof`, `nndistance`, `estimaterank`, `optimalneighborhood`,
   `rank-optimal-compose`, `neighborclassifier`, `approximatecoplanar`,
   `radiusassign` — plus `fused-point-program` and `simple-ferry`) and each
   size, it runs alternating pairs: the host path (`pdal pipeline`, the fork's
   host build beside the engine) and the device path (`pdg-engine resident`
   under `PDG_CALIBRATION_FORCE_DEVICE_PLACEMENT=1`, which prices every stage
   as a device win so the planner's device executor runs before any local
   profile exists). Complete-process wall clock, medians, and the two outputs
   byte-compared (only the LAS header creation day/year is masked).
6. Fit. For each model, residual = (device − host) seconds − the planner's
   own device terms for that shape (`makePlacementCalibrationRequest` +
   `evaluatePlacement` with the local coefficients), fitted by the audit's
   ordinary least squares and split by sign into host/device fixed and
   per-point terms (`fitPlacementResidualModel`, shared with
   `pdg_placement_audit --suggest-models`). Envelope: minimum device points =
   the smallest measured size where the device won; maximum = the largest
   measured size (fail closed above it). A model whose device path never won,
   or whose outputs ever differed, is not written (host). `--append` reuses
   an existing profile's coefficients, keeps its other models, and refits an
   appended model over every size ever measured for it (the prior
   measurements travel in the profile's evidence), so envelopes only grow.
7. Profile. Writes `pdg-local-placement-profile-v1` JSON with the machine
   key, coefficients, stage models, a per-model summary, and the raw evidence
   (all timings, byte-exactness, probes, cgroup CPU quota if visible).

## Where the profile lives and how it is used

`$PDG_PROFILE_PATH`, else `${XDG_CONFIG_HOME:-~/.config}/pdg/placement-profile.json`.
The previous file is kept as `.previous`.

At runtime `placementCalibrationFor` consults, in order: the embedded
reference profile; the calibration override (explicit `resident` command only —
the automatic route declines while it is set); the local profile if and only if
its machine key equals the current machine key in every field. A different
GPU, driver, CUDA build, CPU, core count, or `pdg` version makes the file
inert (`pdg calibrate --status` reports `machine-mismatch` and why).

Automatic admission keeps every structural gate it had: the local profile
supplies coefficients and envelopes; it does not widen shapes. In particular
`normal`+`covariancefeatures` with `extra_dims=all` remains admitted only at the
one measured 1M-point LAZ layout, as on the reference machine (its publication
cost was never part of the compose model).

Default-mode outputs remain byte-identical to the pinned oracle whatever the
profile says: the profile only chooses between two exact executors.

## Commands and environment

```
pdg calibrate --status              # machine key, embedded/local profile status
pdg calibrate                       # 250K/1M/4M points, 3 pairs each, 15 models
pdg calibrate --quick               # 250K/1M, one pair each
pdg calibrate --input tile.laz --points 250000,1000000,4000000
pdg calibrate --models lof,normal-covariancefeatures-compose --repeats 5
pdg calibrate --dry-run --force     # print the plan
pdg doctor                          # shows placement_profile / local_profile
```

| Variable | Effect |
| --- | --- |
| `PDG_PROFILE_PATH` | profile file to read and write (also forces the launcher onto the engine route, as every `PDG_*` name does; the default file location needs no variable) |
| `PDG_DISABLE_LOCAL_PROFILE` | never load a local profile |
| `PDG_CALIBRATION_FORCE_DEVICE_PLACEMENT` | calibration override for explicit `resident` runs; the automatic `pipeline` route declines under it |
| `PDG_TEST_IGNORE_BUILTIN_PLACEMENT_PROFILE` | test hook: hide the embedded profile so the local path can be exercised on the reference machine |

Benchmark reports from `scripts/pdg/benchmark_reference.py` record the
candidate's `calibrate --status` under `environment.candidate_placement_profile`.

## Tests

- `tests/unit/local_profile_test.cpp`: schema round trip and rejection,
  lookup statuses, embedded-key precedence, override scoping, residual fit,
  synthetic cloud determinism and LAS layout.
- `tests/differential/calibrate_test.py`
  (`pdg_calibrate_local_profile_cuda_exact`): status/dry-run write nothing;
  the reference machine declines without `--force`; a quick calibration
  admits byte-exact device wins; the profile enables the automatic
  normal/covariance resident route (proof gate), a missing or mismatched
  profile and the calibration override all fail closed (124); default output
  with the profile equals the host output and the pinned oracle.

## Limits (v1)

- Calibrated models: the shared-neighborhood family and the two point-program
  models above. Direct whole-view executors (sort/skewness/HAG/radius/outlier
  direct compositions) stay uncalibrated on non-reference machines.
- The synthetic cloud is a stand-in for real data; `--input` with the user's
  own tiles is the recommended way to calibrate for a workload.
- Single device (CUDA ordinal 0); a machine profile is one GPU + one host.
- The resident executor's own preflight still applies after placement. Since
  D0278 it follows the file for extra-bytes dimensions whose declared type
  differs from PDAL's standard dimension of the same name (AHN4 tiles carry
  `Deviation` as uint16 and `Amplitude`/`Reflectance` as double where the
  standard table says otherwise), exactly as stock PDAL does, provided no
  planned device stage reads or writes that dimension; a dimension a device
  stage computes on keeps the refusal ("resident PointView dimension type
  differs from PDG for a device-computed dimension: NAME") and the graph runs
  on the host, byte-identical as always.
