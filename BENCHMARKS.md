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

## B0010 — P1.5 D3 bounded fixed-lane scheduler sweep

- Recorded: 2026-08-07 19:30:47 UTC
- Clean source checkpoints: fused point program `8c3a8db6986350cf54a66d6ff347ff4af38d1005`,
  LAS translation and scheduler-aware radius wrapper
  `360da9e7510de3670388b937b35c4c3960d37508`, nonempty ordered fixture
  `d6e09792e0c4403c221046eed44e7fab80becbec`, and fail-closed active-radius-lane
  proof `fa357e61d46c08025837e26991748a9936942d34`; pinned upstream
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3, NVMe/ext4, CPU governor `powersave`; exact
  Release, GCC 16.1.1, real SM 89 code, `-O3 -DNDEBUG`
- Protocol: fixed `N` swept through every integer in `[2, 6]`; no runtime
  probe or autotuner. The three 21,970,934-point classes used one warmup and
  five measured samples per executable. The shorter radius class used two
  warmups and ten measured samples. Oracle/candidate order alternated, wall
  time was frozen, and every invocation compared status, stdout, stderr, and
  complete output artifacts before its timing was accepted.
- Classification: fused, ordered/compacting, and tiled-radius rows are B2
  exact end-to-end pipeline measurements. Standalone translation is B3
  calibration only and is not a stage verdict. This entry contains no B1
  roofline or occupancy result.

The first three classes use a 790,953,999-byte LAS 1.4 format-7 input with
21,970,934 points and SHA-256
`2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`.
The radius class uses a 7,866,203-byte LAS 1.4 format-6 prefix with 262,144
points and SHA-256
`4abdd575fb868dbc59a1ac4c2a831db2c50ea5cca871f7817272984fa3c4dcbf`.
Its committed pipeline fixes a 100-metre tile edge; the internal lane override
fails unless the exact requested lane count is active, so memory or tile-count
clamping cannot masquerade as a wider sweep.

### B2 fused assign/ferry/assignment-expression chain

The normalized pipeline SHA-256 is
`9b03a7a6281fd6c01a5f487a09192f47ca9aafc876dbeaaee48b43645f59f583`.
`PDG_REQUIRE_FUSED_CUDA_POINT_PROGRAM=1` proves descriptor-planned single-kernel
execution.

| Lanes | Pinned PDAL median (p5–p95) | PDG median (p5–p95) | PDG/PDAL |
| ---: | ---: | ---: | ---: |
| 2 | 8.145990 s (8.112324–8.172896) | **0.481636 s** (0.460279–0.509229) | **16.913x** |
| 3 | 8.114496 s (8.108550–8.120916) | 0.497936 s (0.462094–0.503796) | 16.296x |
| 4 | 8.098147 s (8.052101–8.117312) | 0.510904 s (0.480190–0.538085) | 15.851x |
| 5 | 8.101679 s (8.053363–8.231056) | 0.511725 s (0.486041–0.521666) | 15.832x |
| 6 | 8.091369 s (8.059687–8.130642) | 0.523952 s (0.476463–0.553453) | 15.443x |

Every artifact is 790,953,999 bytes with SHA-256
`ed0311f2c6f07790f3d360536b1f9cbc4eff7a9e3aebaee883c33313d39abdeb`.

### B3 standalone exact LAS translation calibration

The normalized command SHA-256 is
`0db1f2d47dd1f366f40bfa6d3e46c88f790e327cf0ef4f2faa6f91f270c2a3ac`.
`PDG_REQUIRE_CUDA_TRANSLATE=1` proves the CUDA path; these rows calibrate the
scheduler and must not be cited to accept or reject standalone translation.

| Lanes | Pinned PDAL median (p5–p95) | PDG median (p5–p95) | PDG/PDAL |
| ---: | ---: | ---: | ---: |
| 2 | 5.502375 s (5.491061–5.521414) | **0.733115 s** (0.689812–0.757329) | 7.505x |
| 3 | 5.510324 s (5.501964–5.558506) | 0.725829 s (0.687245–0.766482) | 7.592x |
| 4 | 5.510252 s (5.489050–5.521136) | 0.783810 s (0.725880–0.799251) | 7.030x |
| 5 | 5.518938 s (5.508319–5.564082) | 0.786693 s (0.767312–0.847027) | 7.015x |
| 6 | 5.509983 s (5.487093–5.552273) | 0.834421 s (0.810602–0.871950) | 6.603x |

Every artifact is 790,953,999 bytes with SHA-256
`b464862ea7df33993f7c6581cf85ce7e0cbbe45b7f26548f62a51265ac7bd558`.

### B2 ordered expression/assign/ferry compaction

The normalized pipeline SHA-256 is
`c08883e22af1d96621121481021300ae223991dda5d5385c3efd20f6bd69c4d2`.
The committed fixture retains a substantial portion of the corpus rather than
benchmarking empty output, and `PDG_REQUIRE_CUDA_POINT_PROGRAM=1` proves CUDA
execution.

| Lanes | Pinned PDAL median (p5–p95) | PDG median (p5–p95) | PDG/PDAL |
| ---: | ---: | ---: | ---: |
| 2 | 5.914191 s (5.876735–5.945500) | **0.491673 s** (0.444006–0.508254) | 12.029x |
| 3 | 5.905128 s (5.881941–6.014340) | 0.480808 s (0.466284–0.527358) | 12.282x |
| 4 | 5.903635 s (5.891786–5.971858) | 0.507258 s (0.458232–0.543969) | 11.638x |
| 5 | 5.928978 s (5.901007–5.999466) | 0.526614 s (0.486146–0.579824) | 11.259x |
| 6 | 5.924221 s (5.893847–5.998328) | 0.543189 s (0.501000–0.562379) | 10.906x |

Every artifact is 498,064,875 bytes with SHA-256
`f2f2ecea9e28d0fd96f1d6f25880aac8c095b2c8fd2be31809f88498f5206447`.

### B2 exact tiled radial-density pipeline

The normalized pipeline SHA-256 is
`a2e7956d982c5afe3cd73bfc343714df20c54c29d538aecac96849de7432ad74`.
The hybrid-CUDA and spatial-tiling proof gates are both required.

| Lanes | Pinned PDAL median (p5–p95) | PDG median (p5–p95) | PDG/PDAL |
| ---: | ---: | ---: | ---: |
| 2 | 0.676049 s (0.669005–0.682890) | **0.412598 s** (0.384331–0.420033) | **1.639x** |
| 3 | 0.675062 s (0.668601–0.693521) | 0.407223 s (0.393417–0.438405) | 1.658x |
| 4 | 0.669425 s (0.664068–0.710752) | 0.407156 s (0.395968–0.431287) | 1.644x |
| 5 | 0.675086 s (0.668948–0.708904) | 0.417750 s (0.405126–0.434067) | 1.616x |
| 6 | 0.671878 s (0.667154–0.678198) | 0.421537 s (0.409226–0.429692) | 1.594x |

Every artifact is 11,536,465 bytes with SHA-256
`33554bb9765079b78a1246cc6e0302734565f37ce2b0814cd8bb7890cc03f0cf`.

