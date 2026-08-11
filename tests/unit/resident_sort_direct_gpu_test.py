#!/usr/bin/env python3
"""Exact process gate for the direct-LAS Z-sort composition endpoint."""

import json
import os
import pathlib
import struct
import sys
import tempfile

import resident_skewness_direct_gpu_test as common


SKIP = 77


def exact_environment():
    environment = os.environ.copy()
    environment["PDG_REQUIRE_DIRECT_SORT_COMPOSITION"] = "1"
    return environment


def write_pipeline(path, source, destination, **options):
    sort = {
        "type": "filters.sort",
        "dimension": "Z",
        "order": "ASC",
        "algorithm": "NORMAL",
    }
    sort.update(options)
    path.write_text(json.dumps({"pipeline": [
        {"type": "readers.las", "filename": str(source)},
        sort,
        {"type": "writers.las", "filename": str(destination),
         "extra_dims": "all"},
    ]}), encoding="utf-8")
    return path


def failing_case(root, name, pdg, source, environment, **options):
    output = root / f"{name}.las"
    pipeline = write_pipeline(root / f"{name}.json", source, output,
                              **options)
    result = common.run([str(pdg), "resident", str(pipeline)], environment)
    assert result.returncode != 0, (name, result)
    assert not output.exists(), (name, output)
    common.assert_no_direct_output_temp(output)
    return result


def exact_case(root, pdg, oracle, source, name="required", environment=None):
    candidate_output = root / f"{name}-candidate.las"
    oracle_output = root / f"{name}-oracle.las"
    stats = root / f"{name}-candidate-stats.json"
    candidate_pipeline = write_pipeline(
        root / f"{name}-candidate.json", source, candidate_output)
    oracle_pipeline = write_pipeline(root / f"{name}-oracle.json", source,
                                     oracle_output)
    candidate = common.run(
        [str(pdg), "resident", str(candidate_pipeline), "--stats", str(stats)],
        environment or exact_environment())
    reference = common.run([str(oracle), "pipeline", str(oracle_pipeline)])
    assert candidate.returncode == reference.returncode == 0, (
        candidate.returncode, candidate.stderr,
        reference.returncode, reference.stderr)
    assert candidate.stdout == reference.stdout
    assert candidate.stderr == reference.stderr
    assert candidate_output.read_bytes() == oracle_output.read_bytes()

    _, point_format, stride, point_count = common.las_layout(candidate_output)
    assert (point_format, stride, point_count) == (7, 36, 8)
    execution = json.loads(stats.read_text(encoding="utf-8"))["execution"]
    assert execution["executor"] == (
        "planner_resident_global_order_direct_las"), execution
    assert execution["direct_las_output"] is True, execution
    assert execution["direct_las_resident_source"] is True, execution
    assert execution["direct_permuted_output"] is True, execution
    assert execution["direct_permuted_sort_output"] is True, execution
    assert execution["direct_permuted_classification_output"] is False, (
        execution)
    assert execution["direct_las_record_summary"] is False, execution
    assert execution["direct_las_host_xyz_mirror"] is False, execution
    assert execution["terminal_spill_elided"] is True, execution
    assert execution["schedule"]["pipeline_class"] == (
        "whole_view_global_order"), execution
    assert execution["selected_regions"] == [0], execution
    assert execution["selected_stage_ids"] == [1], execution
    assert execution["index_builds"] == {
        "predicted": 0, "observed": 0, "matches_prediction": True,
    }, execution["index_builds"]
    expected = point_count * 8
    assert [event["bytes"] for event in execution["events"]
            if event["kind"] == "host_to_device"] == [expected], execution
    assert [event["bytes"] for event in execution["events"]
            if event["kind"] == "device_to_host"] == [expected], execution


