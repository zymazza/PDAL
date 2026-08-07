# Benchmarks

This log is append-only. Do not enter estimates or targets as measurements.
Every result must include the PDG and upstream commit SHAs, exact/fast mode,
build type and flags, machine/CPU/GPU/storage/toolkit/driver details, input hash
and point count, pipeline hash, warm/cold-cache state, sample count, median,
p5/p95, output hashes, and links or paths to raw profile artifacts.

## B0001 — Exact host LAS 1.4 format-7 translation

- Recorded: 2026-08-06 13:15:38 UTC
- PDG commit: `db02727664ced19697873e456ebb8c7db0f9398f` (clean tree)
- Oracle commit: `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
  (PDAL 2.10.0)
- Mode/build: exact, Release, GCC 16.1.1, `-O3 -DNDEBUG`, CUDA disabled
- Machine: AMD Ryzen 9 7900, 24 logical/allowed CPUs, 64 GB RAM, NVMe/ext4,
  Linux 7.1.3; CPU governor `powersave`; no runtime-visible GPU
- Input: LAS 1.4 format 7, 21,970,934 points, 790,953,999 bytes, SHA-256
  `2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`
- Pipeline SHA-256:
  `0db1f2d47dd1f366f40bfa6d3e46c88f790e327cf0ef4f2faa6f91f270c2a3ac`
- Protocol: two warmups per executable, ten measured samples each, alternating
  oracle/candidate order, warm page cache with no explicit eviction

| Executable | Median | p5 | p95 | GB/s | M points/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| Pinned PDAL | 5.542197 s | 5.495210 s | 5.582706 s | 0.1427 | 3.9643 |
| PDG host | 0.341538 s | 0.331896 s | 0.360635 s | 2.3159 | 64.3294 |

Median speedup: **16.227x**. Every warmup and measured artifact had size
790,953,999 and SHA-256
`b464862ea7df33993f7c6581cf85ce7e0cbbe45b7f26548f62a51265ac7bd558`.
The runner also required identical status, stdout, and stderr. Candidate and
oracle binary hashes are recorded in the raw report at
`build/benchmarks/host-las-22m-release-db0272766.json`.

This is a host-native vertical-slice result and makes no GPU performance claim.

The targets in `spec.md` remain planning targets until reproduced on the RTX
4090 reference runner. This development session exposes CUDA 13.3 compilation
but no usable NVIDIA driver, so it cannot produce valid GPU performance data.

## B0002 — Exact mapped canonical LAS 1.4 format-7 translation

- Recorded: 2026-08-06 13:39:25 UTC
- PDG commit: `90e18d976a4a4fe29c5bf44eb7cf26c466555399` (clean tree)
- Oracle commit: `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
  (PDAL 2.10.0)
- Mode/build: exact, Release, GCC 16.1.1, `-O3 -DNDEBUG`, CUDA disabled
- Machine: AMD Ryzen 9 7900, 24 logical/allowed CPUs, 64 GB RAM, NVMe/ext4,
  Linux 7.1.3; CPU governor `powersave`; no runtime-visible GPU
- Input: LAS 1.4 format 7, 21,970,934 points, 790,953,999 bytes, SHA-256
  `2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`
- Pipeline SHA-256:
  `0db1f2d47dd1f366f40bfa6d3e46c88f790e327cf0ef4f2faa6f91f270c2a3ac`
- Protocol: two warmups per executable, ten measured samples each, alternating
  oracle/candidate order, warm page cache with no explicit eviction

| Executable | Median | p5 | p95 | GB/s | M points/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| Pinned PDAL | 5.540547 s | 5.529131 s | 5.663352 s | 0.1428 | 3.9655 |
| PDG mapped host | 0.140319 s | 0.134090 s | 0.149966 s | 5.6368 | 156.5787 |

Median speedup: **39.485x**. Every warmup and measured artifact had size
790,953,999 and SHA-256
`b464862ea7df33993f7c6581cf85ce7e0cbbe45b7f26548f62a51265ac7bd558`.
The runner also required identical status, stdout, and stderr. Candidate binary
SHA-256 was
`9bd940598acf5cf616422e1e78cdc92da5c0235e1926501b7c47f375aec0d69d`;
the raw report is
`build/benchmarks/host-las-22m-mapped-90e18d976.json`.

This checkpoint maps input and output, specializes already-canonical modern
records, and uses the measured five-worker default. It supersedes B0001 as the
current host implementation measurement while preserving B0001 as history. It
makes no GPU performance claim.

## B0003 — Exact host LAS `filters.ferry` pipeline

- Recorded: 2026-08-06 14:34:22 UTC
- PDG commit: `3f43faa7e89c0b701ce7a2fc05339d5866c55e13` (clean tree)
- Oracle commit: `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
  (PDAL 2.10.0)
- Mode/build: exact, Release, GCC 16.1.1, `-O3 -DNDEBUG`, CUDA disabled
- Machine: AMD Ryzen 9 7900, 24 logical/allowed CPUs, 64 GB RAM, NVMe/ext4,
  Linux 7.1.3; CPU governor `powersave`; no runtime-visible GPU
- Input: LAS 1.4 format 7, 21,970,934 points, 790,953,999 bytes, SHA-256
  `2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`
- Pipeline: `Intensity=>PointSourceId`; normalized SHA-256
  `b1cec081e13b7cbcacdb32ae2ccdd220a27f1e013b5b2708389e41c732a6b967`;
  template SHA-256
  `650a92031276f2ab00d0844798c2e726c19b437ad33a2fa74ba53e27e4ad8019`
- Protocol: two warmups per executable, ten measured samples each, alternating
  oracle/candidate order, warm page cache with no explicit eviction

| Executable | Median | p5 | p95 | GB/s | M points/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| Pinned PDAL | 5.864014 s | 5.837422 s | 6.024217 s | 0.1349 | 3.7467 |
| PDG mapped host ferry | 0.343167 s | 0.328228 s | 0.361539 s | 2.3049 | 64.0241 |

Median speedup: **17.088x**. Every warmup and measured artifact had size
790,953,999 and SHA-256
`f8a7c0cd2aeba64a117ab2577779b38e0785748bd48a732274167d3eed66cedc`.
The runner also required identical status, stdout, and stderr. Candidate binary
SHA-256 was
`91acf7b7245deab3094dd864b76182dcb805cba442fc40198cade9db1015f53d`;
oracle binary SHA-256 was
`11daa7678c67f77c7aa43903ccabcec2d08442832af8ee6693de082458ca60d8`.
The raw report is
`build/benchmarks/host-las-22m-ferry-3f43faa7e.json`.

This measures the complete default reader/ferry/writer process, including
pipeline parsing, canonical translation, the ordered dimension copy, header
summary handling, and publication. It is a host result and makes no GPU
performance claim.

## B0004 — Exact fused host LAS assign/ferry point program

- Recorded: 2026-08-06 15:19:08 UTC
- PDG commit: `ae49f86f38c9643c40cf22afee89c84390dd4c63`
  (clean tree)
- Oracle commit: `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
  (PDAL 2.10.0)
