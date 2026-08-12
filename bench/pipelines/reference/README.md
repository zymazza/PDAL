# Reference pipelines — the speed target (D0208)

These six end-to-end workflows are the product's release criterion. Each is
measured as a complete process, cold and warm cache, against the pinned PDAL
oracle on identical hardware. Wall-clock time here — not native CUDA stage
count — defines progress.

The single-stage pipelines in the parent directory remain useful for
attributing cost inside a workflow, but they are not the goal.

| Id | Shape | Exercises |
| --- | --- | --- |
| `r1-translate` | LAZ -> reproject -> crop -> LAZ | decode/encode dominated; the most common PDAL operation |
| `r2-ground-normalize` | LAZ -> SMRF -> HAG -> LAZ | standard lidar normalization; CUDA currently loses on SMRF |
| `r3-dtm` | LAZ -> SMRF -> ground -> GDAL raster | DEM/DSM production; raster assembly is unaccelerated today |
| `r4-denoise-thin` | LAZ -> outlier -> range -> sample -> LAZ | cleanup/reduction over an already-fast neighborhood path |
| `r5-copc-query` | COPC bounds+resolution query -> stats | cloud-native access, range reads, pushdown |
| `r6-features` | LAZ -> normal + covariance features -> LAZ | ML feature extraction; where the shared kNN gather pays |

`REPLACE_*` bounds placeholders are substituted by the harness from the
fixture's actual extent so the crop and query select a meaningful subset
rather than everything or nothing.

Fixtures are built from the retained uncompressed LAS bench data by
recompressing with the pinned oracle, so no new source data is introduced and
the existing hash-pinned inputs remain authoritative.
