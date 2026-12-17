"""Validate the continuous forest, ring, landing, orbital climb and return replay."""
from pathlib import Path
import subprocess
import sys
import tempfile


def verify(run):
    report_paths = sorted((run / "screenshots").glob("*.txt"))
    assert len(report_paths) == 62, (run, len(report_paths))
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
    assert [int(s["ship.contacts"]) for s in reports] == [0] * 39 + [1] * 5 + [0] * 18
    assert distance[45] == distance[46]
    assert all(a < b for a, b in zip(distance[46:], distance[47:]))

    # Screens 47 through 62 stay over the same point while crossing both
    # the editable ceiling and the boundary of the physical footprint.
    flight = reports[46:]
    launch, orbit, arrival = flight[0], flight[10], flight[-1]
    track = [tuple(map(float, r["player.position"].split(","))) for r in flight]
    assert len({(x, z) for x, _, z in track}) == 1, track
    height = [y for _, y, _ in track]
    assert 285000 < height[10] < 380000 and 3000 < height[-1] < 4500
    assert all(a < b for a, b in zip(height[:10], height[1:11]))
    assert all(a > b for a, b in zip(height[10:], height[11:]))
    assert abs(distance[-1] - distance[46] - (2 * height[10] - height[0] - height[-1])) < 2
    for state in (launch, orbit, arrival):
        assert float(state["ship.speed"]) == 0
    fuel = [float(s["ship.fuel"]) for s in flight]
    assert all(a >= b for a, b in zip(fuel, fuel[1:]))
    assert fuel[0] > fuel[10] > fuel[-1] > 5
    assert int(launch["coverage.cube.admitted"]) > 0
    assert int(arrival["coverage.cube.ready"]) > 0
    assert int(arrival["render.coverage.monument_parts"]) > 0
    for s in flight[6:-1]:
        assert s["coverage.cube.admitted"] == s["render.coverage.live_requested"] == "0"
        assert int(s["render.coverage.far_patches"]) > 0
    assert orbit["render.coverage.far_faces"] == "63"
    assert orbit["render.coverage.far_pending"] == arrival["render.coverage.far_pending"] == "0"
    print(f"Landed after {distance[39]:.1f} m, reached {height[10]:.1f} m, "
          f"returned after {distance[-1]:.1f} m with {fuel[-1]:.2f} fuel", run)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix="planet-expedition-"))
        subprocess.run(["scripts/run-scene.sh", "--no-trace", "--scene-file",
                        "docs/visual/planet-expedition.dsl", "--run-dir", directory,
                        "--timeout", "1500"], check=True)
        verify(directory)
