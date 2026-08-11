#!/usr/bin/env python3
"""Exact process gate for the explicit one-binary64 direct LAS publisher."""

import json
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile


SKIP = 77


def run(command, environment=None):
    return subprocess.run(
        command,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        env=environment,
        check=False,
    )


def write_json(path, value):
    path.write_text(json.dumps(value), encoding="utf-8")
    return path


def write_fixture_pipeline(path, destination):
    return write_json(path, {"pipeline": [
        {"type": "readers.faux",
         "bounds": "([0,7],[0,3],[0,1])", "mode": "grid"},
        {"type": "filters.assign", "value": [
            "Classification = 1",
            "Classification = 2 WHERE Y == 0",
        ]},
        {"type": "filters.assign", "value": "X = X + Y / 5"},
        {"type": "filters.assign", "value": "Z = X / 1000 + Y"},
        {"type": "writers.las", "filename": str(destination),
         "minor_version": 4, "dataformat_id": 7, "extra_dims": "all"},
    ]})


def write_hag_pipeline(path, source, destination, count=4,
                       extra_dims="all"):
    writer = {"type": "writers.las", "filename": str(destination)}
    if extra_dims is not None:
        writer["extra_dims"] = extra_dims
    return write_json(path, {"pipeline": [
        {"type": "readers.las", "filename": str(source)},
        {"type": "filters.hag_nn", "count": count},
        writer,
    ]})


def write_nndistance_pipeline(path, source, destination, k=10, mode="kth",
                              extra_dims="all"):
    writer = {"type": "writers.las", "filename": str(destination)}
    if extra_dims is not None:
        writer["extra_dims"] = extra_dims
    return write_json(path, {"pipeline": [
        {"type": "readers.las", "filename": str(source)},
        {"type": "filters.nndistance", "mode": mode, "k": k},
        writer,
    ]})


def exact_environment():
    environment = os.environ.copy()
    environment["PDG_EXPERIMENTAL_DIRECT_EXTRA_DOUBLE_OUTPUT"] = "1"
    environment["PDG_REQUIRE_DIRECT_EXTRA_DOUBLE_OUTPUT"] = "1"
    return environment


def experimental_environment():
    environment = os.environ.copy()
    environment["PDG_EXPERIMENTAL_DIRECT_EXTRA_DOUBLE_OUTPUT"] = "1"
    environment.pop("PDG_REQUIRE_DIRECT_EXTRA_DOUBLE_OUTPUT", None)
    return environment


def nndistance_source_environment():
    environment = exact_environment()
    environment["PDG_EXPERIMENTAL_DIRECT_LAS_RESIDENT_SOURCE"] = "1"
    environment["PDG_REQUIRE_DIRECT_LAS_RESIDENT_SOURCE"] = "1"
    environment["PDG_REQUIRE_DIRECT_LAS_RECORD_SUMMARY"] = "1"
    environment["PDG_REQUIRE_NO_DIRECT_LAS_HOST_XYZ"] = "1"
    return environment


def las_layout(path):
    data = path.read_bytes()
    assert data[:4] == b"LASF" and len(data) >= 375, path
    assert not (data[104] & 0x80), "compressed LAS is outside this gate"
    offset = struct.unpack_from("<I", data, 96)[0]
    stride = struct.unpack_from("<H", data, 105)[0]
    count = struct.unpack_from("<Q", data, 247)[0]
    assert offset + count * stride == len(data), path
    return data, offset, stride, count


