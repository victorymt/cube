"""Verify a continuous expedition from the forest to the ring, orbit and back."""
from math import hypot
from pathlib import Path
import subprocess
import sys
import tempfile


def position(report):
    return tuple(map(float, report["player.position"].split(",")))


def clearing_distance(point, origin):
    # Within this clearing the longitude scale is cos(latitude). Latitude
    # and height are already in metres. Only use this at short range.
    return hypot((point[0] - origin[0]) * 0.543, point[2] - origin[2])


def verify(run):
    report_paths = sorted((run / "screenshots").glob("*.txt"))
    assert len(report_paths) == 76, (run, len(report_paths))
    log = (run / "game.log").read_text()
    assert "DEBUG_SCRIPT exit code=0" in log
    assert log.count("DEBUG_CONTROL ship exit ok") == 2
    assert log.count("DEBUG_CONTROL mouse right queued") == 3
    for cmd in ("teleport", "surface monument ", "surface address", "surface pose",
                "ship begin", "ship enter", "load", "fly on"):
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
    contacts = [int(s["ship.contacts"]) for s in reports]
    assert contacts == [0] * 39 + [1] * 5 + [0] * 29 + [1] * 3, contacts
    assert distance[45] == distance[46]
    assert all(a < b for a, b in zip(distance[46:73], distance[47:74]))

    # Screens 47 through 62 stay over the same point while crossing both
    # the editable ceiling and the boundary of the physical footprint.
    flight = reports[46:62]
    launch, orbit, arrival = flight[0], flight[10], flight[-1]
    track = [position(r) for r in flight]
    assert len({(x, z) for x, _, z in track}) == 1, track
    height = [y for _, y, _ in track]
    assert 285000 < height[10] < 380000 and 3000 < height[-1] < 4500
    assert all(a < b for a, b in zip(height[:10], height[1:11]))
    assert all(a > b for a, b in zip(height[10:], height[11:]))
    assert abs(distance[61] - distance[46] - (2 * height[10] - height[0] - height[-1])) < 2
    for state in (launch, orbit, arrival):
        assert float(state["ship.speed"]) == 0
    fuel = [float(s["ship.fuel"]) for s in flight]
    assert fuel[0] > fuel[10] > fuel[-1] > 5
    assert int(launch["coverage.cube.admitted"]) > 0
    assert int(arrival["coverage.cube.ready"]) > 0
    assert int(arrival["render.coverage.monument_parts"]) > 0
    for s in flight[6:-1]:
        assert s["coverage.cube.admitted"] == s["render.coverage.live_requested"] == "0"
        assert int(s["render.coverage.far_patches"]) > 0
    assert orbit["render.coverage.far_faces"] == "63"
    assert orbit["render.coverage.far_pending"] == arrival["render.coverage.far_pending"] == "0"

    # Screens 63 through 76 fly back to the deployment site, touch down,
    # disembark and walk to the original spawn. Nothing resets after orbit.
    origin = position(reports[0])
    pad = position(reports[5])
    homeward = reports[61:]
    points = [position(s) for s in homeward]
    for a, b in zip(points[:8], points[1:9]):
        assert all(u > v for u, v in zip(a, b)), (a, b)
    assert all(s["player.driving"] == "true" for s in homeward[:-2])
    assert 21000 < distance[70] - distance[61] < 22500
    assert all(clearing_distance(p, pad) < 1 for p in points[9:-2])
    assert all(a[1] > b[1] for a, b in zip(points[9:12], points[10:13]))
    assert abs(points[-3][1] - origin[1]) < 0.1
    assert distance[-3] == distance[-2] == distance[-1]
    assert clearing_distance(points[-2], origin) > 2
    error = clearing_distance(points[-1], origin)
    assert error < 1 and abs(points[-1][1] - origin[1]) < 0.1
    for state in reports[-3:]:
        assert float(state["ship.speed"]) == 0 and int(state["coverage.cube.ready"]) > 0
    for state in reports[-2:]:
        assert state["player.driving"] == "false" and state["player.on_ground"] == "true"
    reserve = [float(s["ship.fuel"]) for s in reports]
    assert all(a >= b for a, b in zip(reserve, reserve[1:]))
    assert reserve[61] > reserve[-1] > 1
    print(f"Landed at the ring after {distance[39]:.1f} m, reached {height[10]:.1f} m, "
          f"flew {distance[-1] - distance[61]:.1f} m back to the forest, "
          f"walked to within {error:.2f} m of spawn with {reserve[-1]:.2f} fuel", run)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix="planet-expedition-"))
        subprocess.run(["scripts/run-scene.sh", "--no-trace", "--scene-file",
                        "docs/visual/planet-expedition.dsl", "--run-dir", directory,
                        "--timeout", "2200"], check=True)
        verify(directory)
