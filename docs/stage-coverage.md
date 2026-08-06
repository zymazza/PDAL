# Functional and GPU-native stage coverage

PDAL-GPU is the PDAL fork itself, not a separate reduced-functionality point
processor. The `pdg` executable follows a three-level execution policy:

1. use a specialized exact CUDA or mapped-host path when its full pipeline is
   proven compatible;
2. otherwise replace compatible point-local regions inside the original PDAL
   pipeline and execute every surrounding stage through the same
   `PipelineManager`;
3. otherwise execute the sibling pinned `pdal` binary with the original argv.

This policy separates two questions that must not be conflated:

- **Functional coverage:** can a valid configured PDAL command or pipeline run?
- **GPU-native coverage:** does a measured region of that command currently run
  on CUDA?

The answer to the first question is yes for every driver and application in the
configured fork. The second answer expands stage by stage and is reported
below without calling a host fallback GPU-native.

## Configured catalog snapshot

On the 2026-08-06 reference build, `pdg --drivers` reports the same 122 drivers
as the sibling PDAL executable:

| Driver family | Configured | Available through `pdg` | GPU-native now |
| --- | ---: | ---: | ---: |
| Filters | 84 | 84 | 5 |
| Readers | 24 | 24 | 1 direct format family |
| Writers | 14 | 14 | 1 direct format family |
| Total | 122 | 122 | See execution paths below |

Optional plugins disabled at CMake configuration time are not counted in the
122. They are also absent from the sibling PDAL build. The full optional-plugin
dependency matrix remains an F0/P5 release task.

## Execution paths

| Path | Current coverage | Compatibility behavior | Validation |
| --- | --- | --- | --- |
| Direct CUDA LAS | Uncompressed LAS formats 0–3 and 6–8 through the exact default format-7 writer; ordered `filters.assign`, `filters.ferry`, `filters.expression`, `filters.range`, and single-bounds `filters.crop` regions | Stable point order after filtering, exact header/bounds/return summaries, atomic no-overwrite publication | Generated all-format/chunk matrices, exact process differentials, large all-pass and selective differentials, four Compute Sanitizer tools |
| In-process CUDA region | Contiguous assign/ferry/expression/range/single-bounds-crop regions within otherwise ordinary linear PDAL pipelines | Original reader, host filters, writer, options, and stage order remain intact; only a proven region is replaced | Host/CUDA differentials through LAS/LAZ, BPF, PLY, PCD, and text readers; sorted COPC standard-mode differential |
| In-process host region | The same point-program region when CUDA is unsupported or below its performance gate | Uses the exact host VM and stable host compaction without changing the rest of the PDAL graph | Host reader matrix and ASan/UBSan |
| Mapped-host LAS | Exact default translation and exact assign/ferry programs where the specialized host path wins | Byte-identical canonical writer output | Generated LAS matrix and large process differentials |
| Unchanged PDAL | Every other configured stage, option, application, plugin, graph shape, I/O format, and failure path | Original PDAL implementation receives the original command or remains an untouched stage in the hybrid graph | 142/142 published upstream PDAL tests plus fallback process differentials |

The generic packed bridge exposes a `FixedPointTable` batch as one packed AoS
transfer, transposes only touched dimensions on device, keeps custom
intermediates in device SoA storage, and repacks only written dimensions. This
prevents a CUDA region from degenerating into a per-field/per-point host copy.
The direct LAS path removes the generic PointView boundary entirely when the
whole I/O envelope is proven.

## Exact point-program coverage

The following stages are GPU-native in their documented exact option envelope:

- `filters.assign`: ordered statements, conditions, custom intermediates, and
  the bounded arithmetic/logical expression VM;
- `filters.ferry`: mappings that preserve PDAL layout resolution and source
  semantics;
- `filters.expression`: stable filtering with the exact conditional VM;
- `filters.range`: grouped bounds, negation, inclusive/exclusive endpoints,
  and NaN behavior lowered to the same predicate primitive;
- `filters.crop`: one 2D or 3D bounds string, optional Boolean `outside`,
  inclusive faces, stable compaction, and PDAL-compatible NaN behavior.

Unsupported expression functions, type-widening ferry mappings, unproven
coordinate/layout semantics, multi-bounds or geometry/SRS crop variants,
unstable reader order, option-rich variants, or non-linear/tagged graphs remain
on PDAL. Eligibility is checked before point data or output is emitted.
Failures are part of compatibility: for example, a value-dependent PDAL ferry
conversion failure must not become a successful CUDA result.

## Next native waves

The implementation queue is organized by reusable primitives, not by isolated
demos:

1. finish simple point maps, culls, ordered selection, and exact reductions;
2. add radix ordering and shared reduction primitives;
3. build the one persistent spatial index used by every neighborhood stage;
4. port feature, terrain, clustering, geometry, and raster families on those
   primitives;
5. add native LAZ/COPC/EPT and broader writer paths while retaining the PDAL
   bridge for long-tail formats.

Each new native entry requires option/error parity, an exact process
differential, schedule perturbation, sanitizer coverage, and a same-machine
break-even result before automatic selection. Functional availability never
waits for that port: unchanged PDAL remains the compatibility implementation.

## Reproducing the coverage gates

```sh
build/pdg-cuda-release/bin/pdg --drivers

ctest --test-dir build/pdg-host-debug --output-on-failure
ctest --test-dir build/pdg-cuda-debug --output-on-failure

cmake --build --preset pdal-upstream-tests
ctest --preset pdal-upstream-tests
```

The upstream preset is sequential because some official tests share fixture
paths. Its STAC/EPT/COPC cases require access to the public network fixtures.
See `docs/testing-strategy.md` for the complete differential and sanitizer
matrix.
