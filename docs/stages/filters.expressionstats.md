# `filters.expressionstats`

Status: exact native host implementation; finite-target CUDA histogram path
physically qualified for forced use. Automatic selection awaits a clean-tree
release benchmark and resident-plan integration.

The host implementation preserves pinned PDAL expression preparation,
canonical expression strings, lexicographic statistic order, numeric bin
order, overlapping expressions, duplicate counts, empty statistic entries,
custom dimensions, NaN map behavior, stream/standard execution, metadata, and
errors.

The CUDA envelope gathers only the target and predicate-read dimensions as
binary64 columns, evaluates the existing exact predicate VM, performs stable
device selection, radix-sorts selected values with original indices, and uses
reduce-by-key to emit only compact bins. Each bin retains the first matching
global index, so equivalent `+0` and `-0` keys use the same bit representation
as ordered `std::map<double>` insertion. Nonfinite targets and predicates
outside the exact VM use the host implementation.

Automatic replacement is disabled. Internal `PDG_EXPERIMENTAL_CUDA_HYBRID`
and `PDG_REQUIRE_CUDA_HYBRID` gates exist for differential validation. The
physical correctness and dirty-tree performance prerequisites are complete;
promotion still requires an accepted clean-tree benchmark and a conservative
selector gate. A later resident-plan path must remove the current host gather
and H2D boundary when adjacent native stages already own the required columns.

Current evidence:

- 19 exact host/fallback complete-process cases in Debug, Release, and
  ASan/UBSan;
- ten forced-CUDA complete-process cases covering standard and streaming
  execution, overlapping predicates, custom intermediates, no-match bins,
  multi-view composition, and exact metadata order;
- host units for map order, counts, signed zero, empty matches, nonfinite
  rejection, and predicate eligibility;
- a 21,970,934-point host differential with exact 790,955,889-byte LAS and
  15,242-byte metadata artifacts;
- a passing physical 131,103-point host/device property on the RTX 4090;
- zero memcheck/initcheck/synccheck errors and zero racecheck hazards for the
  direct property; the ten-case process matrix is also clean under memcheck
  and racecheck, with successful initcheck and synccheck runs;
- byte-identical dirty-tree complete-process diagnostics: ten alternating
  samples at 1,000,000 points measure 0.633 s CUDA versus 0.798 s pinned PDAL
  (1.260x), while the optimized PDG host path takes 0.779 s; one-shot exact
  trials measure 2.346x at 21,970,934 ALS points, 1.911x on the 5,114,283-point
  snow-road-twin cloud, and 2.375x on a 36,772,046-point VEIL LAZ tile.

The reports remain unaccepted diagnostics because the development tree is
dirty. Inputs below the measured crossover and all unsupported envelopes keep
the host implementation; `filters.stats` and option-free `filters.info` also
remain host-selected because their standalone forced-CUDA trials lost at both
250,000 and 21,970,934 points.
