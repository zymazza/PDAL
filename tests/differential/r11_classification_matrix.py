#!/usr/bin/env python3
"""Bounded complete-process matrix for the r11 classification contract."""

from __future__ import annotations

import argparse
import json
import os
import struct
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Case:
    name: str
    mean_k: object = 8
    multiplier: object = 2.0
    k: object = 7
    domain: object = "Classification[1:1]"
    expected_returncode: int = 0
    repeat: bool = False
    precache_then_mutate_xyz: bool = False


CASES = (
    Case("headline"),
    Case("legal-domain-drift", domain="Classification[2:2]"),
    Case("legal-outlier-neighbor-count-drift", mean_k=12, k=9),
    Case("invalid-neighbor-count", k=0, expected_returncode=1),
    Case("invalid-domain-dimension", domain="Missing[1:1]",
         expected_returncode=1),
    Case("invalid-outlier-multiplier", multiplier="invalid",
         expected_returncode=1),
    Case("cached-index-coordinate-mutation", mean_k=2, multiplier=0.0,
         precache_then_mutate_xyz=True),
    Case("determinism", repeat=True),
)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--oracle", required=True, type=Path)
    parser.add_argument("--candidate", required=True, type=Path)
    parser.add_argument("--differential", required=True, type=Path)
    parser.add_argument("--work-dir", required=True, type=Path)
    parser.add_argument("--frozen-time-library", required=True, type=Path)
    parser.add_argument("--freeze-epoch", type=int, default=1_704_067_200)
    return parser.parse_args()


def oracle_environment(args: argparse.Namespace) -> dict[str, str]:
    environment = dict(os.environ)
    environment.update({
        "LC_ALL": "C",
        "TZ": "UTC",
        "PDAL_TEST_FROZEN_EPOCH": str(args.freeze_epoch),
    })
    preloads: list[str] = []
    if asan_runtime := environment.get("PDG_DIFFERENTIAL_ASAN_PRELOAD"):
        preloads.append(asan_runtime)
    preloads.append(str(args.frozen_time_library.resolve()))
    if inherited := environment.get("LD_PRELOAD"):
        preloads.append(inherited)
    environment["LD_PRELOAD"] = ":".join(preloads)
    return environment