The fixed default is two lanes for all four implemented classes. Apparent
three- or four-lane median improvements over two lanes are at most 2.21% and
their p5–p95 intervals overlap; they do not justify 1.5–2x the lane working
set. Four through six lanes regress clearly in the large LAS classes. This is
a compile-time table lookup, not an autotuner. A single tile and an ordinal
serial dependency still use one active lane, and the explicit planner VRAM
budget may reduce the active width. An internal sweep override is restricted
to `[2, 6]`.

Focused exact CUDA tests sweep all five widths for the fused LAS path and the
tiled-radius path, including a six-lane request clamped to three by a synthetic
VRAM budget. Compute Sanitizer memcheck, initcheck, and synccheck report zero
errors; racecheck completed the same pair in 109.364 seconds with zero hazards.
The clean fail-closed radius reports above additionally prove that every
requested width was active.

Raw report SHA-256 values, in lane order 2 through 6, are:

- fused (`p15-d3-fused-lanesN-8c3a8db69.json`):
  `e7d20afd1ebf999939e4ea0c94c1562f8f89666f8a7f49e100d16fa94d2d99d1`,
  `a062a1853423b24ebc987ee5bf65d9b5ff1a8a19420779c3cdf0a660fad11f32`,
  `53b3a3447cf95e952809f22cba896e4841130f68f6b1737c841a21407b28bc7f`,
  `72a55bf56e36bd2555d3d4fa7533e0f7eaf8eb0781f14caff9fcd3e21cbfde1e`,
  `7de5df3a69c2414fd0a3bce4c264f76662bdce79b6a90e0ab5f3a3d8cb1b7fc9`;
- translation (`p15-d3-translate-lanesN-360da9e75.json`):
  `2de7ec00f4ccf7a212e951375ad56b26cb462f9d68f6f2f5a9340717ec70d6c7`,
  `b0d185c7abff85c332a94221b2253aed6b52f615270fd61da27ee8fdf207c8bd`,
  `b4ef4feb566dfc2c8684246f107ef783137087e656a7f4fd0d4f421a9d75ea6b`,
  `964023a97d307f352da4a515aa6eb200a8adb49de8af666d88d344c5a61c4d36`,
  `008999ef81c9524c945cbec3aa06d143496577574998d19f7bad97a1d2f13abe`;
- ordered (`p15-d3-ordered-nonempty-lanesN-d6e09792e.json`):
  `3e4919c285f81c5b8f7451367f7069f7d3a088b0175fc756135c831c5623763e`,
  `05705cacb9a115a2aca4f2c3b4cee2693632a5bca8d3fde123394d5d8d5e7447`,
  `99fe99fad82746e03a2ce83746d51a2e8e929aa6b48c20823ef245a8bae3bee0`,
  `f49d72b98614d30de782513df2fdbd250bb9084eef73d83152d03b87b3481ad3`,
  `2edac17c60789b20f45ef3fd5e1abc5b6ee3dca936744fbc5ffdd8513c429cfe`;
- radius (`p15-d3-radius-proof-lanesN-fa357e61d.json`):
  `322580952856587d329da44231428baff5a5ee4a078c17118465e5d6d8b46391`,
  `0c2e3e3845e41790290b25066fe41adee939ae8d58c3846d7c97972130b93d67`,
  `5b5eac2e9b3721c7752b3fd6d68ecca1aec9a2b8d87b05acfc4de642196e372f`,
  `c7d8dbdc0a214b54161269ac7ab8831ab290ced571bda8947c3b757686f464e5`,
  `950ad4efa9bf5dace30deba7226aef4d020528131675eea62c34f2c948e5f322`.

This closes the D3 scheduler contract and its fixed defaults, not P1.5. V5/E3
still require a natural dataset whose working set exceeds the planner VRAM
budget and an untiled Tier-N comparison. E1, E4–E7, B1 roofline evidence, D2's
remaining fusion surfaces, and D4 placement remain open.

## B0011 — P1.5 D4 standalone placement calibration and E5 audit

- Recorded: 2026-08-07
- Implementation checkpoint: `88adde94f7efe16a8ece092468280fef843c9a40`
- Machine/build: the same AMD Ryzen 9 7900, RTX 4090/SM 89, driver 610.43.03,
  CUDA 13.3 reference configuration used by the cited source reports; exact
  Release source timings and a warnings-as-errors Host Debug model build
- Classification: B3 calibration only. This entry audits placement winners;
  it is not B1 kernel evidence, B2 acceptance, or a new stage verdict.

The frozen matrix contains 52 complete-process comparisons in 19 program
classes. Twenty-two cases come from accepted clean benchmark checkpoints,
seven are clean proposed approximate-coplanar qualification rows, and 23 are
the decision-cited diagnostics that triggered D0050. The manifest references
58 unique raw reports; every embedded SHA-256 verified against the retained
local report. Its own SHA-256 is
`b1247ca67ca4885f4a4eadaaeac8b77c5035a4505710f4e86c07af53a959f57b`.

The infrastructure coefficients are fixed measurements, not tuned stage
thresholds:

| Term | Coefficient | Source |
| --- | ---: | --- |
| Cold CUDA setup | 239.214115 ms | OLS intercept of device-minus-host medians in B0005's six-row fused round-trip curve |
| Host to device | 0.038850571 ns/byte | B0005 trace: 30.729 ms over 21,970,934 36-byte records |
| Device to host | 0.045576629 ns/byte | B0005 trace: 36.049 ms over the same records |
| Canonical packing | 0.002759960 ns/byte | B0005 trace: 2.183 ms pack kernel over the same records |
| Shared-index build | 0.008297173 ns/byte | median synchronized build-wall/persistent-byte ratio over 20 D0034 grid/BVH rows |
| Synchronization | 1.930 us/call | median of 170 `cudaStreamSynchronize` calls in the retained B0005 profile |

One linear residual model per measured program class accounts for the remaining
host/device compute difference. The first unbounded fit selected device for the
measured 37,566-point approximate-coplanar host winner, producing 51/52 correct
calls (98.077%). Because this is a demonstrated placement error on the required
small negative-control surface, the model now fails closed below that class's
next measured device-winning point, 131,072. No fitted coefficient changed.
The final direct C++ audit predicts 52/52 winners (100%), exceeding E5's 90%
requirement. This includes host selection for fused point programs at one,
four, and eight million points and device selection at 12, 16, and 21,970,934
points; it also preserves the observed Morton and expression-statistics
crossovers.

The audit additionally exposed result transfers that a column-only plan would
miss. Keep masks, 64-bit permutations, splitter cell pairs, and fixed summary
records are now descriptor-declared, charged only on a spill, and included in
peak VRAM. The focused planner/placement lane passes 36/36, the registered
matrix audit passes, and the provenance command reports `verified 58/58 unique
raw reports; missing 0`.

This satisfies E5 for the matrix frozen by D0050, not D4 as a whole. Production
selection is unchanged. Executable region placement, V4 boundary reporting,
and the process-level V7 host negative control remain open.

## B0012 — P1.5 resident-executor exact end-to-end acceptance lanes

