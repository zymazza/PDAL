#!/usr/bin/env python3
"""Complete-process baseline for the D0208 reference pipelines.

The reference pipelines in `bench/pipelines/reference/` are end-to-end
workflows rather than single stages, so they need input and output extensions
that vary per workflow (`.laz`, `.copc.laz`, `.tif`, `.las`) and bounds that
are substituted from the fixture's real extent. `benchmark_translate.py`
materializes exactly one `input.las`/`output.las` pair and cannot express that,
so this is a sibling harness rather than a flag on that one.

It runs the pinned oracle and the candidate alternately with untimed warmups,
compares every produced artifact byte-for-byte, and writes an append-only
JSON report. Timing is complete-process wall clock: that is the metric D0208
made the release criterion.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import pathlib
import platform
import statistics
import subprocess
import sys
import time


def sha256(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--oracle", required=True, type=pathlib.Path)
    parser.add_argument("--candidate", required=True, type=pathlib.Path)
    parser.add_argument("--pipeline", required=True, type=pathlib.Path,
                        help="a reference pipeline JSON")
    parser.add_argument("--fixture-laz", required=True, type=pathlib.Path)
    parser.add_argument("--fixture-copc", type=pathlib.Path)
    parser.add_argument("--label", required=True)
    parser.add_argument("--work-dir", required=True, type=pathlib.Path)
    parser.add_argument("--report", required=True, type=pathlib.Path)
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--warmups", type=int, default=1)
    parser.add_argument("--frozen-time-library", type=pathlib.Path)
    parser.add_argument("--freeze-epoch", type=int, default=1704067200)
    parser.add_argument("--repo-root", type=pathlib.Path,
                        default=pathlib.Path("."))
    return parser.parse_args()


def fixture_extent(oracle: pathlib.Path, fixture: pathlib.Path) -> dict:
    result = subprocess.run([str(oracle), "info", "--summary", str(fixture)],
                            capture_output=True, text=True, check=True)
    summary = json.loads(result.stdout)["summary"]
    bounds = summary["bounds"]
    return {"minx": bounds["minx"], "maxx": bounds["maxx"],
            "miny": bounds["miny"], "maxy": bounds["maxy"],
            "points": summary["num_points"]}


def materialize(pipeline: pathlib.Path, destination: pathlib.Path,
                laz: pathlib.Path, copc: pathlib.Path | None,
                extent: dict, out_stem: pathlib.Path) -> list[pathlib.Path]:
    """Substitute fixtures, outputs, and bounds; return expected artifacts.

    The crop and query bounds select the middle half of each axis so the
    workflow does real selection work instead of trivially keeping or
    discarding every point.
    """
    document = json.loads(pipeline.read_text(encoding="utf-8"))
    width = extent["maxx"] - extent["minx"]
    height = extent["maxy"] - extent["miny"]
    replacements = {
        "REPLACE_MINX": repr(extent["minx"] + width * 0.25),
        "REPLACE_MAXX": repr(extent["minx"] + width * 0.75),
        "REPLACE_MINY": repr(extent["miny"] + height * 0.25),
        "REPLACE_MAXY": repr(extent["miny"] + height * 0.75),
    }
    artifacts: list[pathlib.Path] = []
    for stage in document["pipeline"]:
        for key, value in list(stage.items()):
            if not isinstance(value, str):
                continue
            for token, substitute in replacements.items():
                value = value.replace(token, substitute)
            if value.endswith("input.copc.laz"):
                if copc is None:
                    raise SystemExit("pipeline needs --fixture-copc")
                value = str(copc)
            elif value.startswith("input."):
                # Any input.<ext> resolves to the supplied point fixture, so a
                # workflow can be probed against an uncompressed variant
                # without the placeholder silently surviving into the run.
                value = str(laz)
            elif value.startswith("output."):
                suffix = value[len("output"):]
                produced = out_stem.with_name(out_stem.name + suffix)
                artifacts.append(produced)
                value = str(produced)
            stage[key] = value
    destination.write_text(json.dumps(document, indent=2, sort_keys=True) + "\n",
                           encoding="utf-8")
    return artifacts


def run_once(executable: pathlib.Path, pipeline: pathlib.Path,
             artifacts: list[pathlib.Path], environment: dict) -> dict:
    for artifact in artifacts:
        artifact.unlink(missing_ok=True)
    started = time.perf_counter()
    completed = subprocess.run([str(executable), "pipeline", str(pipeline)],
                               capture_output=True, env=environment)
    seconds = time.perf_counter() - started
    return {
        "seconds": seconds,
        "returncode": completed.returncode,
        "stdout_sha256": hashlib.sha256(completed.stdout).hexdigest(),
        "stderr_sha256": hashlib.sha256(completed.stderr).hexdigest(),
        "stderr_head": completed.stderr.decode("utf-8", "replace")[:400],
        "artifacts": [
            {"name": artifact.name,
             "bytes": artifact.stat().st_size if artifact.exists() else None,
             "sha256": sha256(artifact) if artifact.exists() else None}
            for artifact in artifacts
        ],
    }


def main() -> int:
    args = parse_args()
    args.work_dir.mkdir(parents=True, exist_ok=True)
    extent = fixture_extent(args.oracle, args.fixture_laz)

    environment = dict(os.environ, LC_ALL="C", TZ="UTC")
    if args.frozen_time_library:
        environment["LD_PRELOAD"] = str(args.frozen_time_library.resolve())
        environment["PDG_FROZEN_EPOCH"] = str(args.freeze_epoch)

    plans = {}
    for role in ("oracle", "candidate"):
        destination = args.work_dir / f"{args.label}-{role}.json"
        stem = args.work_dir / f"{args.label}-{role}-out"
        plans[role] = (destination,
                       materialize(args.pipeline, destination, args.fixture_laz,
                                   args.fixture_copc, extent, stem))

    executables = {"oracle": args.oracle, "candidate": args.candidate}
    runs: list[dict] = []
    for _ in range(args.warmups):
        for role in ("oracle", "candidate"):
            record = run_once(executables[role], *plans[role], environment)
            record.update(label=role, phase="warmup")
            runs.append(record)
    for iteration in range(args.runs):
        order = ("oracle", "candidate") if iteration % 2 == 0 else \
                ("candidate", "oracle")
        for role in order:
            record = run_once(executables[role], *plans[role], environment)
            record.update(label=role, phase="measured", iteration=iteration)
            runs.append(record)

    def measured(role: str) -> list[dict]:
        return [r for r in runs if r["label"] == role and r["phase"] == "measured"]

    failures = [r for r in runs if r["returncode"] != 0]
    summary: dict = {}
    for role in ("oracle", "candidate"):
        seconds = [r["seconds"] for r in measured(role)]
        summary[role] = {
            "seconds": seconds,
            "median_seconds": statistics.median(seconds) if seconds else None,
            "minimum_seconds": min(seconds) if seconds else None,
            "maximum_seconds": max(seconds) if seconds else None,
        }

    oracle_hashes = [tuple(a["sha256"] for a in r["artifacts"])
                     for r in measured("oracle")]
    candidate_hashes = [tuple(a["sha256"] for a in r["artifacts"])
                        for r in measured("candidate")]
    oracle_stdout_hashes = [r["stdout_sha256"] for r in measured("oracle")]
    candidate_stdout_hashes = [r["stdout_sha256"]
                               for r in measured("candidate")]
    oracle_stderr_hashes = [r["stderr_sha256"] for r in measured("oracle")]
    candidate_stderr_hashes = [r["stderr_sha256"]
                               for r in measured("candidate")]
    # A run that produced no artifact is never "exact": without this guard a
    # pipeline that failed outright compares None-to-None and reads as a pass.
    produced = (bool(oracle_hashes) and bool(candidate_hashes)
                and all(h is not None for h in oracle_hashes[0])
                and all(h is not None for h in candidate_hashes[0]))
    artifacts_exact = (produced
                       and len(set(oracle_hashes)) == 1
                       and len(set(candidate_hashes)) == 1
                       and oracle_hashes[0] == candidate_hashes[0])
    stdout_exact = (bool(oracle_stdout_hashes) and bool(candidate_stdout_hashes)
                    and len(set(oracle_stdout_hashes)) == 1
                    and len(set(candidate_stdout_hashes)) == 1
                    and oracle_stdout_hashes[0] == candidate_stdout_hashes[0])
    stderr_exact = (bool(oracle_stderr_hashes) and bool(candidate_stderr_hashes)
                    and len(set(oracle_stderr_hashes)) == 1
                    and len(set(candidate_stderr_hashes)) == 1
                    and oracle_stderr_hashes[0] == candidate_stderr_hashes[0])
    exact = not failures and artifacts_exact and stdout_exact and stderr_exact
    speedup = None
    if summary["oracle"]["median_seconds"] and summary["candidate"]["median_seconds"]:
        speedup = (summary["oracle"]["median_seconds"]
                   / summary["candidate"]["median_seconds"])

    # B0200/B0201: report whether the measured difference is resolvable at all.
    #
    # Five identical invocations at --runs 3 reported r1 anywhere from 0.9248x
    # to 0.9492x -- a 2.4 point range on a pipeline whose whole deficit is ~7
    # points. A bare median hides that, and D0208 makes these numbers the
    # release criterion, so the headline needs its uncertainty beside it.
    #
    # The runs alternate, so each iteration is a matched pair and per-pair
    # ratios cancel machine drift that affects both binaries together.
    #
    # The uncertainty is the standard error of those ratios, NOT their range.
    # B0200 shipped the range and it was wrong in a way worth recording: a
    # range grows with sample size, so collecting more data made a difference
    # look *less* resolvable. Three invocations at --runs 15 stabilised the
    # reported speedup (range 0.0137 against 0.0244 at --runs 3) while their
    # reported "spread" got worse. Standard error shrinks as sqrt(n), which is
    # the behaviour a reader adding runs expects.
    paired = []
    oracle_runs = measured("oracle")
    candidate_runs = measured("candidate")
    for left, right in zip(oracle_runs, candidate_runs):
        if right["seconds"]:
            paired.append(left["seconds"] / right["seconds"])
    resolution = {
        "paired_speedups": paired,
        "paired_mean": statistics.fmean(paired) if paired else None,
        "paired_spread": (max(paired) - min(paired)) if len(paired) > 1 else None,
        "candidate_faster_in": sum(1 for value in paired if value > 1.0),
        "pairs": len(paired),
    }
    if len(paired) > 1:
        error = statistics.stdev(paired) / math.sqrt(len(paired))
        # Two standard errors is a ~95% interval for this many pairs. It is an
        # approximation and is named as one; the point is a bound that shrinks
        # with evidence, not a precise coverage claim.
        resolution["paired_standard_error"] = error
        resolution["interval_half_width"] = 2.0 * error
        # Advisory only: never changes exactness or the reported speedup, just
        # how much weight the number can bear.
        resolution["resolvable"] = (
            abs(resolution["paired_mean"] - 1.0) > 2.0 * error)

    report = {
        "schema": "pdg-reference-pipeline-baseline-v1",
        "label": args.label,
        "pipeline": {
            "path": str(args.pipeline),
            "sha256": sha256(args.pipeline),
        },
        "fixture": {
            "laz": {"path": str(args.fixture_laz),
                    "bytes": args.fixture_laz.stat().st_size,
                    "sha256": sha256(args.fixture_laz)},
            "copc": ({"path": str(args.fixture_copc),
                      "bytes": args.fixture_copc.stat().st_size,
                      "sha256": sha256(args.fixture_copc)}
                     if args.fixture_copc and args.fixture_copc.exists() else None),
            "extent": extent,
        },
        "binaries": {
            "oracle": {"path": str(args.oracle), "sha256": sha256(args.oracle)},
            "candidate": {"path": str(args.candidate),
                          "sha256": sha256(args.candidate)},
        },
        "environment": {
            "platform": platform.platform(),
            "cache_state": "warm; %d untimed run(s) per executable; no explicit "
                           "page-cache eviction" % args.warmups,
            "frozen_time_library": (str(args.frozen_time_library)
                                    if args.frozen_time_library else None),
            "freeze_epoch": args.freeze_epoch,
        },
        "protocol": "alternating oracle/candidate, outputs removed before each run",
        "summary": summary,
        "comparison": {
            "exact_outputs": exact,
            "exact_artifacts": artifacts_exact,
            "exact_stdout": stdout_exact,
            "exact_stderr": stderr_exact,
            "median_speedup": speedup,
            "resolution": resolution,
            "artifact_names": [a["name"] for a in
                               (measured("oracle")[0]["artifacts"] if measured("oracle") else [])],
            "oracle_artifact_sha256": list(oracle_hashes[0]) if oracle_hashes else [],
            "candidate_artifact_sha256": list(candidate_hashes[0]) if candidate_hashes else [],
        },
        "failures": [{"label": r["label"], "returncode": r["returncode"],
                      "stderr_head": r["stderr_head"]} for r in failures],
        "runs": runs,
    }
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    status = "exact" if exact else ("FAILED" if failures else "NOT EXACT")
    speed = f"{speedup:.6f}x" if speedup else "n/a"
    half = resolution.get("interval_half_width")
    note = ""
    if half is not None:
        note = (f"; paired {resolution['paired_mean']:.4f}x "
                f"+/- {half:.4f} ({resolution['pairs']} pairs)")
        if resolution.get("resolvable") is False:
            note += " (NOT RESOLVABLE: interval spans parity)"
    print(f"{args.label}: {status}; median speedup {speed}{note}; "
          f"report {args.report}")
    if failures:
        print(f"  {len(failures)} failing run(s); first: "
              f"{failures[0]['label']} rc={failures[0]['returncode']} "
              f"{failures[0]['stderr_head'][:160]}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
