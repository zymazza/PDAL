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
