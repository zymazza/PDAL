# `filters.info`

Status: exact native host implementation; option-free CUDA bounds/count path
implemented but not yet qualified for automatic use.

The host implementation preserves the pinned PDAL metadata schema, dimension
order, selected-point packing, nearest-query ordering and ties, empty input,
stream/standard behavior, diagnostics, and the historical three-coordinate
query parser behavior. The JSON `p` alias remains delegated because the pinned
pipeline parser rejects it even though the argument declaration advertises it.

The CUDA envelope currently covers the option-free form. A fused reduction
computes count and all six XYZ extrema in one device pipeline. It preserves
BOX3D initial sentinels, strict comparisons, NaNs, infinities, signed-zero bit
patterns, first global index on ties, LAS integer coordinate decoding, and
ordered merges across chunks. `point` and `query` continue through the exact
host backend until device point gathering and nearest selection have their own
complete differentials.

Automatic replacement is disabled. Internal `PDG_EXPERIMENTAL_CUDA_HYBRID`
and `PDG_REQUIRE_CUDA_HYBRID` gates exist for hardware validation. Promotion
requires an RTX 4090 process differential, memcheck, initcheck, racecheck,
synccheck, a large local-corpus run, and a same-machine break-even result.

Current evidence:

- 20 exact complete-process cases in Debug, Release, and ASan/UBSan;
- host units for special values, signed zero, coordinate decode, count, and
  chunk merging;
- a 21,970,934-point host differential with exact 790,955,889-byte LAS and
  25,937-byte metadata artifacts;
- CUDA Debug and Release compilation of a 131,103-point host/device property;
- device runtime and performance gates remain pending because this sandbox has
  no CUDA device node.
