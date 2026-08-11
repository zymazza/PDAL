#!/usr/bin/env python3
"""Exact process gate for the opt-in direct-LAS neighborclassifier lane."""

import json
import os
import pathlib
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


def write_pipeline(path, source, destination, k=7):
    path.write_text(json.dumps({"pipeline": [
        {"type": "readers.las", "filename": str(source)},
        {"type": "filters.neighborclassifier", "k": k},
        {"type": "writers.las", "filename": str(destination)},
    ]}), encoding="utf-8")
    return path


def exact_environment():
    environment = os.environ.copy()
    environment["PDG_EXPERIMENTAL_DIRECT_CLASSIFICATION_OUTPUT"] = "1"
    environment["PDG_REQUIRE_DIRECT_RESIDENT_LAS_OUTPUT"] = "1"
    environment["PDG_REQUIRE_DIRECT_LAS_RESIDENT_SOURCE"] = "1"
    environment["PDG_REQUIRE_DIRECT_LAS_RECORD_SUMMARY"] = "1"
    environment["PDG_REQUIRE_NO_DIRECT_LAS_HOST_XYZ"] = "1"
    return environment


def classifications(path):
    data = path.read_bytes()
    assert data[:4] == b"LASF" and len(data) >= 227, path
    point_offset = struct.unpack_from("<I", data, 96)[0]
    point_format = data[104] & 0x0f
    assert not (data[104] & 0x80), "compressed LAS is outside this gate"
    stride = struct.unpack_from("<H", data, 105)[0]
    count = (struct.unpack_from("<Q", data, 247)[0]
             if data[25] >= 4
             else struct.unpack_from("<I", data, 107)[0])
    assert point_offset + count * stride <= len(data), path
    result = []
    for point in range(count):
        record = point_offset + point * stride
        value = data[record + (15 if point_format <= 5 else 16)]
        if point_format <= 5:
            value &= 0x1f
            if value == 12:
                value = 0
        result.append(value)
    return result


def main():
    if len(sys.argv) != 4:
        raise SystemExit(
            "usage: resident_neighborclassifier_direct_gpu_test.py "
            "PDG PDAL INPUT")
    pdg = pathlib.Path(sys.argv[1]).resolve()
    oracle = pathlib.Path(sys.argv[2]).resolve()
    source = pathlib.Path(sys.argv[3]).resolve()

    with tempfile.TemporaryDirectory(
            prefix="pdg-resident-neighborclassifier-direct-") as temporary:
        root = pathlib.Path(temporary)
        probe_output = root / "probe.las"
        probe_stats = root / "probe-stats.json"
        probe_pipeline = write_pipeline(
            root / "probe.json", source, probe_output)
        probe = run([
            str(pdg), "resident", str(probe_pipeline), "--stats",
            str(probe_stats),
        ])
        assert probe.returncode == 0, probe.stderr
        placement = json.loads(
            probe_stats.read_text(encoding="utf-8"))["placement"]
        if (not placement["available"] and
                placement["unavailable_reason"] == "profile_not_exact"):
            print("exact resident placement profile is unavailable",
                  file=sys.stderr)
            return SKIP

        candidate_output = root / "candidate.las"
        oracle_output = root / "oracle.las"
        candidate_stats = root / "candidate-stats.json"
        candidate_pipeline = write_pipeline(
            root / "candidate.json", source, candidate_output)
        oracle_pipeline = write_pipeline(
            root / "oracle.json", source, oracle_output)
        candidate = run([
            str(pdg), "resident", str(candidate_pipeline), "--stats",
            str(candidate_stats),
        ], exact_environment())
        reference = run([
            str(oracle), "pipeline", str(oracle_pipeline),
        ])
        assert candidate.returncode == reference.returncode == 0, (
            candidate.returncode, candidate.stderr,
            reference.returncode, reference.stderr)
        assert candidate.stdout == reference.stdout
        assert candidate.stderr == reference.stderr
        assert candidate_output.read_bytes() == oracle_output.read_bytes()
        assert classifications(candidate_output) != classifications(source), (
            "fixture must positively exercise Classification publication")

        report = json.loads(candidate_stats.read_text(encoding="utf-8"))
        execution = report["execution"]
        assert execution["executor"] == (
            "planner_resident_shared_index_direct_las"), execution
        assert execution["direct_las_output"] is True, execution
        assert execution["direct_las_resident_source"] is True, execution
        assert execution["direct_las_record_summary"] is True, execution
        assert execution["direct_las_host_xyz_mirror"] is False, execution
        assert execution[
            "selected_device_calibration_matches_executor"] is False, (
                execution)
        assert report["placement"]["reason"] == "uncalibrated_stage", report
        assert execution["index_builds"] == {
            "matches_prediction": True,
            "observed": 1,
            "predicted": 1,
        }, execution["index_builds"]
        repair = execution["exact_host_repair"]["neighborclassifier"]
        assert repair == {
            "ambiguous_rows": 0,
            "incomplete_rows": 0,
            "kd3_used": False,
            "kd3_uses": 0,
            "repaired_rows": 0,
            "seconds": 0.0,
        }, repair

        outside_output = root / "outside.las"
        outside_pipeline = write_pipeline(
            root / "outside.json", source, outside_output, k=8)
        outside = run([
            str(pdg), "resident", str(outside_pipeline),
        ], exact_environment())
        assert outside.returncode != 0, outside
        assert not outside_output.exists()

        disabled_output = root / "disabled.las"
        disabled_pipeline = write_pipeline(
            root / "disabled.json", source, disabled_output)
        disabled_environment = exact_environment()
        disabled_environment["PDG_DISABLE_DIRECT_LAS_RESIDENT_SOURCE"] = "1"
        disabled = run([
            str(pdg), "resident", str(disabled_pipeline),
        ], disabled_environment)
        assert disabled.returncode != 0, disabled
        assert "required direct LAS resident source path was not used" in (
            disabled.stderr), disabled.stderr
        assert not disabled_output.exists()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
