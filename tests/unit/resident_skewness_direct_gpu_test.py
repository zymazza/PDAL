#!/usr/bin/env python3
"""Exact process gate for the direct-LAS skewness composition endpoint."""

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


def assert_no_direct_output_temp(output):
    assert not list(output.parent.glob(
        output.name + ".pdg-resident-output-*")), output


def las_layout(path):
    data = path.read_bytes()
    assert data[:4] == b"LASF" and len(data) >= 227, path
    point_offset = struct.unpack_from("<I", data, 96)[0]
    point_format = data[104] & 0x0f
    assert not (data[104] & 0x80), "compressed input is outside this gate"
    point_stride = struct.unpack_from("<H", data, 105)[0]
    point_count = (struct.unpack_from("<Q", data, 247)[0]
                   if data[25] >= 4 else struct.unpack_from("<I", data, 107)[0])
    assert point_offset + point_count * point_stride <= len(data), path
    return point_offset, point_format, point_stride, point_count


def exact_environment():
    environment = os.environ.copy()
    environment["PDG_REQUIRE_DIRECT_SKEWNESS_COMPOSITION"] = "1"
    return environment


def write_text_source(path, points, target):
    path.write_text("X,Y,Z,Classification\n" + "\n".join(
        f"{x},{y},{z},{classification}" for x, y, z, classification in points
    ) + "\n", encoding="utf-8")
    return target


def write_source_pipeline(path, csv, oracle_output):
    path.write_text(json.dumps({"pipeline": [
        {"type": "readers.text", "filename": str(csv)},
        {"type": "writers.las", "filename": str(oracle_output),
         "minor_version": 4, "dataformat_id": 7},
    ]}), encoding="utf-8")
    return path


def comparator_unique_source(root, oracle):
    points = (
        (0.0, 0.0, 5.0, 7),
        (1.0, 1.0, 0.0, 7),
        (2.0, 2.0, 8.75, 7),
        (3.0, 3.0, 2.5, 7),
        (4.0, 4.0, 7.5, 7),
        (5.0, 5.0, 1.25, 7),
        (6.0, 6.0, 6.25, 7),
        (7.0, 7.0, 3.75, 7),
    )
    z_values = [point[2] for point in points]
    assert len(set(z_values)) == len(z_values), points
    assert z_values != sorted(z_values), points

    source_csv = root / "strict-unique-z.csv"
    write_text_source(source_csv, points, source_csv)
    source = root / "strict-unique-z.las"
    source_pipeline = write_source_pipeline(
        root / "strict-unique-z.json", source_csv, source)
    oracle_source = run([str(oracle), "pipeline", str(source_pipeline)])
    assert oracle_source.returncode == 0, oracle_source.stderr
    assert las_layout(source)[1:] == (7, 36, len(points)), las_layout(source)
    return source


def duplicate_source(root, oracle):
    points = (
        (0.0, 0.0, 0.0, 7),
        (1.0, 1.0, 1.25, 7),
        (2.0, 2.0, 1.25, 7),
        (3.0, 3.0, 2.5, 7),
        (4.0, 4.0, 3.75, 7),
        (5.0, 5.0, 5.0, 7),
    )
    source_csv = root / "duplicate-z.csv"
    write_text_source(source_csv, points, source_csv)
    source = root / "duplicate-z-source.las"
    source_pipeline = write_source_pipeline(
        root / "duplicate-z.json", source_csv, source)
    oracle_source = run([str(oracle), "pipeline", str(source_pipeline)])
    assert oracle_source.returncode == 0, oracle_source.stderr
    assert las_layout(source)[1:] == (7, 36, len(points)), las_layout(source)
    return source


def write_skewness_pipeline(path, source, destination):
    path.write_text(json.dumps({"pipeline": [
        {"type": "readers.las", "filename": str(source)},
        {"type": "filters.skewnessbalancing"},
        {"type": "writers.las", "filename": str(destination),
         "extra_dims": "all"},
    ]}), encoding="utf-8")
    return path


def write_skewness_pipeline_with_options(path, source, destination, options):
    skewness = {"type": "filters.skewnessbalancing", **options}
    path.write_text(json.dumps({"pipeline": [
        {"type": "readers.las", "filename": str(source)},
        skewness,
        {"type": "writers.las", "filename": str(destination),
         "extra_dims": "all"},
    ]}), encoding="utf-8")
    return path


