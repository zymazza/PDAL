#!/usr/bin/env python3
"""Physical exact gate for the calibrated eigen-family composition."""

import argparse
import hashlib
import json
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile


SKIP = 77
GIB = 1024 * 1024 * 1024


def run(command, environment=None):
    return subprocess.run(command, text=True, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, env=environment)


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(8 * 1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def assert_identical(left, right):
    offset = 0
    with left.open("rb") as left_stream, right.open("rb") as right_stream:
        while True:
            left_block = left_stream.read(1024 * 1024)
            right_block = right_stream.read(1024 * 1024)
            if left_block == right_block:
                if not left_block:
                    return
                offset += len(left_block)
                continue
            common = min(len(left_block), len(right_block))
            for index in range(common):
                if left_block[index] != right_block[index]:
                    raise AssertionError(
                        f"first output difference at byte {offset + index}: "
                        f"candidate=0x{left_block[index]:02x}, "
                        f"oracle=0x{right_block[index]:02x}")
            raise AssertionError(
                f"output sizes differ after byte {offset + common}: "
                f"candidate={left.stat().st_size}, oracle={right.stat().st_size}")


def las_point_count(path):
    with path.open("rb") as stream:
        header = stream.read(255)
    if len(header) < 227 or header[:4] != b"LASF":
        raise AssertionError(f"not a LAS file: {path}")
    if header[104] & 0x80:
        raise AssertionError("physical gate requires uncompressed LAS")
    legacy = struct.unpack_from("<I", header, 107)[0]
    if len(header) >= 255:
        extended = struct.unpack_from("<Q", header, 247)[0]
        if extended:
            return extended
    return legacy


def mem_available_bytes():
    for line in pathlib.Path("/proc/meminfo").read_text(
            encoding="utf-8").splitlines():
        if line.startswith("MemAvailable:"):
            return int(line.split()[1]) * 1024
    raise AssertionError("MemAvailable missing from /proc/meminfo")


def write_pipeline(path, source, destination):
    stages = [
        {"type": "readers.las", "filename": str(source)},
        {"type": "filters.normal", "knn": 12, "always_up": False},
        {"type": "filters.eigenvalues", "knn": 12, "normalize": True},
        {"type": "filters.covariancefeatures", "knn": 12,
         "mode": "raw", "feature_set": "dimensionality"},
        {"type": "filters.assign", "value": [
            "Classification = Linearity * 10",
            "Intensity = Curvature * 1000",
            "UserData = Eigenvalue0 * 100",
        ]},
        {"type": "writers.las", "filename": str(destination)},
    ]
    path.write_text(json.dumps({"pipeline": stages}), encoding="utf-8")
    return path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("pdg", type=pathlib.Path)
    parser.add_argument("oracle", type=pathlib.Path)
    args = parser.parse_args()

    configured = os.environ.get("PDG_EIGEN_FAMILY_LAS_FILE")
    expected_hash = os.environ.get("PDG_EIGEN_FAMILY_LAS_SHA256")
    if not configured or not expected_hash:
        print("set PDG_EIGEN_FAMILY_LAS_FILE and "
              "PDG_EIGEN_FAMILY_LAS_SHA256 for the physical gate",
              file=sys.stderr)
        return SKIP
    source = pathlib.Path(configured).resolve()
    if not source.is_file() or source.suffix.lower() != ".las":
        raise AssertionError("PDG_EIGEN_FAMILY_LAS_FILE must name a LAS file")
    if sha256(source) != expected_hash.lower():
        raise AssertionError("physical eigen-family source hash mismatch")
    points = las_point_count(source)
    if not 250_000 <= points <= 16_000_000:
        raise AssertionError("physical source is outside calibrated cardinality")
    if mem_available_bytes() < 8 * GIB:
        print("eigen-family gate skipped below 8 GiB MemAvailable",
              file=sys.stderr)
        return SKIP
    gpu = run(["nvidia-smi", "--query-gpu=memory.free",
               "--format=csv,noheader,nounits"])
    if gpu.returncode != 0 or int(gpu.stdout.splitlines()[0]) < 2048:
        print("eigen-family gate skipped without 2 GiB free VRAM",
              file=sys.stderr)
        return SKIP

    with tempfile.TemporaryDirectory(prefix="pdg-eigen-family-") as temporary:
        root = pathlib.Path(temporary)
        candidate_output = root / "candidate.las"
        oracle_output = root / "oracle.las"
        stats_path = root / "stats.json"
        candidate_pipeline = write_pipeline(
            root / "candidate.json", source, candidate_output)
        oracle_pipeline = write_pipeline(
            root / "oracle.json", source, oracle_output)
        environment = os.environ.copy()
        environment["PDG_REQUIRE_NEIGHBORHOOD_REUSE"] = "1"
        environment["PDG_REQUIRE_NEIGHBORHOOD_EIGENSYSTEM_REUSE"] = "13"
        candidate = run([
            str(args.pdg), "resident", str(candidate_pipeline),
            "--stats", str(stats_path),
        ], environment)
        reference = run([
            str(args.oracle), "pipeline", str(oracle_pipeline),
        ], environment)
        assert candidate.returncode == reference.returncode == 0, (
            candidate, reference)
        assert candidate.stdout == reference.stdout, (candidate, reference)
        assert candidate.stderr == reference.stderr, (candidate, reference)
        assert_identical(candidate_output, oracle_output)

        stats = json.loads(stats_path.read_text(encoding="utf-8"))
        placement = stats["placement"]
        assert placement["available"] is True, placement
        assert placement["choice"] == "device", placement
        assert placement["selected_region_count"] == 1, placement
        execution = stats["execution"]
        assert execution["executor"] == "planner_resident_shared_index", (
            execution)
        assert execution["direct_las_output"] is False, execution
        # B0072's coefficients came from forced hybrid composition. One
        # repeated resident cardinality qualifies this 1M pipeline, but the
        # model-wide executor-provenance flag stays false until B0074 replaces
        # the complete calibration ladder with resident-mode rows.
        assert execution[
            "selected_device_calibration_matches_executor"] is False, execution
        assert execution["rewrite_executable"] is True, execution
        assert execution["resident_preflight"]["accepted"] is True, execution
        assert execution["selected_regions"] == [0], execution
        assert execution["selected_stage_ids"] == [1, 2, 3, 4], execution
        assert execution["index_builds"] == {
            "predicted": 1, "observed": 1, "matches_prediction": True,
        }, execution["index_builds"]
        kinds = [event["kind"] for event in execution["events"]]
        assert kinds.count("index_build") == 1, kinds
        assert kinds.count("device_region_begin") == 1, kinds
        assert kinds.count("device_region_end") == 1, kinds
        assert execution["exact_host_repair"]["repaired_rows"] == 0, execution
        assert execution["exact_device_repair"]["repaired_rows"] == 0, (
            execution)
        print(json.dumps({
            "points": points,
            "output_bytes": candidate_output.stat().st_size,
            "output_sha256": sha256(candidate_output),
            "warning_sha256": hashlib.sha256(
                candidate.stderr.encode("utf-8")).hexdigest(),
            "index_builds": execution["index_builds"],
            "calibration_matches_executor": execution[
                "selected_device_calibration_matches_executor"],
        }, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