def build_fixture(root: Path, args: argparse.Namespace) -> Path:
    source = root / "r11-input.csv"
    lines = [
        "X,Y,Z,Intensity,Classification,ReturnNumber,NumberOfReturns"
    ]
    for y in range(12):
        for x in range(12):
            point = y * 12 + x
            base = 100.0 + 0.02 * x + 0.01 * y
            elevation = base + (4.0 if point % 17 == 0 else 0.0)
            classification = 2 if point % 11 == 0 else 1
            lines.append(
                f"{x},{y},{elevation:.2f},{point},{classification},1,1")
    source.write_text("\n".join(lines) + "\n", encoding="utf-8")

    target = root / "r11-input.laz"
    pipeline = root / "r11-fixture.json"
    pipeline.write_text(json.dumps({"pipeline": [
        {"type": "readers.text", "filename": source.name},
        {"type": "writers.las", "filename": str(target),
         "minor_version": 4, "dataformat_id": 6,
         "scale_x": 0.01, "scale_y": 0.01, "scale_z": 0.01,
         "compression": True},
    ]}, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    completed = subprocess.run(
        [str(args.oracle.resolve()), "pipeline", str(pipeline.resolve())],
        cwd=root, env=oracle_environment(args), capture_output=True,
        check=False,
    )
    if completed.returncode or not target.is_file():
        print(
            "unable to build r11 fixture: " +
            completed.stderr.decode("utf-8", errors="replace")[:1024],
            file=sys.stderr,
        )
        raise RuntimeError("fixture generation failed")
    return target


def las_point_count(path: Path) -> int | None:
    try:
        header = path.read_bytes()[:375]
    except OSError:
        return None
    if len(header) < 227 or header[:4] != b"LASF" or header[24] != 1:
        return None
    if header[25] >= 4:
        if len(header) < 255:
            return None
        return struct.unpack_from("<Q", header, 247)[0]
    return struct.unpack_from("<I", header, 107)[0]


def run_case(
    args: argparse.Namespace,
    root: Path,
    case: Case,
    fixture: Path,
    suffix: str,
) -> Path | None:
    name = f"r11-classification-{case.name}{suffix}"
    pipeline = root / f"{name}.json"
    stages: list[dict[str, object]] = [
        {"type": "readers.las", "filename": "input.laz"},
    ]
    if case.precache_then_mutate_xyz:
        # Normal publishes a valid PointView KD3 product. Assign is an
        # upstream coordinate mutator that doesn't invalidate that product.
        # Statistical outlier must still reproduce its historical fresh-tree
        # behavior before publishing a reusable tree for the classifier.
        stages.extend([
            {"type": "filters.normal", "knn": 8},
            {"type": "filters.assign", "value": "X = 0"},
            {"type": "filters.outlier", "method": "statistical",
             "mean_k": case.mean_k, "multiplier": case.multiplier},
            {"type": "writers.las", "filename": "output.laz",
             "compression": "true"},
        ])
    else:
        stages.extend([
            {"type": "filters.smrf"},
            {"type": "filters.outlier", "method": "statistical",
             "mean_k": case.mean_k, "multiplier": case.multiplier},
            {"type": "filters.neighborclassifier", "k": case.k,
             "domain": case.domain},
            {"type": "writers.las", "filename": "output.laz",
             "compression": "true"},
        ])
    pipeline.write_text(json.dumps({"pipeline": stages}, indent=2,
                                   sort_keys=True) + "\n", encoding="utf-8")

    completed = subprocess.run([
        sys.executable,
        str(args.differential.resolve()),
        "--oracle", str(args.oracle.resolve()),
        "--candidate", str(args.candidate.resolve()),
        "--case", name,
        "--work-dir", str(args.work_dir.resolve()),
        "--frozen-time-library", str(args.frozen_time_library.resolve()),
        "--keep-success",
        "--seed-file", f"input.laz={fixture}",
        "--seed-file", f"pipeline.json={pipeline}",
        "--", "pipeline", "pipeline.json",
    ], check=False)
    if completed.returncode:
        return None

    report_path = args.work_dir / "reports" / f"{name}.json"
    report = json.loads(report_path.read_text(encoding="utf-8"))
    if report["oracle_run"]["returncode"] != case.expected_returncode:
        print(
            f"{name}: expected status {case.expected_returncode}, observed "
            f"{report['oracle_run']['returncode']}",
            file=sys.stderr,
        )
        return None
    output = report["oracle_artifacts"].get("output.laz")
    if case.expected_returncode:
        if output is not None:
            print(f"{name}: refusal unexpectedly published output.laz",
                  file=sys.stderr)
            return None
        return report_path
    if output is None or output["bytes"] <= 0:
        print(f"{name}: positive case did not publish output.laz",
              file=sys.stderr)
        return None
    case_root = Path(report["case_root"])
    if las_point_count(case_root / "oracle" / "output.laz") != 144:
        print(f"{name}: oracle output point count differs", file=sys.stderr)
        return None
    if las_point_count(case_root / "candidate" / "output.laz") != 144:
        print(f"{name}: candidate output point count differs", file=sys.stderr)
        return None
    return report_path


def main() -> int:
    args = parse_args()
    for path in (args.oracle, args.candidate, args.differential,
                 args.frozen_time_library):
        if not path.is_file():
            print(f"required file missing: {path}", file=sys.stderr)
            return 2
    args.work_dir.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(
            prefix="pdg-r11-classification-matrix-",
            dir=args.work_dir) as temporary:
        root = Path(temporary)
        try:
            fixture = build_fixture(root, args)
        except RuntimeError:
            return 1
        for case in CASES:
            if case.repeat:
                first = run_case(args, root, case, fixture, "-run-1")
                second = run_case(args, root, case, fixture, "-run-2")
                if first is None or second is None:
                    return 1
                left = json.loads(first.read_text(encoding="utf-8"))
                right = json.loads(second.read_text(encoding="utf-8"))
                if (left["candidate_artifacts"] !=
                        right["candidate_artifacts"]):
                    print("r11 classification candidate is not deterministic",
                          file=sys.stderr)
                    return 1
            elif run_case(args, root, case, fixture, "") is None:
                return 1

    print(f"exact r11 classification matrix: {len(CASES)} cases")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
