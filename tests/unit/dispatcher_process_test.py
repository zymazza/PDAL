#!/usr/bin/env python3
"""Linux process-boundary checks for the thin sibling dispatcher."""
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile


PDG, ENGINE, ORACLE = map(pathlib.Path, sys.argv[1:4])


def run(path, pipeline, env=None):
    file = path.parent / "pipeline.json"
    file.write_text(pipeline)
    return subprocess.run([str(path), "pipeline", str(file)], text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          env=env)


def wrapper(path, log, tag):
    path.write_text("#!/bin/sh\nprintf '%s|%s\\n' '" + tag + "' \"$*\" >> '" +
                    str(log) + "'\nexit 0\n")
    path.chmod(0o755)


with tempfile.TemporaryDirectory(prefix="pdg-dispatch-") as temp:
    root = pathlib.Path(temp)
    pdg = root / "pdg"
    shutil.copy2(PDG, pdg)
    log = root / "route.log"
    wrapper(root / "pdal", log, "oracle")
    wrapper(root / "pdg-engine", log, "engine")

    opaque = '["input.e57", {"type":"filters.opaque_plugin"}, "output.las"]'
    result = run(pdg, opaque)
    assert result.returncode == 0, result.stderr
    assert log.read_text().startswith("oracle|pipeline "), log.read_text()

    log.unlink()
    candidate = ('{"pipeline":[{"type":"readers.las","filename":"in.las"},'
                 '{"type":"filters.assign"},'
                 '{"type":"writers.las","filename":"out.las"}]}')
    result = run(pdg, candidate)
    assert result.returncode == 0, result.stderr
    assert log.read_text().startswith("engine|pipeline "), log.read_text()

    # The explicit PDG-only resident command always belongs to the engine,
    # even when its pipeline would otherwise be opaque to the thin launcher.
    log.unlink()
    resident = root / "resident.json"
    resident.write_text(opaque)
    result = subprocess.run([str(pdg), "resident", str(resident), "--stats",
                             str(root / "stats.json")], text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    assert result.returncode == 0, result.stderr
    assert log.read_text().startswith("engine|resident "), log.read_text()

    # Ambiguous CLI options must remain in-engine rather than direct-oracle.
    log.unlink()
    result = subprocess.run([str(pdg), "pipeline", str(root / "pipeline.json"),
                             "--unknown"], text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE)
    assert result.returncode == 0, result.stderr
    assert log.read_text().startswith("engine|pipeline "), log.read_text()

    (root / "pdg-engine").unlink()
    result = run(pdg, candidate)
    assert result.returncode == 127 and "unable to execute PDG engine" in result.stderr

    wrapper(root / "pdg-engine", log, "engine")
    (root / "pdal").chmod(0o644)
    result = run(pdg, opaque)
    assert result.returncode == 126 and "unable to execute pinned PDAL fallback" in result.stderr

with tempfile.TemporaryDirectory(prefix="pdg-engine-fallback-") as temp:
    root = pathlib.Path(temp)
    pdg = root / "pdg"
    engine = root / "pdg-engine"
    shutil.copy2(PDG, pdg)
    shutil.copy2(ENGINE, engine)
    log = root / "oracle.log"
    wrapper(root / "pdal", log, "oracle")
    pipeline = root / "unsupported.json"
    pipeline.write_text(
        '{"pipeline":[{"type":"readers.las","filename":"in.las"},'
        '{"type":"filters.assign"},'
        '{"type":"writers.las","filename":"out.las"}]}'
    )
    result = subprocess.run([str(pdg), "pipeline", str(pipeline), "--unknown"],
                            text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE)
    assert result.returncode == 0, result.stderr
    assert log.read_text() == f"oracle|pipeline {pipeline} --unknown\n"