- Recorded: 2026-08-08 01:44:22 UTC
- Clean source checkpoint: `528a50132` (benchmark lanes) on the D0061
  implementation checkpoint `a564faf18`; pinned upstream
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3, NVMe/ext4, CPU governor `powersave`; exact
  Release, GCC 16.1.1, real SM 89 code, `-O3 -DNDEBUG`
- Protocol: one warmup and five measured samples per executable with
  alternating oracle/candidate order and frozen wall time
  (epoch 1,704,067,200). Every warmup and measured invocation compared exit
  status, stdout, stderr, and the complete output artifact before its timing
  was accepted. Every candidate run drove the diagnostic
  `pdg resident PIPELINE --stats FILE` command and was additionally required
  to prove, from its own stats file, device placement, the named executor,
  and — for the generic executor — an accepted preflight and
  `boundary_accounting_matches_prediction=true`. No scheduler, chunk, or
  test-budget override was set.
- Classification: all three rows are B2 exact end-to-end pipeline
  measurements against the same-machine pinned PDAL oracle. They are the
  first B2 records for the P1.5 resident interface: the direct row exercises
  the calibrated B0005-class fused-LAS executor through the resident
  command, and the two generic rows are the first end-to-end measurements of
  the planner-owned resident PointView boundary executor. This entry
  contains no B1 roofline or occupancy result, changes no production
  default, and makes no automatic-selection claim.

All three classes use the 790,953,999-byte LAS 1.4 format-7 input with
21,970,934 points and SHA-256
`2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`.

### B2 direct calibrated terminal fused chain (control)

Committed pipeline `bench/pipelines/assign-ferry-fused.json`; normalized
pipeline SHA-256
`1be50fff19e47dffdbc98cb079115ce8f04ff6c0908932881f5f9b007775d998`. The
stats proof required `direct_fused_las`; the schedule ran 168 tiles of
131,072 points on the fixed 2/2 lanes with 166 reuses.

| Pinned PDAL median (p5–p95) | PDG median (p5–p95) | PDG/PDAL |
| ---: | ---: | ---: |
| 8.540268 s (8.533572–8.548826) | **0.512386 s** (0.471507–0.530819) | **16.668x** |

Every artifact is 790,953,999 bytes with SHA-256
`361ee2ef2e586430eb4ffa0ad4ab2c149e95b1a307c199f75047e4560bab72ef`. This
matches B0010's 16.913x for the same executor through `pdg pipeline`,
bounding the resident command's planning/stats overhead at roughly 6% of
candidate wall time for this class.

### B2 resident cardinality-changing expression region (V1 class)

Committed pipeline `bench/pipelines/resident-expression.json`; normalized
pipeline SHA-256
`202b39ea7b0cb7af988be15d2ca3208189e7d974a94a6071fa2236274c9eabd8`. The
stats proof required `planner_resident_boundary_batch` with an accepted
preflight and exactly matched boundary accounting; the schedule reported the
`ordered_point_program` class, 168 tiles on 2/2 lanes with 166 reuses, a
21,233,664-byte predicted and 19,922,944-byte observed peak, and 14,671,481
surviving output points.

| Pinned PDAL median (p5–p95) | PDG median (p5–p95) | PDG/PDAL |
| ---: | ---: | ---: |
| 8.337126 s (8.320230–8.377151) | **6.649137 s** (6.529850–6.716257) | **1.254x** |

Every artifact is 528,173,691 bytes with SHA-256
`dbfa7d750af746c12548eee786000f83920e1b9bde07f9e1850e1857d6ad7f50`.

### B2 resident mixed unsupported-stage boundary (V4 class)

Committed pipeline `bench/pipelines/resident-randomize-mixed.json`;
normalized pipeline SHA-256
`19aca2e92502cb593f386a827ea83606bd8c4157edf82545616413c031a528df`. The
stats proof required `planner_resident_boundary_batch` with an accepted
preflight and exactly matched boundary accounting across all four planned
crossings; both regions ran 168 tiles on 2/2 lanes with 166 reuses at the
20,971,520-byte planned and observed peak.

| Pinned PDAL median (p5–p95) | PDG median (p5–p95) | PDG/PDAL |
| ---: | ---: | ---: |
| 36.348041 s (35.950137–37.757902) | 41.048266 s (39.999075–41.284985) | 0.885x |

Every artifact is 790,953,999 bytes with SHA-256
`4b1b75ce51061024a84f121a027ddcdae687b907909c76a29d6a0029fcdd5483`.

Raw reports and SHA-256 values:

- `build/benchmarks/resident-direct-22m-528a50132.json`:
  `7e918e4e1957cf7474a7b944374d821aed2bd27dea70f5437296a29928f0dc18`;
- `build/benchmarks/resident-expression-22m-528a50132.json`:
  `76b3fb3c3c3497fb2e29d94e6b2a4e214dd1497d7486e0288278a2e2ff7335bc`;
- `build/benchmarks/resident-mixed-22m-528a50132.json`:
  `101de7391fd17dcfb1eb164b5653a548c32b9475b5827c86165e298233db043b`.

Interpretation, bounded to what was measured: the calibrated direct executor
retains its order-of-magnitude win through the resident command. The generic
PointView boundary executor wins its single-region expression class (1.254x)
but loses the four-crossing mixed class (0.885x), where per-tile CPU-side
`getPackedPoint` full-record packing and field-wise writeback on both sides
of the host stage dominate. That deficit is exactly the transfer/packing
surface the D4 boundary facts already predict, so these rows are the first
executor-facing B2 acceptance data for closing D4 — not a stage verdict, not
selector evidence, and not a change to any default. B1 roofline evidence,
E1, E4, E6, E7, and the remaining validation loads stay open.

## B0013 — Row-backed resident boundary packing acceptance lanes

- Recorded: 2026-08-08 14:21:22 UTC
- Clean source checkpoint: `2b2597b7f` (row-backed resident boundary
  packing, D0062) on benchmark-lane checkpoint `528a50132`; pinned upstream
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3, NVMe/ext4, CPU governor `powersave`; exact
  Release, GCC 16.1.1, real SM 89 code, `-O3 -DNDEBUG`. The host was
  power-cycled between B0012 and this entry, so only within-entry
  candidate/oracle ratios are comparable across the two records; the frozen
  wall time keeps every output artifact byte-identical to its B0012
  counterpart.
- Protocol: identical to B0012 — one warmup and five measured samples per
  executable, alternating order, frozen time (epoch 1,704,067,200), complete
  per-invocation status/stream/artifact identity, and per-run stats-based
  executor proof including accepted preflight and
  `boundary_accounting_matches_prediction=true` for the generic executor.
- Classification: B2 exact end-to-end pipeline measurements re-running the
  three B0012 lanes after D0062 replaced the generic executor's per-field
  host boundary serialization with whole-row copies against a row-backed
  execution table. No production default, selector, or coverage claim
  changes.

All three classes use the same 790,953,999-byte, 21,970,934-point LAS 1.4
format-7 input (SHA-256
`2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9`), the
same committed pipelines, and produce byte-identical artifacts to B0012.

