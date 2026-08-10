#!/usr/bin/env python3
"""Contracts for exact single- and multi-artifact benchmark outputs."""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import tempfile
import unittest
from pathlib import Path


def parse_args() -> tuple[argparse.Namespace, list[str]]:
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--runner", required=True, type=Path)
    return parser.parse_known_args()


ARGS, UNITTEST_ARGS = parse_args()
SPEC = importlib.util.spec_from_file_location("benchmark_translate", ARGS.runner)
if SPEC is None or SPEC.loader is None:
    raise RuntimeError(f"unable to import benchmark runner: {ARGS.runner}")
RUNNER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(RUNNER)


class BenchmarkOutputTest(unittest.TestCase):
    def test_single_output_preserves_legacy_file_hash(self) -> None:
        with tempfile.TemporaryDirectory(prefix="pdg-benchmark-unit-") as root:
            base = Path(root) / "0001-oracle.las"
            target, numbered = RUNNER.output_target(base, "output.las")
            self.assertEqual(target, base)
            self.assertFalse(numbered)
            target.write_bytes(b"abc")

            artifacts = RUNNER.collect_output_artifacts(target, numbered)
            self.assertEqual(artifacts, [{
                "name": "<output>.las",
                "bytes": 3,
                "sha256": hashlib.sha256(b"abc").hexdigest(),
            }])

    def test_numbered_outputs_form_a_stable_exact_manifest(self) -> None:
        with tempfile.TemporaryDirectory(prefix="pdg-benchmark-unit-") as root:
            base = Path(root) / "0002-candidate.las"
            target, numbered = RUNNER.output_target(base, "output#.las")
            self.assertEqual(target.name, "0002-candidate-#.las")
            self.assertTrue(numbered)
            Path(str(target).replace("#", "2")).write_bytes(b"second")
            Path(str(target).replace("#", "10")).write_bytes(b"tenth")
            (Path(root) / "unrelated.las").write_bytes(b"ignored")

            artifacts = RUNNER.collect_output_artifacts(target, numbered)
            self.assertEqual([item["name"] for item in artifacts],
                             ["10.las", "2.las"])
            self.assertEqual(sum(item["bytes"] for item in artifacts), 11)

            first = {
                "returncode": 0,
                "stdout_sha256": "stdout",
                "stderr_sha256": "stderr",
                "stdout_bytes": 0,
                "stderr_bytes": 0,
                "outputs": artifacts,
            }
            second = dict(first)
            second["outputs"] = [dict(item) for item in artifacts]
            self.assertEqual(RUNNER.exact_signature(first),
                             RUNNER.exact_signature(second))
            second["outputs"][1]["sha256"] = "different"
            self.assertNotEqual(RUNNER.exact_signature(first),
                                RUNNER.exact_signature(second))

    def test_missing_numbered_output_is_an_error(self) -> None:
        with tempfile.TemporaryDirectory(prefix="pdg-benchmark-unit-") as root:
            base = Path(root) / "0003-oracle.las"
            target, numbered = RUNNER.output_target(base, "output#.las")
            with self.assertRaisesRegex(RUNNER.BenchmarkError,
                                        "produced no output artifacts"):
                RUNNER.collect_output_artifacts(target, numbered)

    def test_direct_las_summary_proofs_are_observed_not_inferred(self) -> None:
        with tempfile.TemporaryDirectory(prefix="pdg-benchmark-unit-") as root:
            stats = Path(root) / "stats.json"
            payload = {
                "placement": {"choice": "device"},
                "execution": {
                    "direct_las_resident_source": True,
                    "direct_las_record_summary": True,
                    "direct_las_host_xyz_mirror": False,
                },
            }
            stats.write_text(json.dumps(payload), encoding="utf-8")
            observed = RUNNER.validate_resident_stats(
                stats, None, True, True, True)
            self.assertTrue(observed["direct_las_record_summary"])
            self.assertFalse(observed["direct_las_host_xyz_mirror"])

            payload["execution"]["direct_las_host_xyz_mirror"] = True
            stats.write_text(json.dumps(payload), encoding="utf-8")
            with self.assertRaisesRegex(RUNNER.BenchmarkError,
                                        "host XYZ mirror was observed"):
                RUNNER.validate_resident_stats(
                    stats, None, True, True, True)


if __name__ == "__main__":
    unittest.main(argv=[__file__, *UNITTEST_ARGS])