def exact_case(root, pdg, oracle, source):
    candidate_output = root / "candidate.las"
    oracle_output = root / "oracle.las"
    candidate_stats = root / "candidate-stats.json"
    candidate_pipeline = write_skewness_pipeline(
        root / "candidate.json", source, candidate_output)
    oracle_pipeline = write_skewness_pipeline(
        root / "oracle.json", source, oracle_output)
    candidate = run([str(pdg), "resident", str(candidate_pipeline), "--stats",
                     str(candidate_stats)], exact_environment())
    reference = run([str(oracle), "pipeline", str(oracle_pipeline)])
    assert candidate.returncode == reference.returncode == 0, (
        candidate.returncode, candidate.stderr,
        reference.returncode, reference.stderr)
    assert candidate.stdout == reference.stdout, (
        candidate.stdout, reference.stdout)
    assert candidate.stderr == reference.stderr, (
        candidate.stderr, reference.stderr)
    assert candidate_output.read_bytes() == oracle_output.read_bytes()

    _, point_format, point_stride, point_count = las_layout(candidate_output)
    assert (point_format, point_stride, point_count) == (7, 36, 8), (
        point_format, point_stride, point_count)

    report = json.loads(candidate_stats.read_text(encoding="utf-8"))
    execution = report["execution"]
    assert execution["executor"] == (
        "planner_resident_global_order_direct_las"), execution
    assert execution["direct_las_output"] is True, execution
    assert execution["direct_las_resident_source"] is True, execution
    assert execution["direct_permuted_classification_output"] is True, execution
    assert execution["direct_las_record_summary"] is False, execution
    assert execution["direct_las_host_xyz_mirror"] is False, execution
    assert execution["terminal_spill_elided"] is True, execution
    assert execution["selected_regions"] == [0], execution
    assert execution["selected_stage_ids"] == [1], execution
    assert execution["index_builds"] == {
        "predicted": 0, "observed": 0, "matches_prediction": True,
    }, execution["index_builds"]
    expected = point_count * 8
    host_to_device = [event["bytes"] for event in execution["events"]
                      if event["kind"] == "host_to_device"]
    device_to_host = [event["bytes"] for event in execution["events"]
                      if event["kind"] == "device_to_host"]
    assert host_to_device == [expected], (
        expected, host_to_device)
    assert device_to_host == [expected], (
        expected, device_to_host)


def failing_case(root, name, pdg, oracle, source, environment, options=None):
    output = root / f"{name}.las"
    pipeline = (
        write_skewness_pipeline(root / f"{name}.json", source, output)
        if options is None else
        write_skewness_pipeline_with_options(
            root / f"{name}.json", source, output, options))
    result = run([str(pdg), "resident", str(pipeline)], environment)
    assert result.returncode != 0, (name, result)
    assert not output.exists(), (name, output)
    assert_no_direct_output_temp(output)
    return result


def fallback_case(root, name, pdg, oracle, source, environment):
    candidate_output = root / f"{name}-candidate.las"
    oracle_output = root / f"{name}-oracle.las"
    stats = root / f"{name}-stats.json"
    candidate_pipeline = write_skewness_pipeline(
        root / f"{name}-candidate.json", source, candidate_output)
    oracle_pipeline = write_skewness_pipeline(
        root / f"{name}-oracle.json", source, oracle_output)
    candidate = run([str(pdg), "resident", str(candidate_pipeline),
                     "--stats", str(stats)], environment)
    reference = run([str(oracle), "pipeline", str(oracle_pipeline)])
    assert candidate.returncode == reference.returncode == 0, (
        name, candidate.returncode, candidate.stderr,
        reference.returncode, reference.stderr)
    assert candidate.stdout == reference.stdout, name
    assert candidate.stderr == reference.stderr, name
    assert candidate_output.read_bytes() == oracle_output.read_bytes(), name
    execution = json.loads(stats.read_text(encoding="utf-8")).get("execution")
    assert (execution is None or
            (execution.get("direct_las_output") is False and
             execution.get(
                 "direct_permuted_classification_output") is not True)), (
                    name, execution)
    assert_no_direct_output_temp(candidate_output)


def existing_output_case(root, name, pdg, source, output):
    before = output.read_bytes() if output.is_file() else None
    pipeline = write_skewness_pipeline(
        root / f"{name}.json", source, output)
    result = run([str(pdg), "resident", str(pipeline)], exact_environment())
    assert result.returncode != 0, (name, result)
    if before is not None:
        assert output.read_bytes() == before, name
    assert_no_direct_output_temp(output)
    return result