| B2 class | Pinned PDAL median (p5–p95) | PDG median (p5–p95) | PDG/PDAL | B0012 |
| --- | ---: | ---: | ---: | ---: |
| direct calibrated fused chain (control) | 8.369323 s (8.365088–8.504447) | 0.427512 s (0.385079–0.437563) | **19.577x** | 16.668x |
| resident cardinality-changing expression (V1 class) | 8.159495 s (8.127822–8.175812) | 5.636392 s (5.622589–5.702657) | **1.448x** | 1.254x |
| resident mixed unsupported-stage boundary (V4 class) | 33.292929 s (33.166140–33.692952) | 11.564487 s (11.426647–11.622509) | **2.879x** | 0.885x |

The mixed class flips from a 0.885x loss to a 2.879x win. The planner-owned
host-boundary phase accounting attributes the change directly: `upload_pack`
fell from 16.09–16.53 s to 0.807 s and `spill_publish` from 2.58–2.61 s to
1.169 s on the diagnostic mixed run, with lane completion waits under 1 ms
throughout. Schedules are unchanged (168 tiles, 2/2 lanes, 166 reuses,
identical planned/observed peaks), and every planned boundary byte still
equals its observation.

Raw reports and SHA-256 values:

- `build/benchmarks/resident-direct-22m-2b2597b7f.json`:
  `667c6e4867ca94b389ad06e416db1e4133c2eaa9d39f39b3a3e376fdb67ed981`;
- `build/benchmarks/resident-expression-22m-2b2597b7f.json`:
  `7a4817acd03bf66a264070135b67e868087768ee1c95c739052e4e9027560fd9`;
- `build/benchmarks/resident-mixed-22m-2b2597b7f.json`:
  `8a6d8a3b5e35e21ce506de8897d85460ef6727040086ed158705c95adac66da8`.

These rows remain executor acceptance data for the still-open D4 closure;
B1 roofline evidence, E1, E4, E6, E7, and the remaining validation loads
stay open.

## B0014 — Fused native LAS endpoint acceptance lanes

- Recorded: 2026-08-08 15:02:18 UTC
- Clean source checkpoint: `e48e67ad6` (declared compacting-prologue
  endpoint fusion, D0063) on `54a1a9e69`; pinned upstream
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3, NVMe/ext4, CPU governor `powersave`; exact
  Release, GCC 16.1.1, real SM 89 code, `-O3 -DNDEBUG`
- Protocol: identical to B0012/B0013 — one warmup and five measured samples
  per executable, alternating order, frozen time, complete per-invocation
  status/stream/artifact identity, and per-run stats-based executor proof.
  The expression lane now requires the `direct_ordered_las` executor.
- Classification: B2 exact end-to-end pipeline measurements re-running the
  same three lanes after D0063 routed the declared terminal expression chain
  onto the validated ordered decode/predicate/pack sink. No production
  default, selector, or coverage claim changes.

All artifacts are byte-identical to their B0012/B0013 counterparts.

| B2 class | Pinned PDAL median (p5–p95) | PDG median (p5–p95) | PDG/PDAL | B0013 | B0012 |
| --- | ---: | ---: | ---: | ---: | ---: |
| direct calibrated fused chain (control) | 8.443868 s (8.396246–8.460615) | 0.439079 s (0.411155–0.449040) | **19.231x** | 19.577x | 16.668x |
| fused-endpoint expression chain (V1 class, `direct_ordered_las`) | 8.170843 s (8.166638–8.176713) | 0.452977 s (0.409244–0.478767) | **18.038x** | 1.448x | 1.254x |
| resident mixed unsupported-stage boundary (V4 class, generic executor) | 34.265147 s (33.729346–34.705253) | 11.651594 s (11.595396–11.705155) | **2.941x** | 2.879x | 0.885x |

The declared writer-prologue fusion lifts the expression class from 1.448x
to 18.038x — within 6% of the fused direct control's wall time — because the
PDAL reader/writer and PointView boundary disappear entirely for the
terminal topology. The mixed class is unchanged within noise: its host
randomize stage correctly blocks endpoint fusion and it remains the
generic executor's acceptance lane. The ordered executor reports
`selected_device_calibration_matches_executor=false` in every expression
run: its compute residual is not yet a measured calibration term.

Raw reports and SHA-256 values:

- `build/benchmarks/resident-direct-22m-e48e67ad6.json`:
  `067c5f6766d0ec41ec990fed6ecbc8003444308b4d4e896d752f75e9226d05ee`;
- `build/benchmarks/resident-expression-22m-e48e67ad6.json`:
  `d164a3cec8335a96bf7612654d52eadf27cd1a0ab18205dafc75768df75a63c1`;
- `build/benchmarks/resident-mixed-22m-e48e67ad6.json`:
  `cf79dc6bebe6d57f011dc22c33659f5e5520c5e5f95a304138741545d62693dc`.

These rows are the acceptance inputs for the pending D4 calibration of the
fused-endpoint executor. B1 roofline evidence, E1, E4, E6, E7, and the
remaining validation loads stay open.

## B0015 — Resident shared-index neighborhood acceptance lanes (E6)

- Recorded: 2026-08-08 (evening lanes)
- Clean source checkpoint: `032af19bf` (LOF through the resident shared-kNN
  interface, D0067) with the D0068 V6 executor half in the working tree;
  pinned upstream `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3, NVMe/ext4; exact Release, real SM 89 code
- Protocol: one warmup and three measured samples per executable,
  alternating order, frozen time, byte-identical artifacts on every run,
  and per-run stats-based executor proof requiring
  `planner_resident_shared_index` with device placement, an accepted
  preflight, and the `whole_view_neighborhood` schedule class.
- Classification: B2 exact end-to-end pipeline measurements for the two
  shared neighborhood families under planner-selected resident execution
  over the hash-pinned 21,970,934-point fixture. No production default,
  selector, or coverage claim changes.

| B2 class | Pinned PDAL median (min–max) | PDG median (min–max) | PDG/PDAL |
| --- | ---: | ---: | ---: |
| resident approximatecoplanar+ferry (V2 class) | 94.603079 s (94.409428–96.998633) | 52.017956 s (51.319811–52.368893) | **1.809x** |
| resident lof+assign (V3 class) | 213.080943 s (208.198051–214.676183) | 46.851354 s (46.600401–48.106239) | **4.576x** |

E6's break-even exit is satisfied with byte-exact outputs (stronger than
the Tier-N requirement): approximatecoplanar clears the standing 2.16x
forced-hybrid evidence's break-even bar end-to-end under the planner at
1.809x, and LOF lands at 4.576x against upstream's adjacency-map host
implementation. The resident candidate's remaining wall time is dominated
by the host-side whole-view attach gather and publish loops, which are the
next optimization surface, not a correctness gap.

Raw reports and SHA-256 values:

- `build/benchmarks/resident-coplanar-22m-032af19bf.json`:
  `4ab7e687f278638cb2648d4d0f315ff44830662cddee33b687de54332de13c9d`;
- `build/benchmarks/resident-lof-22m-032af19bf.json`:
  `dd432d23aae037cb1602a702f945c0c6908c3dcc08c2bab23b3a980e66e985f5`.

## B0016 — Resident shared-index lanes after D0073: flat, and why

- Recorded: 2026-08-09
- Clean source checkpoint: `5ef1c491c` (D0073 kNN gather series); pinned
  upstream `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3, NVMe/ext4; exact Release, real SM 89 code
