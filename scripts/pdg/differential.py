#!/usr/bin/env python3
"""Compare all observable artifacts from pinned PDAL and a PDG candidate."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--oracle", required=True, type=Path)
    parser.add_argument(
        "--candidate-oracle", type=Path,
        help="PDAL executable the candidate delegates to (PDG_ORACLE_PDAL); "
             "defaults to --oracle. Pass the forked sibling pdal here when "
             "--oracle is the pinned upstream binary, so delegated fork "
             "execution is compared against pinned PDAL instead of "
             "silently becoming it (D0260)",
    )
    parser.add_argument("--candidate", required=True, type=Path)
    parser.add_argument("--case", required=True)
    parser.add_argument("--work-dir", required=True, type=Path)
    parser.add_argument("--keep-success", action="store_true")
    parser.add_argument("--allow-empty-command", action="store_true")
    parser.add_argument(
        "--seed-file",
        action="append",
        default=[],
        metavar="RELATIVE=SOURCE",
        help="copy SOURCE to RELATIVE in both isolated working directories",
    )
    parser.add_argument("--frozen-time-library", type=Path)
    parser.add_argument(
        "--oracle-preload",
        action="append",
        default=[],
        type=Path,
        help=(
            "shared library to preload before the frozen-time shim for the oracle"
        ),
    )
    parser.add_argument(
        "--candidate-preload",
        action="append",
        default=[],
        type=Path,
        help=(
            "shared library to preload before the frozen-time shim for the candidate"
        ),
    )
    parser.add_argument(
        "--candidate-env",
        action="append",
        default=[],
        metavar="NAME=VALUE",
        help="set one explicit environment value only for the candidate",
    )
    parser.add_argument("--freeze-epoch", type=int, default=1_704_067_200)
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if args.command and args.command[0] == "--":
        args.command = args.command[1:]
    if not args.command and not args.allow_empty_command:
        parser.error("a PDAL command is required after --")
    return args


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def file_digest(path: Path) -> str:
    value = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(8 * 1024 * 1024), b""):
            value.update(block)
    return value.hexdigest()


def environment(oracle: Path, frozen_time_library: Path | None,
        freeze_epoch: int) -> dict[str, str]:
    result = os.environ.copy()
    # Test assertions are role-local. Ambient copies must never alter either
    # side before explicit candidate-only assignments are applied.
    result.pop("PDAL_TEST_REQUIRE_LAZ_COMPRESSION_THREADS", None)
    # main() has already converted this CTest-only transport variable into
    # explicit preload paths.  Do not leak it into either product process:
    # the public launcher correctly treats every external PDG_* control as a
    # reason to retain the engine path.
    result.pop("PDG_DIFFERENTIAL_ASAN_PRELOAD", None)
    result.update(
        {
            "LC_ALL": "C",
            "TZ": "UTC",
            "PDG_ORACLE_PDAL": str(oracle.resolve()),
        }
    )
    if frozen_time_library:
        preload = str(frozen_time_library.resolve())
        if result.get("LD_PRELOAD"):
            preload += ":" + result["LD_PRELOAD"]
        result["LD_PRELOAD"] = preload
        result["PDAL_TEST_FROZEN_EPOCH"] = str(freeze_epoch)
    return result


def sanitizer_preloads_from_environment() -> list[Path]:
    """Return CTest-provided sanitizer libraries in required load order.

    Differential tests normally prepend the frozen-time shim.  ASan must load
    before that shim, so sanitizer builds pass the runtime here and main()
    folds it into the existing explicit preload lists before constructing each
    process environment.
    """
    value = os.environ.get("PDG_DIFFERENTIAL_ASAN_PRELOAD", "")
    if not value:
        return []
    result = [Path(item) for item in value.split(":") if item]
    for preload in result:
        if not preload.is_file():
            raise ValueError(f"sanitizer preload does not exist: {preload}")
    return result


def environment_assignments(values: list[str]) -> dict[str, str]:
    result: dict[str, str] = {}
    for value in values:
        name, separator, assignment = value.partition("=")
        if not separator or not name or "\0" in name or "\0" in assignment:
            raise ValueError(f"invalid environment assignment: {value!r}")
        result[name] = assignment
    return result


def run(program: Path, command: list[str], directory: Path,
        env: dict[str, str]) -> dict[str, object]:
    completed = subprocess.run(
        [str(program.resolve()), *command],
        cwd=directory,
        env=env,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )
    return {
        "returncode": completed.returncode,
        "stdout": completed.stdout,
        "stderr": completed.stderr,
    }


def files(directory: Path) -> dict[str, dict[str, object]]:
    result: dict[str, dict[str, object]] = {}
    for path in sorted(item for item in directory.rglob("*") if item.is_file()):
        relative = path.relative_to(directory).as_posix()
        result[relative] = {
            "bytes": path.stat().st_size,
            "sha256": file_digest(path),
            "path": path,
        }
    return result


def byte_difference(expected: bytes, actual: bytes) -> dict[str, object] | None:
    common = min(len(expected), len(actual))
    offset = next(
        (index for index in range(common) if expected[index] != actual[index]),
        common if len(expected) != len(actual) else None,
    )
    if offset is None:
        return None
    start = max(0, offset - 16)
    end = offset + 17
    return {
        "offset": offset,
        "expected_size": len(expected),
        "actual_size": len(actual),
        "expected_hex": expected[start:end].hex(),
        "actual_hex": actual[start:end].hex(),
    }


def file_difference(expected: Path, actual: Path) -> dict[str, object] | None:
    expected_size = expected.stat().st_size
    actual_size = actual.stat().st_size
    offset = 0
    with expected.open("rb") as expected_stream, actual.open("rb") as actual_stream:
        while True:
            expected_block = expected_stream.read(1024 * 1024)
            actual_block = actual_stream.read(1024 * 1024)
            if expected_block == actual_block:
                if not expected_block:
                    return None
                offset += len(expected_block)
                continue
            common = min(len(expected_block), len(actual_block))
            relative = next(
                (
                    index
                    for index in range(common)
                    if expected_block[index] != actual_block[index]
                ),
                common,
            )
            offset += relative
            break

    start = max(0, offset - 16)
    with expected.open("rb") as stream:
        stream.seek(start)
        expected_context = stream.read(33)
    with actual.open("rb") as stream:
        stream.seek(start)
        actual_context = stream.read(33)
    return {
        "offset": offset,
        "expected_size": expected_size,
        "actual_size": actual_size,
        "expected_hex": expected_context.hex(),
        "actual_hex": actual_context.hex(),
    }


def serial_run(result: dict[str, object]) -> dict[str, object]:
    stdout = result["stdout"]
    stderr = result["stderr"]
    assert isinstance(stdout, bytes) and isinstance(stderr, bytes)
    preview_bytes = 4096
    return {
        "returncode": result["returncode"],
        "stdout_bytes": len(stdout),
        "stdout_sha256": digest(stdout),
        "stdout_preview": stdout[:preview_bytes].decode(
            "utf-8", errors="backslashreplace"
        ),
        "stdout_preview_truncated": len(stdout) > preview_bytes,
        "stderr_bytes": len(stderr),
        "stderr_sha256": digest(stderr),
        "stderr_preview": stderr[:preview_bytes].decode(
            "utf-8", errors="backslashreplace"
        ),
        "stderr_preview_truncated": len(stderr) > preview_bytes,
    }


def compare(oracle_run: dict[str, object], candidate_run: dict[str, object],
        oracle_directory: Path, candidate_directory: Path) -> list[dict[str, object]]:
    differences: list[dict[str, object]] = []
    if oracle_run["returncode"] != candidate_run["returncode"]:
        differences.append(
            {
                "artifact": "returncode",
                "expected": oracle_run["returncode"],
                "actual": candidate_run["returncode"],
            }
        )
    for stream in ("stdout", "stderr"):
        expected = oracle_run[stream]
        actual = candidate_run[stream]
        assert isinstance(expected, bytes) and isinstance(actual, bytes)
        difference = byte_difference(expected, actual)
        if difference:
            differences.append({"artifact": stream, **difference})

    expected_files = files(oracle_directory)
    actual_files = files(candidate_directory)
    for relative in sorted(set(expected_files) | set(actual_files)):
        expected = expected_files.get(relative)
        actual = actual_files.get(relative)
        if expected is None or actual is None:
            differences.append(
                {
                    "artifact": relative,
                    "expected": "present" if expected else "missing",
                    "actual": "present" if actual else "missing",
                }
            )
            continue
        if expected["sha256"] != actual["sha256"]:
            expected_path = expected["path"]
            actual_path = actual["path"]
            assert isinstance(expected_path, Path) and isinstance(actual_path, Path)
            differences.append(
                {
                    "artifact": relative,
                    "expected_sha256": expected["sha256"],
                    "actual_sha256": actual["sha256"],
                    **(file_difference(expected_path, actual_path) or {}),
                }
            )
    return differences


def serial_files(directory: Path) -> dict[str, dict[str, object]]:
    return {
        relative: {"bytes": record["bytes"], "sha256": record["sha256"]}
        for relative, record in files(directory).items()
    }


def seed_files(specifications: list[str], oracle_directory: Path,
               candidate_directory: Path) -> list[dict[str, object]]:
    seeded: list[dict[str, object]] = []
    for specification in specifications:
        if "=" not in specification:
            raise ValueError(
                f"seed file must use RELATIVE=SOURCE: {specification}"
            )
        relative_text, source_text = specification.split("=", 1)
        relative = Path(relative_text)
        source = Path(source_text).resolve()
        if (not relative_text or relative.is_absolute() or ".." in relative.parts):
            raise ValueError(f"unsafe seed file destination: {relative_text}")
        if not source.is_file():
            raise ValueError(f"seed file source does not exist: {source}")
        for directory in (oracle_directory, candidate_directory):
            destination = directory / relative
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, destination)
        seeded.append(
            {
                "relative": relative.as_posix(),
                "source": str(source),
                "bytes": source.stat().st_size,
                "sha256": file_digest(source),
            }
        )
    return seeded


def main() -> int:
    args = parse_args()
    if not args.oracle.is_file() or not os.access(args.oracle, os.X_OK):
        print(f"oracle is not executable: {args.oracle}", file=sys.stderr)
        return 2
    if not args.candidate.is_file() or not os.access(args.candidate, os.X_OK):
        print(f"candidate is not executable: {args.candidate}", file=sys.stderr)
        return 2
    if args.frozen_time_library and not args.frozen_time_library.is_file():
        print(
            f"frozen-time library does not exist: {args.frozen_time_library}",
            file=sys.stderr,
        )
        return 2
    try:
        sanitizer_preloads = sanitizer_preloads_from_environment()
        candidate_assignments = environment_assignments(args.candidate_env)
    except ValueError as error:
        print(error, file=sys.stderr)
        return 2
    args.oracle_preload = [*sanitizer_preloads, *args.oracle_preload]
    args.candidate_preload = [*sanitizer_preloads, *args.candidate_preload]
    for preload in (*args.oracle_preload, *args.candidate_preload):
        if not preload.is_file():
            print(f"preload does not exist: {preload}", file=sys.stderr)
            return 2

    args.work_dir.mkdir(parents=True, exist_ok=True)
    case_root = Path(tempfile.mkdtemp(prefix=f"{args.case}-", dir=args.work_dir))
    oracle_directory = case_root / "oracle"
    candidate_directory = case_root / "candidate"
    oracle_directory.mkdir()
    candidate_directory.mkdir()

    try:
        seeded = seed_files(
            args.seed_file, oracle_directory, candidate_directory
        )
    except (OSError, ValueError) as error:
        print(f"unable to seed differential case: {error}", file=sys.stderr)
        shutil.rmtree(case_root)
        return 2

    oracle_env = environment(
        args.oracle, args.frozen_time_library, args.freeze_epoch
    )
    if args.oracle_preload:
        preload = ":".join(str(path.resolve()) for path in args.oracle_preload)
        if oracle_env.get("LD_PRELOAD"):
            preload += ":" + oracle_env["LD_PRELOAD"]
        oracle_env["LD_PRELOAD"] = preload
    candidate_env = environment(
        args.candidate_oracle or args.oracle, args.frozen_time_library,
        args.freeze_epoch
    )
    candidate_env.update(candidate_assignments)
    if args.candidate_preload:
        preload = ":".join(str(path.resolve()) for path in args.candidate_preload)
        if candidate_env.get("LD_PRELOAD"):
            preload += ":" + candidate_env["LD_PRELOAD"]
        candidate_env["LD_PRELOAD"] = preload
    oracle_run = run(args.oracle, args.command, oracle_directory, oracle_env)
    candidate_run = run(
        args.candidate, args.command, candidate_directory, candidate_env
    )
    differences = compare(
        oracle_run, candidate_run, oracle_directory, candidate_directory
    )
    report = {
        "schema": 1,
        "case": args.case,
        "command": args.command,
        "oracle": str(args.oracle.resolve()),
        "candidate": str(args.candidate.resolve()),
        "candidate_oracle": str((args.candidate_oracle or args.oracle).resolve()),
        "freeze_epoch": args.freeze_epoch if args.frozen_time_library else None,
        "oracle_preload": [
            str(path.resolve()) for path in args.oracle_preload
        ],
        "candidate_preload": [
            str(path.resolve()) for path in args.candidate_preload
        ],
        "candidate_environment": candidate_assignments,
        "seed_files": seeded,
        "oracle_run": serial_run(oracle_run),
        "candidate_run": serial_run(candidate_run),
        "oracle_artifacts": serial_files(oracle_directory),
        "candidate_artifacts": serial_files(candidate_directory),
        "differences": differences,
        "case_root": str(case_root),
    }
    reports = args.work_dir / "reports"
    reports.mkdir(exist_ok=True)
    report_path = reports / f"{args.case}.json"
    report_path.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")

    if differences:
        print(json.dumps(report, indent=2, sort_keys=True), file=sys.stderr)
        return 1
    print(f"exact match: {args.case} ({report_path})")
    if not args.keep_success:
        shutil.rmtree(case_root)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