def main():
    if len(sys.argv) != 4:
        raise SystemExit(
            "usage: resident_skewness_direct_gpu_test.py PDG PDAL INPUT")
    pdg = pathlib.Path(sys.argv[1]).resolve()
    oracle = pathlib.Path(sys.argv[2]).resolve()
    source = pathlib.Path(sys.argv[3]).resolve()
    if not source.is_file():
        raise AssertionError("INPUT must be a readable LAS-like source")

    gpu = run(["nvidia-smi", "--query-gpu=memory.free",
               "--format=csv,noheader,nounits"])
    if gpu.returncode != 0 or not gpu.stdout.strip():
        print("skewness direct gate skipped without visible CUDA device",
              file=sys.stderr)
        return SKIP

    with tempfile.TemporaryDirectory(
            prefix="pdg-resident-skewness-direct-") as temporary:
        root = pathlib.Path(temporary)
        exact_source = comparator_unique_source(root, oracle)
        duplicate_z_source = duplicate_source(root, oracle)

        exact_case(root, str(pdg), str(oracle), exact_source)

        disabled = exact_environment()
        disabled["PDG_DISABLE_DIRECT_LAS_RESIDENT_SOURCE"] = "1"
        disabled_result = failing_case(
            root, "disabled", pdg, oracle, exact_source, disabled)
        assert "not used" in disabled_result.stderr, disabled_result.stderr

        proof_environment = exact_environment()
        proof_environment["PDG_TEST_DIRECT_SKEWNESS_PROOF_FAILURE"] = "1"
        proof_failure = failing_case(
            root, "proof-failure", pdg, oracle, exact_source,
            proof_environment)
        assert "direct skewness resident execution proof failed" in (
            proof_failure.stderr), proof_failure.stderr

        duplicate_result = failing_case(
            root, "duplicate-z", pdg, oracle, duplicate_z_source,
            exact_environment())
        assert "required exact CUDA hybrid skewnessbalancing path was not used" in (
            duplicate_result.stderr), duplicate_result.stderr

        unsupported_result = failing_case(
            root, "unsupported-option", pdg, oracle, exact_source,
            exact_environment(), options={"ground_class": 3})
        assert ("required direct skewness composition envelope" in
                unsupported_result.stderr or
                "required direct skewness composition plan" in
                unsupported_result.stderr or
                "required direct skewness composition path" in
                unsupported_result.stderr), unsupported_result.stderr

        _, unsupported_format, unsupported_stride, _ = las_layout(source)
        assert (unsupported_format, unsupported_stride) != (7, 36), (
            unsupported_format, unsupported_stride)
        failing_case(root, "unsupported-layout", pdg, oracle, source,
                     exact_environment())

        nonfinite_source = root / "nonfinite-z-scale.las"
        nonfinite_bytes = bytearray(exact_source.read_bytes())
        struct.pack_into("<d", nonfinite_bytes, 147, float("nan"))
        nonfinite_source.write_bytes(nonfinite_bytes)
        failing_case(root, "nonfinite-z", pdg, oracle, nonfinite_source,
                     exact_environment())

        source_before = exact_source.read_bytes()
        alias_pipeline = write_skewness_pipeline(
            root / "source-output-alias.json", exact_source, exact_source)
        alias = run([str(pdg), "resident", str(alias_pipeline)],
                    exact_environment())
        assert alias.returncode != 0, alias
        assert exact_source.read_bytes() == source_before
        assert_no_direct_output_temp(exact_source)

        existing_output = root / "existing-output.las"
        existing_output.write_bytes(b"sentinel-existing-output")
        existing_output_case(root, "existing-output", pdg, exact_source,
                             existing_output)

        symlink_target = root / "symlink-target.las"
        symlink_target.write_bytes(b"sentinel-symlink-target")
        symlink_output = root / "symlink-output.las"
        symlink_output.symlink_to(symlink_target)
        existing_output_case(root, "symlink-output", pdg, exact_source,
                             symlink_output)
        assert symlink_output.is_symlink()
        assert symlink_target.read_bytes() == b"sentinel-symlink-target"

        generic_direct = os.environ.copy()
        generic_direct["PDG_EXPERIMENTAL_DIRECT_RESIDENT_LAS_OUTPUT"] = "1"
        fallback_case(root, "generic-direct", pdg, oracle, exact_source,
                      generic_direct)

        fallback = os.environ.copy()
        fallback["PDG_EXPERIMENTAL_DIRECT_SKEWNESS_COMPOSITION"] = "1"
        fallback["PDG_TEST_DIRECT_SKEWNESS_PREFLIGHT_FAILURE"] = "1"
        fallback_case(root, "preflight-fallback", pdg, oracle, exact_source,
                      fallback)

        rejected_preflight = exact_environment()
        rejected_preflight[
            "PDG_TEST_DIRECT_SKEWNESS_PREFLIGHT_FAILURE"] = "1"
        preflight_result = failing_case(
            root, "preflight-rejected", pdg, oracle, exact_source,
            rejected_preflight)
        assert "not used" in preflight_result.stderr, preflight_result.stderr
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