- Protocol: identical to B0015 (one warmup, three measured samples per
  executable, alternating order, frozen time, byte-identical artifacts,
  stats-based `planner_resident_shared_index` proof per candidate run).
- Classification: B2 exact end-to-end measurements over the hash-pinned
  21,970,934-point fixture, recorded as the honest null result of the
  D0073 kernel series at scale.

| B2 class | Pinned PDAL median (min–max) | PDG median (min–max) | PDG/PDAL |
| --- | ---: | ---: | ---: |
| resident approximatecoplanar+ferry (V2 class) | 95.235079 s (94.772515–95.721092) | 53.826694 s (53.662695–56.785650) | **1.769x** |
| resident lof+assign (V3 class) | 206.902547 s (204.477581–216.947769) | 45.574433 s (45.533200–45.988071) | **4.540x** |

Both lanes are byte-exact but statistically flat against B0015 (1.809x,
4.576x) despite D0073's 2.2–3.4x kernel wins on the 4M fixture. The
follow-up 22M measurement explains it: `knnGatherKernel` runs 32.20 s at
22M (60% of the coplanar lane wall) at 12.8% achieved occupancy with
0.39% SM and 0.01% DRAM throughput — an idle-GPU work-imbalance tail, not
a throughput limit. Isolated outlier points walk enormous empty shell
rings (the 4M prefix is spatially compact and has no such tail, which is
why every D0069–D0073 kernel figure measured there looked
throughput-bound). A forced Morton-BVH backend run is byte-identical and
brings the 22M gather to 21.73 s — better, still tail-dominated. The
D0073 optimizations are real for the dense majority of queries and stay;
the tail is the next surface (device shell budget with host repair of
the declared-incomplete rows).

Raw reports and SHA-256 values:

- `build/benchmarks/resident-coplanar-22m-5ef1c491c.json`:
  `bc1f27486a5604a4e4c8d53e7c4098cd66f7deadfa5841a9d34df520be6f6560`;
- `build/benchmarks/resident-lof-22m-5ef1c491c.json`:
  `bca12de0f9ddff55b206195b70e461279ff501117c65f0e74d620060b0803fe0`.

## B0017 — Resident shared-index lanes with the device shell budget

- Recorded: 2026-08-09
- Clean source checkpoint: `b7772889a` (D0074 shell budget and repair
  contracts; lanes run from its exact code state); pinned upstream
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3, NVMe/ext4; exact Release, real SM 89 code
- Protocol: identical to B0015/B0016 (one warmup, three measured samples
  per executable, alternating order, frozen time, byte-identical
  artifacts, stats-based `planner_resident_shared_index` proof).
- Classification: B2 exact end-to-end measurements over the hash-pinned
  21,970,934-point fixture after D0073 + D0074.

| B2 class | Pinned PDAL median (min–max) | PDG median (min–max) | PDG/PDAL |
| --- | ---: | ---: | ---: |
| resident approximatecoplanar+ferry (V2 class) | 94.430185 s (93.636726–94.509431) | 23.832288 s (23.784436–23.908433) | **3.962x** |
| resident lof+assign (V3 class) | 210.702836 s (204.486755–231.111637) | 24.908907 s (24.795606–25.067136) | **8.459x** |

Both lanes are byte-exact. Against B0015 (1.809x, 4.576x) the candidate
walls fall 52.0 s -> 23.8 s and 46.9 s -> 24.9 s: the D0073 dense-regime
kernel work finally lands end-to-end once D0074's shell budget removes
the outlier tail that B0016 caught hiding it. The remaining candidate
wall is no longer kNN-dominated (the 22M gather runs 0.49 s); the
reader/writer endpoints, index build, and host attach machinery are the
next surfaces, which the roadmap's calibration and port items own.

Raw reports and SHA-256 values:

- `build/benchmarks/resident-coplanar-22m-b7772889a.json`:
  `7a44acf5db2e8eb2d1613d004857708fe04d542831afeea0181c312bcc3981d5`;
- `build/benchmarks/resident-lof-22m-b7772889a.json`:
  `a0d92a0692c64e7d8ee2c4765f553deae5815b2041174f36102a7dfcc726ea93`.

## B0018 — First catalog-port tranche: four resident neighborhood lanes

- Recorded: 2026-08-09
- Clean source checkpoint: working tree of the D0075 commit (admission
  chain, measured models, log-leader fix); scaffolding parent
  `1ac89f53f`; pinned upstream
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3, NVMe/ext4; exact Release, real SM 89 code
- Protocol: B0015 protocol for the flagship normal lane (one warmup,
  three measured samples, alternating order); single measured run after
  one warmup for the other three (byte-exact acceptance checks, not
  timing records). Frozen time, byte-identical artifacts including
  stderr, stats-based `planner_resident_shared_index` proof throughout.
- Classification: B2 exact end-to-end measurements over the hash-pinned
  21,970,934-point fixture; first resident lanes for the ported stages.

| B2 class | Pinned PDAL median (min–max) | PDG median (min–max) | PDG/PDAL |
| --- | ---: | ---: | ---: |
| resident normal+assign (3 runs) | 102.418 s | 25.371 s | **4.037x** |
| resident eigenvalues+assign (1 run) | 99.664 s | 24.400 s | **4.084x** |
| resident covariancefeatures+assign (1 run) | 100.699 s | 25.464 s | **3.955x** |
| resident nndistance+assign (1 run) | 98.575 s | 22.626 s | **4.356x** |

All four lanes are byte-exact. Raw reports and SHA-256 values:

- `build/benchmarks/resident-normal-22m-port.json`:
  `821692b433c38c01b5dc956af94c79f82a15f1652177c78520aea198dc039a1f`;
- `build/benchmarks/resident-eigenvalues-22m-port.json`:
  `18423112538689db8fd90f8459c001519df3b3756634846111dda873d3a70b17`;
- `build/benchmarks/resident-covariancefeatures-22m-port.json`:
  `e3ae75ab98bd32c563a7a709501f99ea76b8c709a954c2141ae16b4e4ecad74e`;
- `build/benchmarks/resident-nndistance-22m-port.json`:
  `33840c2d22955aaf380ffcfdb536de90788c568f0796895bb157229295d3dcb0`.

## B0019 — Resident exact radius assignment on the shared radius index

- Recorded: 2026-08-09 (report timestamp 2026-08-10 UTC)
- Source state: `p2-radiusassign-resident`, parent
  `38f32f0c9fcffab159c654840a0d0ad4081d97f3`; measured working-tree
  implementation digest
  `bb2726666004d5b86b985852408317ca172ada28ccafd4a2a4e18d664d887cb5`;
  pinned upstream `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`. The report records the
  dirty implementation state explicitly; it is not represented as a clean-tip
  release benchmark.
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3, NVMe/ext4; exact Release, real SM 89 code.
- Protocol: one warmup and three measured samples per executable, alternating
  pinned-PDAL/candidate order, frozen time, byte-identical artifacts, and
  required `planner_resident_shared_index` device execution on every candidate
  run. The pipeline selects ReturnNumber 1 source points having a ReturnNumber
  2–15 point strictly within a 3D radius of 2, then performs the upstream
  ordered `UserData = 9` assignment finale.
