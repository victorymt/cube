"""Validate the continuous forest, ring, landing and departure replay."""
from pathlib import Path
import subprocess
import sys
import tempfile


def verify(run):
    report_paths = sorted((run / "screenshots").glob("*.txt"))
    assert len(report_paths) == 46, (run, len(report_paths))
    log = (run / "game.log").read_text()
    assert "DEBUG_SCRIPT exit code=0" in log
    assert "DEBUG_CONTROL ship exit ok" in log
    assert log.count("DEBUG_CONTROL mouse right queued") == 3
    for cmd in ("teleport", "surface monument ", "surface address", "surface pose",
                "ship begin", "load", "fly on"):
        assert "DEBUG_CONTROL " + cmd not in log, cmd
    reports = []
    for path in report_paths:
        assert path.with_suffix(".png").is_file(), path
        s = dict(line.split("=", 1) for line in path.read_text().splitlines() if "=" in line)
        assert s["world.dimension"] == "home" and s["camera.inside_solid"] == "false", path
        assert s["ship.waits"] == "0", path
        for key in ("live_missing", "live_duplicates", "far_missing", "monument_missing"):
            assert int(s["render.coverage." + key]) == 0, (key, path)
        requested, local, backup, pending = (int(s["render.coverage.live_" + key])
                                           for key in ("requested", "local", "backup", "pending"))
        assert requested == local + backup + pending, path
        reports.append(s)
    distance = [float(s["ship.travelled"]) for s in reports]
    assert all(a <= b for a, b in zip(distance[:43], distance[1:44]))
    assert 24200 < distance[22] < 25500 and 28000 < distance[23] < 29000
    assert 38600 < distance[39] == distance[43] < 40000
    assert 425 < distance[44] < distance[45] < 490
    assert [int(s["ship.contacts"]) for s in reports] == [0] * 39 + [1] * 5 + [0] * 2
    assert reports[-1]["ship.speed"] == "0.000000"
    print(f"Continuous crossing and landing passed, {distance[39]:.1f} + {distance[45]:.1f} m", run)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix="planet-expedition-"))
        subprocess.run(["scripts/run-scene.sh", "--no-trace", "--scene-file",
                        "docs/visual/planet-expedition.dsl", "--run-dir", directory,
                        "--timeout", "1500"], check=True)
        verify(directory)
