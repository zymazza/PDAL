# Reports

`b0275-cross-machine-benchmark.html` is the self-contained B0275 report:
the fourteen reference workflows on the reference workstation (exact and
`--fast` contracts), the same workflows on a rented Threadripper PRO 3975WX +
RTX 4090 box (default, CUDA-hybrid, CUDA-hybrid + `--fast`), a 47.5M-point
AHN4 tile on both machines, LAStools timings of comparable jobs, rendered
outputs, the upstream-merge assessment of the CUDA kernels, and (section 7b,
B0276) a 47M / 95M / 190M-point scale ladder on a rented H200. Images are
embedded as data URIs; the same PNGs are kept in `b0275/`.

Regenerate:

```sh
python3 bench/report/build_report.py \
  --local-suite build/benchmarks/b0274-suite3 \
  --fast-local build/benchmarks/b0271-fast-suite2 \
  --box-results build/benchmarks/b0275-box/results \
  --box-machine build/benchmarks/b0275-box/results/machine.txt \
  --lastools-local build/benchmarks/b0275-lastools-local.json \
  --lastools-box build/benchmarks/b0275-box/results/lastools-box.json \
  --renders docs/reports/b0275 --box-renders build/benchmarks/b0275-box/results/renders \
  --ladder-results build/benchmarks/b0276-h200/results-ladder \
  --out docs/reports/b0275-cross-machine-benchmark.html
```

The remote side is `bench/remote/vast_bootstrap.sh`, `vast_run.sh`,
`vast_post.sh`, and `vast_ladder.sh` (the H200 ladder); the LAStools comparison is `bench/lastools/lastools_bench.py`;
renders come from `bench/report/render_outputs.py`. Every number in the report
is traceable to a JSON report under `build/benchmarks/` and to `BENCHMARKS.md`
B0268–B0276.