- Classification: B2 exact end-to-end measurement and resident placement
  calibration over the hash-pinned format-7 fixture.

| Points | Pinned PDAL median | PDG resident median | PDG/PDAL |
| ---: | ---: | ---: | ---: |
| 250,000 | 0.471359 s | 0.355885 s | **1.324x** |
| 1,000,000 | 1.899100 s | 0.644410 s | **2.947x** |
| 2,000,000 | 3.940458 s | 1.045489 s | **3.769x** |
| 4,000,000 | 7.937036 s | 1.721033 s | **4.612x** |
| 8,000,000 | 15.846777 s | 3.170345 s | **4.998x** |
| 16,000,000 | 31.955543 s | 6.100228 s | **5.238x** |
| 21,970,934 | 44.460714 s (44.315184–45.346039) | 8.079814 s (7.999678–8.094402) | **5.503x** |

All seven lanes are byte-exact. The 22M run uses one planner-owned index build
and a 1,252,343,238-byte predicted peak lane within the 18,649,645,056-byte
budget. The placement residual starts from `pdg_placement_audit
--suggest-models` after the planner's startup, transfer, packing, and index
terms, so it models the measured device-minus-host decision boundary rather
than either process's absolute wall time. Its device intercept is constrained
from the unconstrained 206.68 ms fit to 170 ms so every measured winner,
including the 250,000-point floor, remains correctly classified. Its
automatic-selection envelope is bounded to the measured
250,000–21,970,934-point interval.

Raw reports and SHA-256 values:

- `build/benchmarks/resident-cal-radiusassign-250k.json`:
  `66173f2d849c800d56738462604b63370fe9fc19a4c547feb6c6a0383bd26188`;
- `build/benchmarks/resident-cal-radiusassign-1m.json`:
  `6500f356a97c6593ef2450a39f2b642aca002cf7191f5875c0067228f4fe3e63`;
- `build/benchmarks/resident-cal-radiusassign-2m.json`:
  `f8725d458bdb43b39dd4df55ded22149deff8e6af155283ae1be789876ee5140`;
- `build/benchmarks/resident-cal-radiusassign-4m.json`:
  `850ea87f5d2ae5663fc1a40ed97d19afc7adc592580c74a643f786f8c5d5ed30`;
- `build/benchmarks/resident-cal-radiusassign-8m.json`:
  `0ed134c5a5eb82d06bcd74ecf88a3d16ffeeb7bfd9a6a322b1404c3260f24982`;
- `build/benchmarks/resident-cal-radiusassign-16m.json`:
  `74d781a1e552d28f13f42415e44bfe2016e0ff0834e78a432ab35eaad3d7ff35`;
- `build/benchmarks/resident-radiusassign-22m.json`:
  `55e6c109652f5910e2c2775082852a38fa8b800a1887f5564537fb125df2814b`.

## B0020 — Exact adjacent duplicate labeling has a negative standalone CUDA gate

- Date: 2026-08-09
- Source state: `p2-label-duplicates-resident`, parent
  `2d7ac5ad65ce33513b69ccda3baa4bfbb59f0b7e`; measured dirty implementation
  digests are `327d41ba9432a670c889374b7a2a664544c4cbb2b8606b9ad35084838da5e4a7`
  for the 250K/1M reports and
  `5ce530c27bfca72b047d320c45c0a23d5c6aec79f6e00fee289d4a1da8ac2954`
  for the 22M report.
- Machine: AMD Ryzen 9 7900, 64 GiB RAM, NVIDIA GeForce RTX 4090
  (24,564 MiB), driver 610.43.03, Linux 7.1.3; CPU governor `powersave`.
- Build: Release, GCC `/usr/bin/c++`, CUDA 13.3.73, SM 89 runtime. Pinned
  upstream PDAL is `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2` (2.10.0).
- Pipeline: `readers.las -> filters.label_duplicates(dimensions=Classification)
  -> writers.las(extra_dims=all)`, from
  `bench/pipelines/label-duplicates.json`.
- Protocol: one warmup plus three measured samples per executable, alternating
  pinned-PDAL/candidate order, frozen time, warm filesystem cache, required
  `hybrid-cuda` execution, and exact artifact comparison for every sample.
- Classification: negative standalone placement gate. These rows qualify the
  forced exact implementation and inform resident composition; they do not
  support an automatic selector or a performance claim.

| Points | Input SHA-256 | Pinned PDAL median | Forced CUDA median | PDG/PDAL | Output SHA-256 |
| ---: | --- | ---: | ---: | ---: | --- |
| 250,000 | `aacc2129fb855d9d23a70db4efa902b24e5e3cb3351bd4f4622689717f2b8f74` | 0.087006 s | 0.334563 s | 0.260x | `97432e348dda3ccdd3844bcd96d95169ef4ceda20f5a3421a97c9e07a60bcae9` |
| 1,000,000 | `e86d960c3d059fce03a4718fc357183fb77c20d346842be6d8d465972529d02e` | 0.283594 s | 0.527775 s | 0.537x | `268cdcb5f3757e1c240c979a1c00278df1239ce00740cd437d5b3c1452a02639` |
| 21,970,934 | `2ea7a921a6f45e0058ee2e491136e80e6450d7920d080ce94f4924d0a1ecd8f9` | 5.665827 s | 5.908036 s | 0.959x | `1948556d8639ddb67d7d6ebdfd4e1803bcf1ac3a7d72bacfd73a29b8d16fa90c` |

All samples are byte-identical. The 22M artifact contains 21,970,934 points
and 812,925,179 bytes. No measured size wins, so the stage descriptor keeps an
empty placement model and default execution stays with pinned PDAL.

Nsight Compute report `build/profiles/label-duplicates-1m.ncu-rep` profiles
the representative unsigned-byte comparison kernel over 1,000,000 points:
7.36 microseconds duration, 65.93% SM throughput, 14.00% DRAM throughput,
75.75% achieved occupancy, and 100% theoretical occupancy. The kernel has
34.07 percentage points of SM headroom and 86.00 points of DRAM headroom, but
its microsecond-scale duration cannot repay the complete stage/runtime and
host-device publication boundary. Resident reuse, not isolated kernel tuning,
is therefore the next performance lane.

Raw reports and SHA-256 values:

- `build/benchmarks/label-duplicates-hybrid-250k.json`:
  `0e6f50cd5cc2779b6b4f8b55563d754685b73327ea85114e8bf40806f0238a8e`;
- `build/benchmarks/label-duplicates-hybrid-1m.json`:
  `0a589c6cb0cffe7bb2c4c3117053ec04d15c46099388b64c53d74f56d74f96d2`;
- `build/benchmarks/label-duplicates-hybrid-22m.json`:
  `c4ae9dc94351163a8db19b76247be5607e8a4ce59d661239b4db620f94241495`.

## B0021 — Bounded exact SMRF has a negative standalone CUDA gate

- Date: 2026-08-09 (report timestamp 2026-08-10 UTC)
- Source state: `p3-smrf-resident`, parent
  `9dddceff0a3366efb480fd66d4b98a94e534fdfc`; the report records dirty
  working-tree digest
  `6e0c98122b35533831f2cd6d86c807aa8dc09ebf0f1f518ca55ad353b81bdcc7`.
  Pinned upstream is `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`.
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3.73, Linux 7.1.3; exact Release, real SM 89 code,
  CPU governor `powersave`.