def rejected_case(root, name, pdg, source, **options):
    output = root / f"{name}.las"
    pipeline = write_hag_pipeline(
        root / f"{name}.json", source, output, **options)
    result = run([str(pdg), "resident", str(pipeline)], exact_environment())
    assert result.returncode != 0, (name, result)
    assert not output.exists(), (name, output)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(
            "usage: resident_extra_double_direct_gpu_test.py PDG PDAL")
    pdg = pathlib.Path(sys.argv[1]).resolve()
    oracle = pathlib.Path(sys.argv[2]).resolve()

    if shutil.which("nvidia-smi") is None:
        print("direct Extra Bytes gate skipped without nvidia-smi",
              file=sys.stderr)
        return SKIP
    gpu = run(["nvidia-smi", "--query-gpu=memory.free",
               "--format=csv,noheader,nounits"])
    if gpu.returncode != 0:
        print("direct Extra Bytes gate skipped without a GPU", file=sys.stderr)
        return SKIP

    with tempfile.TemporaryDirectory(
            prefix="pdg-resident-extra-double-direct-") as temporary:
        root = pathlib.Path(temporary)
        source = root / "source.las"
        fixture = run([
            str(oracle), "pipeline",
            str(write_fixture_pipeline(root / "fixture.json", source)),
        ])
        assert fixture.returncode == 0, fixture.stderr
        source_bytes, source_offset, source_stride, source_count = las_layout(
            source)
        assert (source_offset, source_stride) == (621, 40)
        assert source_count > 4

        candidate_output = root / "candidate.las"
        oracle_output = root / "oracle.las"
        stats_path = root / "candidate-stats.json"
        candidate_pipeline = write_hag_pipeline(
            root / "candidate.json", source, candidate_output)
        oracle_pipeline = write_hag_pipeline(
            root / "oracle.json", source, oracle_output)
        candidate = run([
            str(pdg), "resident", str(candidate_pipeline), "--stats",
            str(stats_path),
        ], exact_environment())
        reference = run([str(oracle), "pipeline", str(oracle_pipeline)])
        assert candidate.returncode == reference.returncode == 0, (
            candidate.returncode, candidate.stderr,
            reference.returncode, reference.stderr)
        assert candidate.stdout == reference.stdout
        assert candidate.stderr == reference.stderr
        assert candidate_output.read_bytes() == oracle_output.read_bytes()

        output_bytes, output_offset, output_stride, output_count = las_layout(
            candidate_output)
        assert (output_offset, output_stride, output_count) == (
            813, 48, source_count)
        assert struct.unpack_from("<H", output_bytes, 395)[0] == 384
        assert output_bytes[429:621] == source_bytes[429:621]
        descriptor = output_bytes[621:813]
        assert descriptor[2] == 10
        assert descriptor[4:21] == b"HeightAboveGround"
        assert descriptor[160:179] == b"Height Above Ground"
        appended = [struct.unpack_from(
            "<Q", output_bytes, output_offset + point * output_stride + 40)[0]
                    for point in range(output_count)]
        assert any(value not in (0, 1 << 63) for value in appended), (
            "fixture must positively exercise binary64 publication")

        report = json.loads(stats_path.read_text(encoding="utf-8"))
        execution = report["execution"]
        assert execution["executor"] == (
            "planner_resident_shared_index_direct_las"), execution
        assert execution["direct_las_output"] is True, execution
        assert execution["direct_extra_double_output"] is True, execution
        assert execution["terminal_spill_elided"] is True, execution
        assert execution["selected_regions"] == [0], execution
        assert execution["selected_stage_ids"] == [1], execution
        assert execution["resident_preflight"]["accepted"] is True, execution
        assert execution["index_builds"] == {
            "predicted": 1, "observed": 1, "matches_prediction": True,
        }, execution["index_builds"]
        assert execution["boundary_accounting_matches_prediction"] is True, (
            execution)
        assert execution["totals"]["boundary_spill"] == {
            "bytes": 0, "count": 0, "packing_bytes": 0,
        }, execution["totals"]
        assert execution["totals"]["fallback_boundary"] == {
            "bytes": 0, "count": 0, "packing_bytes": 0,
        }, execution["totals"]
        assert report["placement"]["reason"] == "uncalibrated_stage", report

        experimental_output = root / "experimental-only.las"
        experimental_stats = root / "experimental-only-stats.json"
        experimental_pipeline = write_hag_pipeline(
            root / "experimental-only.json", source, experimental_output)
        experimental = run([
            str(pdg), "resident", str(experimental_pipeline), "--stats",
            str(experimental_stats),
        ], experimental_environment())
        assert experimental.returncode == 0, experimental.stderr
        assert experimental_output.read_bytes() == oracle_output.read_bytes()
        experimental_report = json.loads(
            experimental_stats.read_text(encoding="utf-8"))
        assert experimental_report["execution"][
            "direct_extra_double_output"] is True, experimental_report

        unforced_output = root / "unforced.las"
        unforced_pipeline = write_hag_pipeline(
            root / "unforced.json", source, unforced_output)
        unforced_environment = os.environ.copy()
        unforced_environment.pop(
            "PDG_EXPERIMENTAL_DIRECT_EXTRA_DOUBLE_OUTPUT", None)
        unforced_environment.pop("PDG_REQUIRE_DIRECT_EXTRA_DOUBLE_OUTPUT",
                                 None)
        unforced = run([
            str(pdg), "resident", str(unforced_pipeline),
        ], unforced_environment)
        assert unforced.returncode == 0, unforced.stderr
        assert unforced_output.read_bytes() == oracle_output.read_bytes()

        unsupported_source = root / "unsupported-descriptor.las"
        unsupported_bytes = bytearray(source_bytes)
        unsupported_bytes[433] = ord("P")
        unsupported_source.write_bytes(unsupported_bytes)
        unsupported_candidate_output = root / "unsupported-candidate.las"
        unsupported_oracle_output = root / "unsupported-oracle.las"
        unsupported_candidate_pipeline = write_hag_pipeline(
            root / "unsupported-candidate.json", unsupported_source,
            unsupported_candidate_output)
        unsupported_oracle_pipeline = write_hag_pipeline(
            root / "unsupported-oracle.json", unsupported_source,
            unsupported_oracle_output)
        unsupported_candidate = run([
            str(pdg), "resident", str(unsupported_candidate_pipeline),
        ], experimental_environment())
        unsupported_oracle = run([
            str(oracle), "pipeline", str(unsupported_oracle_pipeline),
        ])
        assert unsupported_candidate.returncode == (
            unsupported_oracle.returncode) == 0, (
                unsupported_candidate.stderr, unsupported_oracle.stderr)
        assert unsupported_candidate.stdout == unsupported_oracle.stdout
        assert unsupported_candidate.stderr == unsupported_oracle.stderr
        assert unsupported_candidate_output.read_bytes() == (
            unsupported_oracle_output.read_bytes())

        nnd_candidate_output = root / "nnd-candidate.las"
        nnd_oracle_output = root / "nnd-oracle.las"
        nnd_stats = root / "nnd-candidate-stats.json"
        nnd_candidate_pipeline = write_nndistance_pipeline(
            root / "nnd-candidate.json", source, nnd_candidate_output)
        nnd_oracle_pipeline = write_nndistance_pipeline(
            root / "nnd-oracle.json", source, nnd_oracle_output)
        nnd_candidate = run([
            str(pdg), "resident", str(nnd_candidate_pipeline), "--stats",
            str(nnd_stats),
        ], exact_environment())
        nnd_oracle = run([
            str(oracle), "pipeline", str(nnd_oracle_pipeline),
        ])
        assert nnd_candidate.returncode == nnd_oracle.returncode == 0, (
            nnd_candidate.stderr, nnd_oracle.stderr)
        assert nnd_candidate.stdout == nnd_oracle.stdout
        assert nnd_candidate.stderr == nnd_oracle.stderr
        assert nnd_candidate_output.read_bytes() == (
            nnd_oracle_output.read_bytes())
        nnd_bytes, nnd_offset, nnd_stride, nnd_count = las_layout(
            nnd_candidate_output)
        assert (nnd_offset, nnd_stride, nnd_count) == (813, 48, source_count)
        nnd_descriptor = nnd_bytes[621:813]
        assert nnd_descriptor[2] == 10
        assert nnd_descriptor[4:14] == b"NNDistance"
        assert nnd_descriptor[160:192] == (
            b"Distance metric related to a poi")
        nnd_values = [struct.unpack_from(
            "<Q", nnd_bytes, nnd_offset + point * nnd_stride + 40)[0]
                      for point in range(nnd_count)]
        assert any(value != 0 for value in nnd_values)
        nnd_report = json.loads(nnd_stats.read_text(encoding="utf-8"))
        nnd_execution = nnd_report["execution"]
        assert nnd_execution["executor"] == (
            "planner_resident_shared_index_direct_las"), nnd_execution
        assert nnd_execution["direct_extra_double_output"] is True
        assert nnd_execution["terminal_spill_elided"] is True
        assert nnd_execution["index_builds"] == {
            "predicted": 1, "observed": 1, "matches_prediction": True,
        }
        assert nnd_execution["totals"]["boundary_spill"]["count"] == 0

        nnd_source_output = root / "nnd-source.las"
        nnd_source_stats = root / "nnd-source-stats.json"
        nnd_source_pipeline = write_nndistance_pipeline(
            root / "nnd-source.json", source, nnd_source_output)
        nnd_source = run([
            str(pdg), "resident", str(nnd_source_pipeline), "--stats",
            str(nnd_source_stats),
        ], nndistance_source_environment())
        assert nnd_source.returncode == 0, nnd_source.stderr
        assert nnd_source.stdout == nnd_oracle.stdout
        assert nnd_source.stderr == nnd_oracle.stderr
        assert nnd_source_output.read_bytes() == (
            nnd_oracle_output.read_bytes())
        nnd_source_report = json.loads(
            nnd_source_stats.read_text(encoding="utf-8"))
        nnd_source_execution = nnd_source_report["execution"]
        assert nnd_source_execution["direct_las_resident_source"] is True
        assert nnd_source_execution["direct_las_record_summary"] is True
        assert nnd_source_execution["direct_las_host_xyz_mirror"] is False
        assert nnd_source_execution["direct_extra_double_output"] is True
        assert nnd_source_execution["index_builds"] == {
            "predicted": 1, "observed": 1, "matches_prediction": True,
        }

        nnd_disabled_output = root / "nnd-source-disabled.las"
        nnd_disabled_pipeline = write_nndistance_pipeline(
            root / "nnd-source-disabled.json", source, nnd_disabled_output)
        nnd_disabled_environment = nndistance_source_environment()
        nnd_disabled_environment[
            "PDG_DISABLE_DIRECT_LAS_RESIDENT_SOURCE"] = "1"
        nnd_disabled = run([
            str(pdg), "resident", str(nnd_disabled_pipeline),
        ], nnd_disabled_environment)
        assert nnd_disabled.returncode != 0, nnd_disabled
        assert not nnd_disabled_output.exists()

        nnd_unsupported_source_output = root / "nnd-source-unsupported.las"
        nnd_unsupported_source_pipeline = write_nndistance_pipeline(
            root / "nnd-source-unsupported.json", unsupported_source,
            nnd_unsupported_source_output)
        nnd_unsupported_source = run([
            str(pdg), "resident", str(nnd_unsupported_source_pipeline),
        ], nndistance_source_environment())
        assert nnd_unsupported_source.returncode != 0, (
            nnd_unsupported_source)
        assert not nnd_unsupported_source_output.exists()

        for name, options in (
                ("nnd-average", {"mode": "avg"}),
                ("nnd-k9", {"k": 9}),
                ("nnd-no-extra", {"extra_dims": None})):
            output = root / f"{name}.las"
            pipeline = write_nndistance_pipeline(
                root / f"{name}.json", source, output, **options)
            rejected = run([
                str(pdg), "resident", str(pipeline),
            ], exact_environment())
            assert rejected.returncode != 0, (name, rejected)
            assert not output.exists(), (name, output)

        nnd_fallback_output = root / "nnd-fallback.las"
        nnd_fallback_oracle_output = root / "nnd-fallback-oracle.las"
        nnd_fallback_pipeline = write_nndistance_pipeline(
            root / "nnd-fallback.json", source, nnd_fallback_output,
            mode="avg")
        nnd_fallback_oracle_pipeline = write_nndistance_pipeline(
            root / "nnd-fallback-oracle.json", source,
            nnd_fallback_oracle_output, mode="avg")
        nnd_fallback = run([
            str(pdg), "resident", str(nnd_fallback_pipeline),
        ], experimental_environment())
        nnd_fallback_oracle = run([
            str(oracle), "pipeline", str(nnd_fallback_oracle_pipeline),
        ])
        assert nnd_fallback.returncode == nnd_fallback_oracle.returncode == 0
        assert nnd_fallback.stdout == nnd_fallback_oracle.stdout
        assert nnd_fallback.stderr == nnd_fallback_oracle.stderr
        assert nnd_fallback_output.read_bytes() == (
            nnd_fallback_oracle_output.read_bytes())

        rejected_case(root, "changed-count", pdg, source, count=3)
        rejected_case(root, "missing-extra-dims", pdg, source,
                      extra_dims=None)
        rejected_case(root, "named-extra-dims", pdg, source,
                      extra_dims="HeightAboveGround=double")

        existing_output = root / "existing.las"
        existing_output.write_bytes(b"sentinel")
        existing_pipeline = write_hag_pipeline(
            root / "existing.json", source, existing_output)
        existing = run([
            str(pdg), "resident", str(existing_pipeline),
        ], exact_environment())
        assert existing.returncode != 0, existing
        assert existing_output.read_bytes() == b"sentinel"
        assert not list(root.glob("*.pdg-resident-output-*")), root
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