- Mode/build: exact, Release, GCC 16.1.1, `-O3 -DNDEBUG`, CUDA disabled
- Machine: AMD Ryzen 9 7900, 24 logical/allowed CPUs, 64 GB RAM, NVMe/ext4,
  Linux 7.1.3; CPU governor `powersave`; CUDA toolkit 13.3. The installed
  GeForce RTX 4090 and driver 610.43.03 were confirmed immediately before the
  trial but were masked from and unused by this host-only benchmark.
- Input: LAS 1.4 format 7, 21,970,934 points, 790,953,999 bytes, SHA-256
  `2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`
- Pipeline: `assign(Scratch, Classification) -> ferry(Classification=>UserData)
  -> assign(PointSourceId, ReturnNumber)`; normalized SHA-256
  `1be50fff19e47dffdbc98cb079115ce8f04ff6c0908932881f5f9b007775d998`;
  template SHA-256
  `df2e2418b069bae967fbbfef517e8706d3c36c3d20a3ff0fd65cbae33c2dccc9`
- Protocol: two warmups per executable, ten measured samples each, alternating
  oracle/candidate order, warm page cache with no explicit eviction

| Executable | Median | p5 | p95 | GB/s | M points/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| Pinned PDAL | 8.561544 s | 8.521377 s | 8.764694 s | 0.0924 | 2.5662 |
| PDG mapped host fused VM | 0.775411 s | 0.761737 s | 0.823678 s | 1.0200 | 28.3346 |

Median speedup: **11.041x**. Every warmup and measured artifact had size
790,953,999 and SHA-256
`361ee2ef2e586430eb4ffa0ad4ab2c149e95b1a307c199f75047e4560bab72ef`.
The runner also required identical status, stdout, and stderr. Candidate binary
SHA-256 was
`06250400a4a6bc2d9e8065164916cbdecc176f977f21bcc390d4a9e46f5f8a8f`;
oracle binary SHA-256 was
`11daa7678c67f77c7aa43903ccabcec2d08442832af8ee6693de082458ca60d8`.
The raw report is
`build/benchmarks/host-las-22m-assign-ferry-fused-ae49f86f3.json`.

This measures the complete five-stage process. PDG lowers all four pointwise
operations into one ordered logical-value batch pass; pinned PDAL executes the
three filters independently. It is a host-native result and does not claim GPU
speed. Device-resident VM throughput and transfer break-even remain separate
profile gates.

## B0005 — Exact automatically selected CUDA assign/ferry point program

- Recorded: 2026-08-06 16:33:39 UTC
- PDG commit: `11a90bef99f156949c4c1c73c25019cbf7019be1`
  (clean tree)