- Pipeline: `readers.las -> filters.smrf(cell=25) ->
  writers.las(extra_dims=all)` from `bench/pipelines/smrf.json`. The
  1,000,000-point format-7 input has SHA-256
  `e86d960c3d059fce03a4718fc357183fb77c20d346842be6d8d465972529d02e`;
  return selection produces a 240-cell global raster inside D0083's bounded
  exact envelope.
- Protocol: one warmup plus three measured samples per executable, alternating
  pinned-PDAL/candidate order, frozen time, warm filesystem cache, required
  `hybrid-cuda` execution, and exact artifact/status/stdout/stderr comparison
  for every sample.
- Classification: negative standalone placement gate. It qualifies the forced
  exact implementation but does not support an automatic selector or a
  performance claim.

| Points | Pinned PDAL median (min-max) | Forced CUDA median (min-max) | PDG/PDAL | Output SHA-256 |
| ---: | ---: | ---: | ---: | --- |
| 1,000,000 | 0.313243 s (0.308598-0.316329) | 0.523012 s (0.521645-0.525181) | **0.599x** | `217e8ea8eaa8e0296a74ed0ce044f0a9e088956d316a76d4a1f9525f673223dd` |

Nsight Compute report `build/profiles/smrf-1m.ncu-rep` has SHA-256
`22c2c78cbca568e21237b0442ee438c25e4f2dc1e8a933ef817372603d021be7`.
It records 191 single-block `morphKernel` launches at 2.16 microseconds average,
0.43% average DRAM throughput, 0.08% average SM throughput, and 16.33% achieved
occupancy. The point-parallel minimum-raster kernel takes 148.48 microseconds;
the final classifier takes 36.26 microseconds at 77.37% SM throughput and
85.35% achieved occupancy. The small exact canvas is therefore dominated by
the serial launch chain and process/transfer boundary, not by the final
point-parallel classifier. Kernel fusion, a scalable planner-owned grid, and
resident composition are the appropriate future performance work; no
placement model is added from this result.

Raw report and SHA-256:

- `build/benchmarks/smrf-hybrid-1m.json`:
  `03b35796f2d61f2e4341456d3361e76e9447f5f771375231a62b1a4bfb418641`.

## B0022 — Bounded exact PMF has a negative standalone CUDA gate

- Date: 2026-08-09 (report timestamp 2026-08-10 UTC)
- Source state: `p3-pmf-resident`, parent
  `a8e1ba971b0152d9ffff3e334e663dcc155b2f28`; the report records dirty
  working-tree digest
  `06d766cf6a29a59762e41a1d5cca4061ab5a1d270d8c1fb98dd9380e81577082`.
  Pinned upstream is `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`.
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3.73, Linux 7.1.3; exact Release, real SM 89 code,
  CPU governor `powersave`.
- Pipeline: `readers.las -> filters.pmf(cell_size=25) ->
  writers.las(extra_dims=all)` from `bench/pipelines/pmf.json`. The
  1,000,000-point format-7 input has SHA-256
  `e86d960c3d059fce03a4718fc357183fb77c20d346842be6d8d465972529d02e`;
  the global canvas and progressive schedule fit D0084's bounded exact
  envelope and generate 74 one-block morphology launches.
- Protocol: one warmup plus three measured samples per executable, alternating
  pinned-PDAL/candidate order, frozen time, warm filesystem cache, required
  `hybrid-cuda` execution, and exact artifact/status/stdout/stderr comparison
  for every sample.
- Classification: negative standalone placement gate. It qualifies the forced
  exact implementation but does not support an automatic selector or a
  performance claim.

| Points | Pinned PDAL median (min-max) | Forced CUDA median (min-max) | PDG/PDAL | Output SHA-256 |
| ---: | ---: | ---: | ---: | --- |
| 1,000,000 | 0.305074 s (0.304267-0.305288) | 0.523661 s (0.507948-0.547560) | **0.583x** | `ce443a171c98021fbe1b22d27ad75e3cee786febbd7b5f3ea6109aab817707f2` |

Nsight Compute report `build/profiles/pmf-1m.ncu-rep` has SHA-256
`f67360e497cba29c7ceef4eff38a84594c3a479be45afc94eff4e2e7be28378f`.
It records 91 launches and 489.34 microseconds of kernel time. The 74
single-block morphology launches average 2.19 microseconds, 0.43% DRAM
throughput, 0.07% SM throughput, and 16.10% achieved occupancy. The
point-parallel minimum-raster kernel takes 147.23 microseconds; lookup
validation, equal-minimum source repair, and final filtering/classification
each take at most 31.81 microseconds. The small exact canvas is therefore
dominated by its serial launch chain and process/transfer boundary, not by
point-parallel throughput. Kernel-chain fusion, a scalable planner-owned grid,
and resident composition are the appropriate future performance work; no
placement model is added from this result.

Raw report and SHA-256:

- `build/benchmarks/pmf-hybrid-1m.json`:
  `d6180c608103ed3ff25f824ba5aebc4114ecc0f84b0635500a0008247c39bb38`.

## B0023 — Bounded exact CSF has a negative standalone CUDA gate

- Date: 2026-08-10 (report timestamp 2026-08-10 UTC)
- Source state: `p3-csf-resident` at
  `d2c93163e61f21ff23f7b5e33df302b695a0b119`; the report records dirty
  working-tree digest
  `6a0b343c1f36f74777c30b96f6471752d993e1a539e90cd26e2896f8ac64da2f`.
  Pinned upstream is `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`.
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3.73, Linux 7.1.3; exact Release, real SM 89 code,
  CPU governor `powersave`.
- Pipeline: `readers.las -> filters.csf(smooth=false, iterations=32,
  resolution=25) -> writers.las(extra_dims=all)` from
  `bench/pipelines/csf.json`. The 1,000,000-point format-7 input has SHA-256
  `e86d960c3d059fce03a4718fc357183fb77c20d346842be6d8d465972529d02e`;
  its cloth fits D0085's bounded exact serial-oracle envelope.
- Protocol: one warmup plus three measured samples per executable, alternating
  pinned-PDAL/candidate order, frozen time, warm filesystem cache, required
  `hybrid-cuda` execution, and exact artifact/status/stdout/stderr comparison
  for every sample.
- Classification: negative standalone placement gate. It qualifies the forced
  exact implementation but does not support an automatic selector or a
  performance claim.

| Points | Pinned PDAL median (min-max) | Forced CUDA median (min-max) | PDG/PDAL | Output SHA-256 |
| ---: | ---: | ---: | ---: | --- |
| 1,000,000 | 0.303500 s (0.301668-0.305373) | 1.049117 s (1.001155-1.068897) | **0.289x** | `a3c13a14422a252a1aee9ee92ddeab4f7d3d58456768c84400226c2074f8dada` |

