# PDG: the CUDA-native PDAL fork

This branch builds the `pdg` command while preserving the configured PDAL
catalog and a pinned PDAL compatibility oracle. Default mode preserves pinned
PDAL semantics: deterministic outputs are byte-identical and inherently
nondeterministic containers require explicit canonical comparison. An
accelerated path that cannot satisfy that contract falls back. See the
[conformance suite](docs/conformance.md), [`pdg verify`](docs/verification.md),
and [testing strategy](docs/testing-strategy.md) for the public evidence
contracts. Upstream PDAL information follows.

## Profile GPU placement on this machine

Run the calibration command to measure PDG's exact CPU and GPU paths and
write a machine-local placement profile:

```sh
pdg calibrate
```

For placement tuned to representative data, supply a LAS/LAZ file:

```sh
pdg calibrate --input /path/to/tile.laz --points 250000,1000000,4000000
```

PDG then uses the profile automatically, selecting the GPU only where it
measured a complete-process win. Check the active profile without running a
benchmark with `pdg calibrate --status`; preview the calibration plan with
`pdg calibrate --dry-run`. The default profile location is
`~/.config/pdg/placement-profile.json`. See the full
[calibration guide](docs/calibration.md) for quick runs, selected models,
custom output paths, and profile invalidation rules.

# PDAL

PDAL is GDAL for point cloud data. Main website is [https://pdal.org/](https://pdal.org).

## Contributing

* [Mailing list](https://pdal.org/en/stable/community.html#mailing-list)
* [Contributing](https://github.com/PDAL/PDAL/blob/master/CONTRIBUTING.md)
* [Join the chat at https://matrix.to/#/#pdal:osgeo.org](https://matrix.to/#/#pdal:osgeo.org) (mirrored in #pdal on [osgeo.slack.com](http://osgeo.slack.com)

## Build Status

[![OSX](https://github.com/PDAL/PDAL/workflows/OSX/badge.svg)](https://github.com/PDAL/PDAL/actions?query=workflow%3AOSX)
[![Linux](https://github.com/PDAL/PDAL/workflows/Linux/badge.svg)](https://github.com/PDAL/PDAL/actions?query=workflow%3ALinux)
[![Windows](https://github.com/PDAL/PDAL/workflows/Windows/badge.svg)](https://github.com/PDAL/PDAL/actions?query=workflow%3AWindows)
[![Docs](https://readthedocs.org/projects/pdal/badge/?style=plastic)](https://readthedocs.org/projects/pdal/badge/?style=plastic)
[![Conda](https://github.com/PDAL/PDAL/workflows/Conda/badge.svg)](https://github.com/PDAL/PDAL/actions?query=workflow%3AConda)


## References

* [LICENSE](https://github.com/PDAL/PDAL/blob/master/LICENSE.txt)
* [![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.2616780.svg)](https://doi.org/10.5281/zenodo.2616780)
* [Citation](https://github.com/PDAL/PDAL/blob/master/CITATION)