- Oracle commit: `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
  (PDAL 2.10.0)
- Mode/build: exact, Release, GCC 16.1.1 and CUDA 13.3,
  `-O3 -DNDEBUG`; real SM 8.9 code
- Machine: AMD Ryzen 9 7900, 24 logical/allowed CPUs, 64 GB RAM, NVMe/ext4,
  Linux 7.1.3; CPU governor `powersave`; NVIDIA GeForce RTX 4090, 24,564 MiB,
  driver 610.43.03
- Input: LAS 1.4 format 7, 21,970,934 points, 790,953,999 bytes, SHA-256
  `2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`
- Pipeline: `assign(Scratch, Classification) -> ferry(Classification=>UserData)
  -> assign(PointSourceId, ReturnNumber)`; normalized SHA-256
  `1be50fff19e47dffdbc98cb079115ce8f04ff6c0908932881f5f9b007775d998`;
  template SHA-256
  `df2e2418b069bae967fbbfef517e8706d3c36c3d20a3ff0fd65cbae33c2dccc9`
- Selection: option-free candidate invocation with no CUDA force or chunk-size
  environment variables. The production selector chose the exact fused CUDA
  path; it used 131,072-point chunks, two independent stream/allocation lanes,
  and a bounded asynchronous positioned-output queue.
- Protocol: two warmups per executable, ten measured samples each, alternating
  oracle/candidate order, warm page cache with no explicit eviction

| Executable | Median | p5 | p95 | GB/s | M points/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| Pinned PDAL | 8.665467 s | 8.583328 s | 8.705889 s | 0.0913 | 2.5355 |
| PDG automatic CUDA | 0.460080 s | 0.411379 s | 0.541959 s | 1.7192 | 47.7546 |

Median speedup: **18.835x**. Every warmup and measured artifact had size
790,953,999 and SHA-256
`361ee2ef2e586430eb4ffa0ad4ab2c149e95b1a307c199f75047e4560bab72ef`.
The runner also required identical status, stdout, and stderr. Candidate binary
SHA-256 was
`2d5d652a3acc5b7f5886d8a96cd7e8d9b4c511d0daacfd973b33c843df4c7ba9`;
oracle binary SHA-256 was
`7096f614005b26488871a9db2f60b52499e812e6bca2cccfa95c1c7b90d653b9`.
The raw report is
`build/benchmarks/gpu-las-22m-assign-ferry-fused-11a90bef9.json`.

The automatic threshold came from same-machine, pre-commit selector trials at
head `0e31fd1a9` and working-tree snapshot
`66f27b4edf3555cdf121868085e48734a2dc51694c8d70f025d66c4ff94ab8cc`.
Those decision-only trials used one warmup and five measured samples per side
and the synchronous streamed writer that preceded the final asynchronous
queue:

| Points | PDG host | Forced CUDA | CUDA/host speedup |
| ---: | ---: | ---: | ---: |
| 1,000,000 | 0.046080 s | 0.274787 s | 0.168x |
| 4,000,000 | 0.154322 s | 0.301903 s | 0.511x |
| 8,000,000 | 0.294565 s | 0.353811 s | 0.833x |
| 12,000,000 | 0.429354 s | 0.419536 s | 1.023x |
| 16,000,000 | 0.570192 s | 0.476977 s | 1.195x |
| 21,970,934 | 0.750135 s | 0.525517 s | 1.427x |

The raw tuning reports are
`build/benchmarks/gpu-host-streamed-break-even-{1m,4000000,8000000,12000000,16000000}-dirty.json`
and `build/benchmarks/gpu-host-streamed-full-dirty.json`. A separate full-size
simple-ferry trial (`gpu-host-break-even-simple-ferry-full-dirty.json`, snapshot
`fc5e9044776aef46da368eee12f4a4a7d9e5e9c70b259157a0cf985be9718121`)
was slower on CUDA: 0.594810 s versus 0.323497 s, or 0.544x. The production
selector therefore uses a conservative 16-million-point threshold and also
requires the measured assignment/instruction density; simple translation and
simple ferry remain on the faster exact host path.

Nsight Systems 2026.1.3 profile
`build/profiles/gpu-point-program-11a90bef9.nsys-rep` (SHA-256
`04ccd5b92ca8168465ef214f415cd9ba7ce8a55e4c1627b2c239a22ba6488c2b`)
records a 221.945 ms fused NVTX range. Across 168 chunks, GPU kernels total
43.220 ms: translation 25.702 ms, exact return recount 11.118 ms, assign VM
3.707 ms, pack 2.183 ms, and decode 0.510 ms. Transfers total 30.729 ms H2D
and 36.049 ms D2H; positioned writes total 220.374 ms, identifying output I/O
and first-use pinned allocation rather than the VM kernel as the remaining
end-to-end limit. The profiled, real-time CUDA output and a same-day pinned
PDAL run were byte-identical at SHA-256
`f1b2ccbb699dc9eeb794adba755600774a05354c62d31668693f2cb389381fa1`.
Hardware performance counters were unavailable to Nsight Compute under the
driver's profiling policy, so this entry makes no roofline-percentage claim.

## Unaccepted diagnostic — exact host `filters.stats` replacement

- Recorded: 2026-08-07 02:42:59 UTC
- Working tree: dirty development snapshot; not eligible for a numbered
  benchmark checkpoint
- Mode/build: exact, Release, GCC 16.1.1, `-O3 -DNDEBUG`, CUDA disabled
- Input: LAS 1.4 format 6, 21,970,934 points, 659,129,493 bytes, SHA-256
  `d4f2392d40d311ef478329fd844f6d8a3572eb96f40ba81bbcb6201ae19fa16e`
- Pipeline: basic stats for X, Y, Z, Intensity, Classification, and GpsTime
- Protocol: one warmup and three alternating measured samples per executable;
  warm cache, CPU governor `powersave`

| Executable | Median | p5 | p95 | M points/s |
| --- | ---: | ---: | ---: | ---: |
| Pinned PDAL | 5.785434 s | 5.783101 s | 5.811799 s | 3.7976 |
| PDG forced host wrapper | 6.363435 s | 6.325856 s | 6.367343 s | 3.4527 |

The forced host wrapper measured **0.909x** pinned PDAL. Every warmup and
measured output was the same 790,955,889 bytes with SHA-256
`ff14463744dbe9ddd2f1d10271d278a7e41478e254d96a0780bda9d7aa1da2fe`;
status, stdout, and stderr also matched. The raw report is
`build/benchmarks/host-stats-22m-diagnostic-dirty.json`.

This is a negative selection result, not an accepted speed claim. Automatic
host replacement is disabled; option-free execution keeps pinned PDAL for the
stats stage while qualified adjacent regions may remain native. CUDA runtime
and break-even measurements are still required on the RTX 4090.

A separate one-warmup/three-sample trial after applying that selection rule
measured option-free PDG at 5.848450 s versus its interleaved oracle at
5.823799 s, or 0.996x. All artifacts retained the same hash. This confirms the
default delegates the unqualified stage with only process-selection overhead;
the raw report is
`build/benchmarks/host-stats-22m-default-diagnostic-dirty.json`.

## Unaccepted diagnostic — exact grid/BVH G1 selection matrix

- Recorded: 2026-08-07 06:43:37 UTC
- Commit: `1b1cf8187c24c0ff7e63d0986dd959dd2b2838b4`; dirty development
  snapshot, so this is not eligible for a numbered benchmark checkpoint
- Machine: NVIDIA GeForce RTX 4090, SM 8.9, 25,280,839,680 bytes; driver
  610.43.03, CUDA runtime/toolkit 13.3
- Mode/build: exact, Release, GCC 16.1.1, `-O3 -DNDEBUG`
- Workload: deterministic synthetic uniform-ALS, clustered-TLS, and
  mixed-density point sets; `k=16`; reusable index already resident
- Protocol: two warmups and seven measured samples per backend, alternating
  grid-first and BVH-first order; medians below are CUDA-event query time

Every row first compared the complete result buffer and status buffer from the
uniform grid and Morton BVH byte-for-byte. All comparisons passed, including
ordered neighbor-dependent means and all six ordered covariance coefficients.

| Profile/query | Points | Selector | Grid median | BVH median | Measured winner |
| --- | ---: | --- | ---: | ---: | ---: |
| Uniform ALS / mean distance | 1,048,576 | grid | 55.471 ms | 1,141.179 ms | grid, 20.573x |
| Uniform ALS / covariance | 1,048,576 | grid | 56.550 ms | 1,140.486 ms | grid, 20.168x |
| Clustered TLS / mean distance | 262,144 | grid | 48.753 ms | 61.584 ms | grid, 1.263x |
| Clustered TLS / covariance | 262,144 | grid | 49.141 ms | 62.696 ms | grid, 1.276x |
| Clustered TLS / mean distance | 524,288 | Morton BVH | 239.776 ms | 158.995 ms | BVH, 1.508x |
| Clustered TLS / covariance | 524,288 | Morton BVH | 242.740 ms | 158.429 ms | BVH, 1.532x |
| Clustered TLS / mean distance | 1,048,576 | Morton BVH | 564.256 ms | 406.034 ms | BVH, 1.390x |
| Clustered TLS / covariance | 1,048,576 | Morton BVH | 563.410 ms | 408.374 ms | BVH, 1.380x |
| Mixed density / mean distance | 1,048,576 | grid | 617.267 ms | 1,251.376 ms | grid, 2.027x |
| Mixed density / covariance | 1,048,576 | grid | 617.171 ms | 1,241.313 ms | grid, 2.011x |

The original evenly spaced occupancy probe selected BVH for the 65,536-point
clustered and mixed cases even though grid was faster. It also aliases
periodically ordered sources. The corrected selector uses deterministic hashed
sample positions and selects BVH only when the sample shows broad clustering
and estimates a hot cell with at least 2,048 points. It chooses the measured
winner at every point in the table. Persistent storage at 1,048,576 points was
29,360,128 bytes for grid and 54,525,928 bytes for this power-of-two BVH; the
planner retains its conservative 76-byte/point non-power-of-two bound.

The raw reports are
`build/benchmarks/pdg-spatial-g1-{uniform-als,clustered-tls,mixed-density}-*.json`.
Their SHA-256 hashes can be regenerated with
`sha256sum build/benchmarks/pdg-spatial-g1-*.json`; the ten reports are retained
with this development build. This remains an unaccepted diagnostic because the
tree was dirty, the profiles are synthetic, and the run has no complete PDAL
process baseline. A clean-tree real-corpus and end-to-end neighborhood matrix
is still required before G1 or any stage speedup is accepted.

## Unaccepted diagnostic — exact CUDA `filters.expressionstats`

- Recorded: 2026-08-07 09:30:42 UTC
- Commit: `1b1cf8187c24c0ff7e63d0986dd959dd2b2838b4`; dirty development
  snapshot `ae892ae30fa04b1b34faad325089d0432026469c482dc1f8e48e6ee217db83f3`,
  so this is not eligible for a numbered benchmark checkpoint
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090, driver 610.43.03,
  CUDA 13.3, Release `-O3 -DNDEBUG`, NVMe/ext4, CPU governor `powersave`
- Pipeline: three expression statistics over `Classification`, `Intensity`,
  `ReturnNumber`, and `NumberOfReturns`; template SHA-256
  `99d71c707276a38a0c6e034e1d2fcadc7d18ab7330f6116233cfb2940501948f`
- Exactness protocol: frozen wall clock, alternating executable order,
  identical status/stdout/stderr, and identical output size/SHA-256 for every
  warm-up and measured artifact

The repeated crossover sample used the first 1,000,000 points of the ADKLR
ALS tile (36,002,265 bytes, SHA-256
`c7e2f2fcae85f0e5c5d2853b0af92f1bc30a5293b7e39fbb85b49094b5985b2a`),
with two warm-ups and ten measured samples per executable:

| Executable | Median | p5 | p95 | M points/s |
| --- | ---: | ---: | ---: | ---: |
| Pinned PDAL | 0.797752 s | 0.792126 s | 0.819043 s | 1.2535 |
| PDG forced CUDA | 0.633355 s | 0.611448 s | 0.651635 s | 1.5789 |
| PDG forced host | 0.779113 s | 0.775437 s | 0.786612 s | 1.2835 |

Forced CUDA is **1.260x** pinned PDAL and approximately **1.230x** the
optimized PDG host path at this size. Every artifact is 36,002,265 bytes with
SHA-256
`6b686f2dc515e68b97610f41e579e5cb6e7cd2fd586d2d563ea6f7fc91b8bf57`.
At 250,000 points, a one-shot probe measured only 0.702x pinned PDAL, so small
inputs must remain on host.

Independent larger one-shot diagnostics broaden the format and corpus check:

| Corpus | Format | Points | Pinned PDAL | Forced CUDA | Speedup |
| --- | --- | ---: | ---: | ---: | ---: |
| ADKLR ALS | LAS 1.4/6 | 21,970,934 | 15.585881 s | 6.642444 s | 2.346x |
| snow-road-twin RGB/NIR | LAS | 5,114,283 | 3.913759 s | 2.048268 s | 1.911x |
| VEIL Flatirons | LAZ | 36,772,046 | 26.275503 s | 11.062169 s | 2.375x |

The full ADKLR and VEIL outputs are respectively 790,955,889 bytes at SHA-256
`ff14463744dbe9ddd2f1d10271d278a7e41478e254d96a0780bda9d7aa1da2fe`
and 1,323,795,923 bytes at SHA-256
`2639d99d6be5d3ca24d3893a6918500f5c58e316f1fbb541f5d86edc41cd7ba4`.
Raw reports are
`build/benchmarks/expressionstats-{adklr-1m-cuda-dirty-10x,adklr-1m-host-dirty-10x,adklr-22m-cuda-dirty-trial,snow-road-5m-cuda-dirty-trial,veil-flatirons-36m-cuda-dirty-trial}.json`.

This is a positive diagnostic gate, not an accepted speed claim or production
selector threshold. A clean-tree repeated benchmark and profile remain
required. Standalone `filters.stats` and option-free `filters.info` were also
measured rather than promoted: their 21,970,934-point forced-CUDA trials were
exact but only 0.468x and 0.859x pinned PDAL, so their immediate optimization
target is plan residency/fusion, not automatic standalone GPU execution.

## Unaccepted diagnostic — exact global ordering and multi-view publication

- Recorded: 2026-08-07 09:52:45 UTC
- Commit: `1b1cf8187c24c0ff7e63d0986dd959dd2b2838b4`; dirty development
  snapshot `82ed403ffc05baed9ec83e61f753b04de31c13d52a207f5bfd3a030e01816a1b`,
  so this is not eligible for a numbered benchmark checkpoint
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090, driver 610.43.03,
  CUDA 13.3, Release `-O3 -DNDEBUG`, NVMe/ext4, CPU governor `powersave`
- Exactness: every warm-up and measured process must match status, streams,
  and the complete output artifact set. For numbered writers the runner hashes
  every logical filename/size/content tuple and a canonical manifest; missing,
  extra, renumbered, or byte-different files invalidate the report.

At 250,000 points every forced CUDA path is exact but loses once transfer,
PointView construction, and publication are included:

| Stage | Output artifacts | CUDA/PDAL |
| --- | ---: | ---: |
| Stable sort | 1 | 0.477x |
| Ordinary Morton | 1 | 0.524x |
| Groupby | 3 | 0.331x |
| Returns + merge | 1 | 0.378x |
| Divider, 17 views | 17 | 0.358x |
| Splitter | 10 | 0.355x |

At 21,970,934 points the same real ADKLR ALS tile produces this selection
matrix. The groupby, divider, and splitter manifests contain four, 17, and 49
exact output files respectively.

| Stage | Forced CUDA/PDAL | Selection outcome |
| --- | ---: | --- |
| Stable sort | 1.850x one-shot | compare against optimized host |
| Ordinary Morton | 1.936x | positive device candidate |
| Groupby | 0.913x | host standalone |
| Returns + merge | 0.982x | host standalone |
| Divider | 0.952x | host standalone |
| Splitter | 0.932x | host standalone |

Repeated sort trials reject a standalone GPU selector. With one warm-up and
five measured samples, CUDA is 5.215134 s versus its 9.429862 s oracle
(1.808x), while PDG host is 5.294636 s versus its 9.510529 s oracle (1.796x).
The approximately 0.7% CUDA edge is below a safe margin, and at 4,000,000
points ten-sample medians favor PDG host: 1.593x PDAL versus 1.375x for CUDA.
Device sort remains valuable only when a resident plan avoids the standalone
publication boundary.

Ordinary Morton is materially different. The 4,000,000-point LAS 1.4/7 prefix
is 144,002,265 bytes with SHA-256
`4d260e0ec12c3ba8370efea72ad1c3eb5b7c681cfd8b40637df9fe35749d87f5`.
One warm-up and five measured samples per executable give:

| Executable | Median | p5 | p95 | M points/s |
| --- | ---: | ---: | ---: | ---: |
| Pinned PDAL (CUDA interleave) | 2.190322 s | 2.172174 s | 2.202326 s | 1.8262 |
| PDG forced CUDA | 1.479006 s | 1.447681 s | 1.528715 s | 2.7045 |
| Pinned PDAL (host interleave) | 2.271032 s | 2.252180 s | 2.288305 s | 1.7613 |
| PDG forced host | 2.222121 s | 2.201212 s | 2.232617 s | 1.8001 |

CUDA is **1.481x** its pinned-PDAL baseline and approximately **1.50x** the
PDG host median. Every output is 144,002,265 bytes with SHA-256
`c05224b327f318d48882826d5bc781f9fd6b7687e34f727a1d4b2f7a1ad08deb`.
A 1,000,000-point one-shot trial is only 1.052x PDAL, so a release selector
must retain a conservative size margin.

Independent exact one-shot Morton trials corroborate the device result:

| Corpus/mode | Points | CUDA/PDAL | PDG host/PDAL where measured |
| --- | ---: | ---: | ---: |
| ADKLR ordinary LAS | 21,970,934 | 1.936x | 0.961x |
| snow-road-twin ordinary LAS | 5,114,283 | 1.578x | — |
| VEIL ordinary LAZ | 36,772,046 | 2.032x | — |
| ADKLR reverse LAS | 4,000,000 | 1.682x | 0.997x |

Raw reports are retained as
`build/benchmarks/{sort,morton,groupby,returns,divider,splitter}-adklr-*-dirty-*.json`
plus `morton-{reverse-adklr-4m,snow-road-5m,veil-flatirons-36m}-cuda-dirty-trial.json`.
This remains diagnostic evidence because the tree is dirty and no accepted
profile accompanies it. Clean-tree repetition and profile evidence are still
required before an automatic Morton threshold is enabled.

## B0006 — Exact automatically selected CUDA Morton ordering

- Recorded: 2026-08-07 10:28:58 UTC
- Commit: `7b27cb1fbe5824d65f55700987e2dd35bf810c05`; clean
  `gpu-main`, pinned upstream
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090, driver 610.43.03,
  CUDA 13.3, NVMe/ext4, CPU governor `powersave`
- Mode/build: exact, option-free default selection, Release, GCC 16.1.1,
  `-O3 -DNDEBUG`
- Pipeline: LAS reader, ordinary or reverse `filters.mortonorder`, LAS writer
- Protocol: two warmups and ten measured samples per executable, alternating
  oracle/candidate order, frozen wall clock, and complete status/stdout/stderr/
  artifact comparison on every invocation

The first three ordinary rows bracket the selector rather than reporting only
its winning point. The 1,000,000-point case remains on host. Finite,
nondegenerate views select CUDA automatically from 2,000,000 points; no force
or experimental environment switch was present in these reports.

| Mode | Points | Pinned PDAL median | PDG median | PDG/PDAL | Selection |
| --- | ---: | ---: | ---: | ---: | --- |
| Ordinary | 1,000,000 | 0.594281 s | 0.604588 s | 0.983x | host |
| Ordinary | 2,000,000 | 1.129085 s | 0.904557 s | **1.248x** | automatic CUDA |
| Ordinary | 4,000,000 | 2.285770 s | 1.495717 s | **1.528x** | automatic CUDA |
| Reverse | 2,000,000 | 2.477274 s | 1.665405 s | **1.487x** | automatic CUDA |

All 96 warmup and measured process artifacts across these four reports match
their paired oracle exactly. Output SHA-256 values are
`63a37eb43a86519867d264697d08d4f4e427d7af1a8e13f3f61dbda5989d0062`
at 1,000,000 ordinary points,
`19b75c3d0fa816d839a92355d7998553962ad9cd082964de0a9c266a40b697de`
at 2,000,000 ordinary points,
`c05224b327f318d48882826d5bc781f9fd6b7687e34f727a1d4b2f7a1ad08deb`
at 4,000,000 ordinary points, and
`f9e50166860bf369dca8c89d3cdb4075e067a5fdb88b883cdfd4833e12cca4fa`
at 2,000,000 reverse points.

An option-free Nsight Systems 2026.1.3 trace at the 2,000,000-point threshold
contains the Morton key kernel, permutation initialization/gather, and eight
CUB radix passes. Their total GPU kernel time is 0.429731 ms. GPU memory
operations total 2.746905 ms: two H2D copies take 1.866961 ms, one D2H copy
takes 0.857320 ms, and D2D/memset operations take 0.022624 ms. Lazy CUDA
stream/context creation takes 87.156854 ms, demonstrating that the accepted
process result includes startup rather than hiding it. The remaining process
time is host gather, PointView permutation/publication, LAS I/O, and framework
overhead. The same clean option-free path reports zero errors under Compute
Sanitizer memcheck; the shared Morton/ordering primitive remains clean under
memcheck, initcheck, racecheck, and synccheck.

Raw report SHA-256 values are:

- `b5bfd614cae1a5ceab3f7ec751a065beefa5a675564f9bc4fcd40a0fd9900f6e`
  — `morton-adklr-1m-default-clean-7b27cb1fb-10x.json`
- `a1ae662429f75b4045f9d68ea6b4541e6f8f16234cb25ca116269ebfe59ab0c7`
  — `morton-adklr-2m-default-clean-7b27cb1fb-10x.json`
- `94050b97b4413440f38599e5d3780ccfc23c787842a03e386173ce0fb6f0348b`
  — `morton-reverse-adklr-2m-default-clean-7b27cb1fb-10x.json`
- `648b0eb875fe23b380928fa80ffa19c0cdb9ade5435d2a087451fbb5f7933b1c`
  — `morton-adklr-4m-default-clean-7b27cb1fb-10x.json`

The retained profile is
`build/profiles/morton-2m-automatic-clean-7b27cb1fb.nsys-rep` at SHA-256
`a55df505027a415abd1fe750377dd777d1c27ad6ede8421a080c80d626b7dc5d`.
D0041 accepts the threshold while preserving exact-envelope, disable,
device-availability, and recoverable host fallbacks. This benchmark qualifies
one additional catalog stage; it is not a claim that the remaining PDAL
catalog is complete.

## B0007 — Exact work-aware automatic CUDA expression statistics

- Recorded: 2026-08-07 11:27:31 UTC
- Commit: `4c0ecd490dd7536eed37432e0def72827b5babf5`; clean
  `gpu-main`, pinned upstream
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090, driver 610.43.03,
  CUDA 13.3, NVMe/ext4, CPU governor `powersave`
- Mode/build: exact, option-free default selection, Release, GCC 16.1.1,
  `-O3 -DNDEBUG`
- Pipeline: LAS reader, `filters.expressionstats`, LAS writer
- Protocol: two warmups followed by alternating oracle/candidate order,
  frozen wall clock, and complete status/stdout/stderr/artifact comparison on
  every invocation

The selector is calibrated by both point count and expression count. The
accepted boundary uses the cheapest supported predicates so that a favorable
expression cannot hide CUDA startup, transfer, selection, radix, or
publication costs. One expression selects CUDA from 16,000,000 points, two
from 4,000,000, and three or more from 2,000,000. The corresponding
just-below-boundary cases remain on the host without initializing CUDA.

| Expressions | Points | Pinned PDAL median | PDG median | PDG/PDAL | Selection | Samples |
| ---: | ---: | ---: | ---: | ---: | --- | ---: |
| 3 | 1,000,000 | 0.644396 s | 0.658962 s | 0.978x | host control | 5 |
| 3 | 2,000,000 | 1.224534 s | 0.870345 s | **1.407x** | automatic CUDA | 10 |
| 2 | 2,000,000 | 1.005395 s | 1.020060 s | 0.986x | host control | 5 |
| 2 | 4,000,000 | 1.931845 s | 1.406169 s | **1.374x** | automatic CUDA | 10 |
| 1 | 8,000,000 | 2.937602 s | 2.947843 s | 0.997x | host control | 5 |
| 1 | 16,000,000 | 5.782203 s | 4.576892 s | **1.263x** | automatic CUDA | 10 |

All 114 warmup and measured process artifacts across the six reports match
their paired oracle exactly. Output SHA-256 values are
`6b686f2dc515e68b97610f41e579e5cb6e7cd2fd586d2d563ea6f7fc91b8bf57`
at 1,000,000 points,
`c727389a48b6a3f45dc0b1ec2ee84885913b6d43addb3f2be168b933701f9455`
at 2,000,000,
`894e6dc36d4d0bdcd621eb1c2a720f5506acf6162c86c8ceea7902cbcc7cf7ce`
at 4,000,000,
`5c5e121eb4d2fab38b9b8095c1775f8ddb1a5ed6f5708226e617fae6842e844e`
at 8,000,000, and
`a8781892e7b9336f4d1a7a5b51f9ac8ace26375302f48290d41595464fc56910`
at 16,000,000.

An option-free Nsight Systems 2026.1.3 trace at the 2,000,000-point,
three-expression boundary proves that normal selection executes 16 batches
and 48 predicate/histogram launches. All 1,008 recorded kernels total
3.688035 ms. GPU memory operations total 3.166497 ms: H2D copies take
2.478240 ms, memset takes 0.484385 ms, and D2H copies take 0.203872 ms. The
profile also exposes the next residency target: 64 `cudaHostAlloc` calls take
113.558469 ms and their matching frees take 17.702245 ms. Persistent pinned
and device allocation pools, plus reuse of already-resident columns, therefore
have more leverage than another predicate specialization. The same automatic
boundary reports zero errors under Compute Sanitizer memcheck; the forced
property and process lanes remain clean under all four Compute Sanitizer
tools.

Raw report SHA-256 values are:

- `63202781550cbb6cb8d3e70f7c15fccfee009ca80b60952147886f09d244009d`
  — `expressionstats-triple-simple-adklr-2m-auto-clean-4c0ecd490-10x.json`
- `fbe590615b2c89732afd454c5e5f73138c467624e8db76bf63f45d1a50c51611`
  — `expressionstats-double-simple-adklr-4m-auto-clean-4c0ecd490-10x.json`
- `11f03504d1e40b11bca4ff48c991c946e9917de9eb6aef29baf93b124f8ba7c1`
  — `expressionstats-single-adklr-16m-auto-clean-4c0ecd490-10x.json`
- `0111953dca88ade79cc8712b4302b1344ff8c5ec1a5e6ef29067f6630a0b79c9`
  — `expressionstats-triple-simple-adklr-1m-host-control-clean-4c0ecd490-5x.json`
- `01ffd5d331e8e1700b59e9b7ac9758ee3f65525dafc6ac544cd7db11a24fd479`
  — `expressionstats-double-simple-adklr-2m-host-control-clean-4c0ecd490-5x.json`
- `16859624009c7c37c83b067e487b82e13a9bfae161d38b9db61d6837548924cf`
  — `expressionstats-single-adklr-8m-host-control-clean-4c0ecd490-5x.json`

The retained profile is
`build/profiles/expressionstats-auto-2m-clean-4c0ecd490.nsys-rep` at SHA-256
`a2ffd2b30aa601631381e97e0c9832fa3e3a017580ef79f8c1f1e4785d91c5f4`.
D0043 accepts the work curve while preserving the exact runtime envelope,
cardinality guards, explicit disable, unavailable-device, and transactional
host fallbacks. This is the seventh automatically GPU-qualified filter, not a
catalog-completion claim.

## B0008 — Persistent-workspace automatic CUDA expression statistics

- Recorded: 2026-08-07 12:09:00 UTC
- Commits: workspace implementation `9cb5da9920d85d9042c21180a86d520f239cdfb4`
  and selector calibration `d70ae78b5034b5b160e7d278edc79433f058487e`;
  both clean `gpu-main`, pinned upstream
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090, driver 610.43.03,
  CUDA 13.3, NVMe/ext4, CPU governor `powersave`
- Mode/build: exact, option-free default selection, Release, GCC 16.1.1,
  `-O3 -DNDEBUG`
- Pipeline: LAS reader, `filters.expressionstats`, LAS writer
- Protocol: two warmups followed by alternating oracle/candidate order,
  frozen wall clock, and complete status/stdout/stderr/artifact comparison on
  every invocation

The persistent stage workspace owns one pinned `PointBatch` and one device
`PointBatch` at the maximum batch capacity, reusing them until `prepare` sees
a new dimension registry. The final calibration again uses the cheapest
supported predicates. It lowers automatic selection to 4,000,000 points for
one expression, 2,000,000 for two, and 1,000,000 for three or more; each
just-below-boundary control remains host-selected without CUDA initialization.

| Expressions | Points | Pinned PDAL median | PDG median | PDG/PDAL | Selection | Samples |
| ---: | ---: | ---: | ---: | ---: | --- | ---: |
| 3 | 500,000 | 0.358203 s | 0.374333 s | 0.957x | host control | 5 |
| 3 | 1,000,000 | 0.649885 s | 0.577011 s | **1.126x** | automatic CUDA | 10 |
| 2 | 1,000,000 | 0.544472 s | 0.559841 s | 0.973x | host control | 5 |
| 2 | 2,000,000 | 1.009875 s | 0.833467 s | **1.212x** | automatic CUDA | 10 |
| 1 | 2,000,000 | 0.799558 s | 0.816751 s | 0.979x | host control | 5 |
| 1 | 4,000,000 | 1.512560 s | 1.368268 s | **1.105x** | automatic CUDA | 10 |

All 114 warmup and measured process artifacts across the six final reports
match their paired oracle exactly. Output SHA-256 values are
`0ce427a57f8d15b34493ba506b9479f15ac97c49282e25b808d2e3baee974116`
at 500,000 points,
`6b686f2dc515e68b97610f41e579e5cb6e7cd2fd586d2d563ea6f7fc91b8bf57`
at 1,000,000,
`c727389a48b6a3f45dc0b1ec2ee84885913b6d43addb3f2be168b933701f9455`
at 2,000,000, and
`894e6dc36d4d0bdcd621eb1c2a720f5506acf6162c86c8ceea7902cbcc7cf7ce`
at 4,000,000. The clean workspace implementation checkpoint independently
repeats the two-million-point, three-expression case at 1.454731x (1.222759 s
pinned PDAL, 0.840540 s PDG), with the same 2,000,000-point output hash.

The final option-free one-million-point trace records eight batches and 24
predicate/histogram launches. Its 392 kernels total 1.337595 ms; GPU memory
operations total 0.563131 ms (0.310990 ms H2D, 0.168616 ms memset, and
0.083525 ms D2H). It makes one `cudaHostAlloc` call (0.869249 ms) and one
matching `cudaFreeHost` call (0.380869 ms), rather than allocating a pinned
batch for each histogram batch. The paired two-million-point workspace trace
records 784 kernels in 2.681445 ms, 1.125203 ms of GPU memory operations, one
0.810466-ms pinned allocation, and one 0.381402-ms free. These traces establish
stage-local workspace reuse. The one-million-point process still spends
97.046651 ms in its single `cudaStreamCreateWithFlags` call (86.565893 ms at
two million), which includes first-use CUDA setup and reinforces sharing one
execution context across a resident pipeline. The change does not eliminate
host gathering, H2D, or the remaining cross-stage residency boundary.

After workspace reuse, the complete ten-case forced-CUDA process matrix passes
again and Compute Sanitizer memcheck reports zero errors across that matrix; a
forced-stream 198,975-point/two-batch racecheck reports zero hazards. The
option-free one-million-point automatic path also reports zero memcheck errors.
These command results intentionally have no fabricated sanitizer-artifact hash.

Raw report SHA-256 values are:

- `5c8de7c0629b8385aa9ddbecc2e3ab6dcf739029279048918192fb8c9cc1d2fd`
  — `expressionstats-triple-simple-adklr-2m-persistent-clean-9cb5da992-10x.json`
- `80344ab4e948011a65b7a7cb99d013608458211738769f4e77476469826cfd40`
  — `expressionstats-triple-simple-adklr-1m-persistent-auto-clean-d70ae78b5-10x.json`
- `f9ba5a3d5fa543ea756dafd5a4bca0fac849fcdeff9f2b553e329bb251053fb8`
  — `expressionstats-double-simple-adklr-2m-persistent-auto-clean-d70ae78b5-10x.json`
- `8942e969c56bbc322cf0e263d298ec35b052c737d63cc67ac78a1847ca4c8196`
  — `expressionstats-single-adklr-4m-persistent-auto-clean-d70ae78b5-10x.json`
- `5743f5c9f29ea64d75bdcf73a9c42e2f0641fe5c9151ab269b0ec1a784ef35ae`
  — `expressionstats-triple-simple-adklr-500k-persistent-host-control-clean-d70ae78b5-5x.json`
- `8705f08306d21989399a7be30001f92ad89bfbfa78b95f01094e60a2d121f851`
  — `expressionstats-double-simple-adklr-1m-persistent-host-control-clean-d70ae78b5-5x.json`
- `c0495a7098b36c3580d8f1569add69276f718a2faea6bc11a7c423e6e0d768a7`
  — `expressionstats-single-adklr-2m-persistent-host-control-clean-d70ae78b5-5x.json`

The retained profiles are
`build/profiles/expressionstats-persistent-2m-clean-9cb5da992.nsys-rep` at
SHA-256 `61dac20210f580b90a5e0a21fd7f6ff9e3477c03267491c03bd3ecf90f3a1200`
and `build/profiles/expressionstats-persistent-1m-auto-clean-d70ae78b5.nsys-rep`
at SHA-256 `461fe5ca28d3e1b69fb9f89ea2d959b4861e7eb0b64b07f3aeeaf30e5690b7e9`.
D0044 accepts the revised work curve while retaining the exact runtime
envelope, cardinality guards, explicit disable, unavailable-device, and
transactional host fallbacks. This remains one qualified catalog filter, not a
catalog-completion claim.

## B0009 — Thin untouched-PDAL fallback startup

- Recorded: 2026-08-07 14:36 UTC
- Commit: `d133973503aac480579e50690ad5fb0d47de21e8`; clean `gpu-main`,
  pinned upstream `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090, driver 610.43.03,
  CUDA 13.3, NVMe/ext4, CPU governor `powersave`
