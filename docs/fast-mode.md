# `pdg --fast` (D0261)

`pdg --fast <command> ...` runs any `pdg` command under the **fast contract**.
The flag must be the first argument; the launcher consumes it, arms the
internal `PDG_INTERNAL_FAST_MODE=1` marker for the engine and sibling PDAL,
and dispatches the remaining command exactly as it would without the flag. An
externally supplied `PDG_INTERNAL_FAST_MODE` is removed before the engine
route, so fast mode cannot be switched on from the environment.

## Contract

Relative to the default exact contract (byte-identical artifacts, metadata,
point order, stdout, stderr, and exit status against the pinned PDAL oracle),
fast mode keeps:

- **point records bit-identical and in PDAL's order** for every LAS/LAZ
  artifact (values, attributes, Extra Bytes, record layout, count);
- **non-point artifacts byte-identical** (rasters, JSON/CSV/text outputs);
- **failure still fails**: an error path must exit non-zero and publish no
  output.

and may relax:

- stdout and stderr text (warnings, log lines, progress, program prefix);
- error message text and the exit status value on failure paths;
- LAS header/VLR/EVLR metadata (generating software, dates, system id, VLR set
  and order, LAZ chunk layout), as long as decoded records are identical;
- pipeline `--metadata` and `pdal info` JSON fields other than the point
  records they summarize.

Numeric values are **not** relaxed: kNN tie order and reduction order remain
exact, so fast mode does not by itself admit any CUDA lane the default mode
refuses. Widening the contract (order-insensitive records or numeric
tolerances) is a separate product decision.

## What it changes today

Nothing in routing or output yet: every current route is already exact under
the default contract, so fast mode is behavior-neutral. It exists so that
future optimizations which are record-exact but stream/header-inexact — for
example in-process execution of delegated graphs whose only difference is the
diagnostic program prefix — can be admitted under `--fast` without touching
the default contract. Such an optimization must be gated on
`pdg::cli::fastModeEnabled()` and qualified with the fast comparator below.

## Measuring under the contract

`scripts/pdg/benchmark_reference.py --contract fast` compares LAS/LAZ artifacts
by an ordered point-record digest (`las_record_sha256`: the raw record block
after the header, decoded through the pinned oracle for LAZ) and every other
artifact byte-for-byte; stream hashes are still recorded but do not decide
`exact_outputs`. Reports carry `comparison.contract` and `exact_records`. The
default `--contract exact` is unchanged.

## Tests

`pdg_dispatcher_process_boundary` proves the flag reaches both the oracle and
engine routes with the marker, changes no routing, and that an injected
marker is stripped. `pdg_reference_runner_environment_contract` proves the
comparator accepts identical records under different headers only under the
fast contract and rejects reordered records under both.