def empty_source(root, oracle):
    csv = root / "empty.csv"
    csv.write_text("X,Y,Z,Classification\n", encoding="utf-8")
    source = root / "empty.las"
    pipeline = common.write_source_pipeline(
        root / "empty-source.json", csv, source)
    result = common.run([str(oracle), "pipeline", str(pipeline)])
    assert result.returncode == 0, result.stderr
    assert common.las_layout(source)[1:] == (7, 36, 0)
    return source


def fallback_case(root, name, pdg, oracle, source, environment):
    candidate_output = root / f"{name}-candidate.las"
    oracle_output = root / f"{name}-oracle.las"
    stats = root / f"{name}-stats.json"
    candidate_pipeline = write_pipeline(
        root / f"{name}-candidate.json", source, candidate_output)
    oracle_pipeline = write_pipeline(
        root / f"{name}-oracle.json", source, oracle_output)
    candidate = common.run(
        [str(pdg), "resident", str(candidate_pipeline), "--stats", str(stats)],
        environment)
    reference = common.run([str(oracle), "pipeline", str(oracle_pipeline)])
    assert candidate.returncode == reference.returncode == 0, (
        name, candidate.stderr, reference.stderr)
    assert candidate.stdout == reference.stdout, name
    assert candidate.stderr == reference.stderr, name
    assert candidate_output.read_bytes() == oracle_output.read_bytes(), name
    execution = json.loads(stats.read_text(encoding="utf-8")).get("execution")
    assert execution is None or execution.get(
        "direct_permuted_sort_output") is not True, (name, execution)
    common.assert_no_direct_output_temp(candidate_output)