- Mode/build: exact, option-free default dispatch, Release, GCC 16.1.1,
  `-O3 -DNDEBUG`; the launcher itself has no PDAL/GDAL/CUDA dynamic dependency
- Pipeline: committed 5,327-point LAS 1.2 format-3 input through
  `readers.las -> writers.text`, containing no current PDG candidate stage
- Protocol: five warmups followed by 50 alternating oracle/candidate samples,
  frozen wall clock, and exact status/stdout/stderr/output comparison on every
  invocation

| Candidate | Pinned PDAL median | Candidate median | Candidate/PDAL | Samples |
| --- | ---: | ---: | ---: | ---: |
| Thin `pdg` dispatcher | 0.052251 s | 0.053683 s | 0.973x | 50 |
| Prior `pdg-engine` fallback | 0.052370 s | 0.068882 s | 0.760x | 50 |

The thin route is 1.283x faster than entering the heavy engine for this
fallback and reduces measured wrapper overhead from 16.51 ms to 1.43 ms. It
does **not** beat invoking pinned PDAL directly: the remaining parse/exec toll
is 2.7% on this deliberately tiny job. All 220 warmup and measured artifacts
across both paired reports are byte-identical. Each output is 1,324,882 bytes
with SHA-256
`bac369b3606f79b6ed61f5ffe745c0a706a52281f2fa132ef3b1ca39cc8da457`.

Raw report SHA-256 values are:

- `e5946978520d0730abac19797c0e4829553104e1829946009309b7fa0fe47105`
  — `b0009-thin-fallback-startup.json`
- `6f7110e11c3c3f845baee6c93e6801ee17b1a928fad983ffecbbfa28137d03a2`
  — `b0009-heavy-engine-fallback.json`

This accepts the launcher split as a substantial reduction in temporary
fallback overhead, not as a GPU speedup or a claim that wrapper overhead is
zero. Larger unchanged pipelines amortize the remaining exec cost; closing
catalog-native coverage remains the way to eliminate the fallback itself.