Nsight Compute report `build/profiles/csf-1m.ncu-rep` has SHA-256
`21b7f2ba46ce2b8d00e32056b3e2dad6802edad4e4cee34cfc057a0396e1a5ef`.
The exact one-thread frame kernel takes 218.69 ms at 0.12% SM throughput; the
one-thread raster and source-order void-fill kernel takes 361.55 ms at 0.25%
SM throughput; and serial simulation takes 32.96 ms at 0.13% SM throughput.
The final point-parallel classifier takes 58.88 microseconds at 79.48% SM
throughput, 21.81% DRAM throughput, and 84.28% achieved occupancy. Exact
source-order frame/raster work therefore dominates this bounded lane. A
scalable planner-owned cloth/Grid product and an exact composable kernel-chain
design are the appropriate future work; no placement model is added from this
result.

Raw report and SHA-256:

- `build/benchmarks/csf-hybrid-1m.json`:
  `fb3cda49b5bd1eeabea66a1776a32568b56f8ba7507b29a470891e0861d5423f`.

## B0024 — Bounded exact ELM has a negative standalone CUDA gate

- Date: 2026-08-10 (report timestamp 2026-08-10 UTC)
- Source state: `p3-elm-resident` at
  `bd473a81d22f25d498cd871b721a5ae88009ef3c`; the report records dirty
  working-tree digest
  `1e36fe054a8b08ebdcbe3aa60c34211b43de4fa9fe53cd9df19192391b4b3ddc`
  and nine untracked files. Pinned upstream is
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`.
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3.73, Linux 7.1.3; exact Release, real SM 89 code,
  CPU governor `powersave`.
- Pipeline: `readers.las -> filters.elm(cell=25) ->
  writers.las(extra_dims=all)` from `bench/pipelines/elm.json` (template
  SHA-256 `49616c0fcbae609244ed69bf70e2cfba328905b7f81d5b5c1c5c6e42f4557a73`).
  The 1,000,000-point format-7 input has SHA-256
  `e86d960c3d059fce03a4718fc357183fb77c20d346842be6d8d465972529d02e`;
  its frame fits D0086's bounded exact 4,096-cell envelope.
- Protocol: one warmup plus three measured samples per executable, alternating
  pinned-PDAL/candidate order, frozen time, warm filesystem cache, required
  `hybrid-cuda` execution, and exact artifact/status/stdout/stderr comparison
  for every sample.
- Classification: negative standalone placement gate. It qualifies the forced
  exact implementation but does not support an automatic selector or a
  performance claim.

| Points | Pinned PDAL median (min-max) | Forced CUDA median (min-max) | PDG/PDAL | Output SHA-256 |
| ---: | ---: | ---: | ---: | --- |
| 1,000,000 | 0.481540 s (0.472704-0.483204) | 0.555779 s (0.519601-0.635498) | **0.866x** | `69f25352c7cd26529e157a96afae4c752e18a9d75ca4a61703ad59e76fdf4511` |

Nsight Compute report `build/profiles/elm-1m.ncu-rep` has SHA-256
`1910f9189026462112d9df69e5d2fb817342b9cdd0bcf0466911dcaf64f75dd6`.
It records 29 launches and 470.78 microseconds of total kernel time. Radix-sort
passes total 254.51 microseconds. The finite validator takes 27.17
microseconds at 90.05% DRAM throughput; sort initialization takes 60.32
microseconds at 80.65% SM throughput; cell-key construction takes 62.91
microseconds at 81.13% SM throughput; and the strict per-cell classifier takes
2.78 microseconds. The roughly 74-millisecond median complete-process deficit
therefore lies in process/upload/allocation/output boundaries rather than the
kernel chain. Residency composition and a scalable planner-owned Grid product
are the appropriate future performance work; no placement model is added.

Raw report and SHA-256:

- `build/benchmarks/elm-hybrid-1m.json`:
  `8e22ac8e98cb305fc0b52b49bbf9255032be1ac6e5ed44278bf0d35e6aa3b0aa`.

## B0025 — Exact unique-Z skewness ordering has a positive forced CUDA gate

- Date: 2026-08-10 (report timestamp 2026-08-10 UTC)
- Source state: `p3-skewness-resident` at
  `f9b0293e728ba92439a23cc9345b8f22ad7cbb68`; the report records dirty
  working-tree digest
  `5d28ada3ff3ef86bc5dc77a5930b19bb45e944f7d22db9748d2e209058af4acd`
  and six untracked files. Pinned upstream is
  `f1e35f5c3e416b8c6a2c39966c8205cfae54afe2`.
- Machine/build: AMD Ryzen 9 7900, NVIDIA GeForce RTX 4090 (24,564 MiB),
  driver 610.43.03, CUDA 13.3.73, Linux 7.1.3; exact Release, real SM 89 code,
  NVMe/ext4, CPU governor `powersave`.
- Pipeline: `readers.las -> filters.skewnessbalancing ->
  writers.las(extra_dims=all)` from
  `bench/pipelines/skewnessbalancing.json` (template SHA-256
  `62d2e3479d3692569eb88373d7369a95524ef376265a642caf144d693b34161d`;
  materialized SHA-256
  `35f5a02cd65bf006c9063ef588a1e10d2c9369a92692e8d52734c6d2423f6a80`).
  The deterministic 1,000,000-point format-7 unique-ramp input has SHA-256
  `4851c11fdd15505c3c4381dc5b67e9acb9b1fe7778c8c23be130cf8225e793c9`
  and satisfies D0087's finite physical-binary64, comparator-unique envelope.
- Protocol: one warmup plus three measured samples per executable, alternating
  pinned-PDAL/candidate order, frozen time, warm filesystem cache, required
  `hybrid-cuda` execution, and exact artifact/status/stdout/stderr comparison
  for every sample.
- Classification: positive controlled forced-CUDA gate. It qualifies the
  ordering substep on comparator-unique Z but does not support automatic
  selection, resident composition, or a claim that the complete filter is
  GPU-native.

| Points | Pinned PDAL median (p5-p95) | Forced CUDA median (p5-p95) | PDG/PDAL | Output SHA-256 |
| ---: | ---: | ---: | ---: | --- |
| 1,000,000 | 0.990846 s (0.990716-1.002472) | 0.861619 s (0.839769-0.911322) | **1.150x** | `bdfaabcd16921cf95c66a8000611926a3bf587a810185112526eb25c1f61df80` |

Nsight Compute report `build/profiles/skewnessbalancing-1m.ncu-rep` has
SHA-256
`7190e26c03c2f5de073d05ba0c0aae23386525c72adb4b3265b4cb29783ec27e`.
It records 13 launches and about 255.07 microseconds total kernel time. The
eight radix one-sweep launches total 202.11 microseconds; key gathering takes
18.62 microseconds at 87.60% DRAM throughput and 87.68% achieved occupancy;
the adjacent-equivalence proof takes 10.21 microseconds at 79.95% DRAM
throughput and 81.78% occupancy. The remaining end-to-end time is dominated by
reader/writer, transfer, host recurrence, and full PointView publication
boundaries. Tied-Z input remains upstream work, so no automatic model follows
from this deliberately controlled result.

Raw report and SHA-256:

- `build/benchmarks/skewnessbalancing-hybrid-1m.json`:
  `cd4cb32d3fa5cb734da64d1610349551cb3a51fc220c1dc1e2d20eff707977d1`.