def main():
    if len(sys.argv) != 4:
        raise SystemExit(
            "usage: resident_sort_direct_gpu_test.py PDG PDAL INPUT")
    pdg = pathlib.Path(sys.argv[1]).resolve()
    oracle = pathlib.Path(sys.argv[2]).resolve()
    unsupported_source = pathlib.Path(sys.argv[3]).resolve()
    if not unsupported_source.is_file():
        raise AssertionError("INPUT must be a readable LAS-like source")

    gpu = common.run(["nvidia-smi", "--query-gpu=memory.free",
                      "--format=csv,noheader,nounits"])
    if gpu.returncode != 0 or not gpu.stdout.strip():
        print("sort direct gate skipped without visible CUDA device",
              file=sys.stderr)
        return SKIP

    with tempfile.TemporaryDirectory(
            prefix="pdg-resident-sort-direct-") as temporary:
        root = pathlib.Path(temporary)
        source = common.comparator_unique_source(root, oracle)
        duplicate = common.duplicate_source(root, oracle)
        empty = empty_source(root, oracle)
        exact_case(root, pdg, oracle, source)
        optional = os.environ.copy()
        optional["PDG_EXPERIMENTAL_DIRECT_SORT_COMPOSITION"] = "1"
        exact_case(root, pdg, oracle, source, "optional", optional)

        fallback_case(root, "empty-host-fallback", pdg, oracle, empty,
                      os.environ.copy())
        empty_required = failing_case(
            root, "empty-required", pdg, empty, exact_environment())
        assert "required direct LAS resident source path was not used" in (
            empty_required.stderr), empty_required.stderr

        disabled = exact_environment()
        disabled["PDG_DISABLE_DIRECT_LAS_RESIDENT_SOURCE"] = "1"
        assert "not used" in failing_case(
            root, "disabled", pdg, source, disabled).stderr

        proof = exact_environment()
        proof["PDG_TEST_DIRECT_SORT_PROOF_FAILURE"] = "1"
        proof_result = failing_case(root, "proof", pdg, source, proof)
        assert "direct sort resident execution proof failed" in (
            proof_result.stderr), proof_result.stderr

        budget = exact_environment()
        budget["PDG_TEST_RESIDENT_VRAM_BUDGET_BYTES"] = "1"
        budget_result = failing_case(root, "budget", pdg, source, budget)
        assert "not used" in budget_result.stderr, budget_result.stderr

        duplicate_result = failing_case(
            root, "duplicate-z", pdg, duplicate, exact_environment())
        assert "required exact CUDA hybrid ordering path was not used" in (
            duplicate_result.stderr), duplicate_result.stderr

        for name, options in (
                ("descending", {"order": "DESC"}),
                ("stable", {"algorithm": "STABLE"}),
                ("x-key", {"dimension": "X"})):
            result = failing_case(root, name, pdg, source,
                                  exact_environment(), **options)
            assert "required direct sort composition" in result.stderr, (
                name, result.stderr)

        default_output = root / "default-rejected.las"
        default_pipeline = write_pipeline(
            root / "default-rejected.json", source, default_output,
            order="DESC")
        default_result = common.run(
            [str(pdg), "pipeline", str(default_pipeline)],
            exact_environment())
        assert default_result.returncode == 124, default_result
        assert "required direct sort composition path was not used" in (
            default_result.stderr), default_result.stderr
        assert not default_output.exists()
        common.assert_no_direct_output_temp(default_output)

        _, fmt, stride, _ = common.las_layout(unsupported_source)
        assert (fmt, stride) != (7, 36), (fmt, stride)
        failing_case(root, "unsupported-layout", pdg, unsupported_source,
                     exact_environment())

        nonfinite = root / "nonfinite-z-scale.las"
        nonfinite_bytes = bytearray(source.read_bytes())
        struct.pack_into("<d", nonfinite_bytes, 147, float("nan"))
        nonfinite.write_bytes(nonfinite_bytes)
        failing_case(root, "nonfinite-z", pdg, nonfinite,
                     exact_environment())

        signed_zero = root / "signed-zero-z-scale.las"
        signed_zero_bytes = bytearray(source.read_bytes())
        struct.pack_into("<d", signed_zero_bytes, 147, -0.0)
        signed_zero.write_bytes(signed_zero_bytes)
        failing_case(root, "signed-zero-z", pdg, signed_zero,
                     exact_environment())

        before = source.read_bytes()
        alias = write_pipeline(root / "alias.json", source, source)
        alias_result = common.run([str(pdg), "resident", str(alias)],
                                  exact_environment())
        assert alias_result.returncode != 0, alias_result
        assert source.read_bytes() == before
        common.assert_no_direct_output_temp(source)

        existing = root / "existing.las"
        existing.write_bytes(b"sentinel")
        existing_result = common.run(
            [str(pdg), "resident", str(write_pipeline(
                root / "existing.json", source, existing))],
            exact_environment())
        assert existing_result.returncode != 0, existing_result
        assert existing.read_bytes() == b"sentinel"
        common.assert_no_direct_output_temp(existing)

        dangling_target = root / "dangling-target.las"
        symlink_output = root / "symlink-output.las"
        symlink_output.symlink_to(dangling_target)
        symlink_result = common.run(
            [str(pdg), "resident", str(write_pipeline(
                root / "symlink-output.json", source, symlink_output))],
            exact_environment())
        assert symlink_result.returncode != 0, symlink_result
        assert symlink_output.is_symlink()
        assert not dangling_target.exists()
        common.assert_no_direct_output_temp(symlink_output)

        generic = os.environ.copy()
        generic["PDG_EXPERIMENTAL_DIRECT_RESIDENT_LAS_OUTPUT"] = "1"
        fallback_case(root, "generic", pdg, oracle, source, generic)

        optional_preflight = os.environ.copy()
        optional_preflight[
            "PDG_EXPERIMENTAL_DIRECT_SORT_COMPOSITION"] = "1"
        optional_preflight["PDG_TEST_DIRECT_SORT_PREFLIGHT_FAILURE"] = "1"
        fallback_case(root, "preflight-fallback", pdg, oracle, source,
                      optional_preflight)

        required_preflight = exact_environment()
        required_preflight["PDG_TEST_DIRECT_SORT_PREFLIGHT_FAILURE"] = "1"
        assert "not used" in failing_case(
            root, "preflight-required", pdg, source,
            required_preflight).stderr
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
