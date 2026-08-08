#!/usr/bin/env python3
"""Verify the raw-report hashes named by a placement calibration record."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
from typing import Any


class VerificationError(RuntimeError):
    """Raised when calibration provenance is malformed or has changed."""


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("calibration", type=Path)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    parser.add_argument(
        "--require-all",
        action="store_true",
        help="fail when a referenced local raw report is unavailable",
    )
    return parser.parse_args()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(8 * 1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def reports(case: dict[str, Any]) -> list[dict[str, str]]:
    result: list[dict[str, str]] = []
    if "report" in case:
        result.append(case["report"])
    result.extend(case.get("reports", []))
    if not result:
        raise VerificationError(f"case has no report provenance: {case['id']}")
    return result


def main() -> int:
    args = parse_args()
    document = json.loads(args.calibration.read_text(encoding="utf-8"))
    if document.get("schema") != "pdg-placement-calibration-v1":
        raise VerificationError("unsupported placement calibration schema")

    expected: dict[Path, str] = {}
    waived: set[Path] = set()
    for case in document["cases"]:
        for report in reports(case):
            path = Path(report["path"])
            if not path.is_absolute():
                path = args.repo_root / path
            digest = report["sha256"]
            previous = expected.setdefault(path, digest)
            if previous != digest:
                raise VerificationError(f"conflicting hashes for {path}")
            # A narrow status-gated waiver: a report explicitly recorded as
            # lost to the environment may be absent under --require-all. Its
            # recorded digest still binds — a restored file must match — and
            # an unmarked missing file still fails.
            if str(report.get("physical_file", "")).startswith(
                "lost-to-environment"
            ):
                waived.add(path)

    verified = 0
    missing: list[Path] = []
    waived_missing: list[Path] = []
    for path, expected_digest in expected.items():
        if not path.is_file():
            (waived_missing if path in waived else missing).append(path)
            continue
        actual_digest = sha256_file(path)
        if actual_digest != expected_digest:
            raise VerificationError(
                f"raw report hash mismatch: {path}\n"
                f"expected {expected_digest}\nactual   {actual_digest}"
            )
        verified += 1

    if missing and args.require_all:
        rendered = "\n".join(str(path) for path in missing)
        raise VerificationError(f"missing raw calibration reports:\n{rendered}")
    print(
        f"verified {verified}/{len(expected)} unique raw reports; "
        f"missing {len(missing)}; waived-lost {len(waived_missing)}"
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, KeyError, TypeError, ValueError, VerificationError) as error:
        raise SystemExit(f"verify_placement_calibration: {error}") from error
