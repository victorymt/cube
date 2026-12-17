"""Fly from the forest beneath a floating island, through a dry gorge and over the peak to the ring, orbit and home."""
from math import cos, hypot
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat


PAIR_FRAMES = (1, 12, 14, 16, 18, 20, 21, 23, 24, 28, 42, 46, 60, 79)


def position(report):
    return tuple(map(float, report["player.position"].split(",")))


def clearing_distance(point, origin):
    # Within this clearing the longitude scale is cos(latitude). Latitude
    # and height are already in metres. Only use this at short range.
    return hypot((point[0] - origin[0]) * 0.543, point[2] - origin[2])


def near(state, x, h, z):
    # Check stationary waypoints in local metres. Longitude is scaled by radius.
    u, y, v = position(state)
    error = hypot((u - x) * cos(z / 166886.054), v - z)
    assert error < 25 and abs(y - h) < 15, (x, h, z, error, position(state))
    assert float(state["ship.speed"]) == 0, position(state)
    return y


def verify_gorge(reports):
    entrance, pass_by, bend, lip, climb, summit = reports
    assert all(s["player.driving"] == "true" and s["ship.contacts"] == s["ship.waits"] == "0"
               for s in reports)
    start = float(entrance["ship.travelled"])
    leg = [float(s["ship.travelled"]) - start for s in reports]
    assert 535 < leg[1] < 555 and 770 < leg[2] < 800 and 2350 < leg[3] < 2390, leg
    assert 3000 <= leg[4] - leg[3] < 3030 and 3840 < leg[5] - leg[3] < 3890, leg
    assert float(pass_by["ship.speed"]) > 110 and 1890 < position(pass_by)[1] < 1940
    assert 1434 < near(entrance, 330975.3, 1690, 179909.45) < 2752
    # Cross sections in test_terrain_cube check each flank along this corridor.
    # Compare against the bed and the lower rim of each cross section.
    assert 1816 < near(bend, 332487.78, 2013, 179993.52) < 3430
    assert 3248 < near(lip, 333812.75, 3461, 180057.62) < 3829
    for state in (bend, lip):
        assert cos(float(state["player.yaw_radians"]) - 1.45735) < -0.99
        assert float(state["player.pitch_radians"]) < -0.3
    assert float(climb["ship.speed"]) > 240
    assert near(summit, 335199.19, 7110, 179020.23) > 5834
    heights = [position(s)[1] for s in reports]
    assert all(a < b for a, b in zip(heights, heights[1:])), heights
    assert float(summit["player.pitch_radians"]) < -1


def verify_outbound(reports):
    assert all(s["player.driving"] == "true" for s in reports[4:])
    under = near(reports[10], 318510.62, 1630, 176460.56)
    assert 921 < under < 2186
    assert len({s["player.position"] for s in reports[10:13]}) == 1
    assert float(reports[11]["player.pitch_radians"]) > 1
    near(reports[13], 322129.09, 1630, 176767.05)
    above = near(reports[15], 325269.11, 3550, 177012.92)
    cloud = reports[14]
    base = float(cloud["weather.cloud_reference_y"]) + float(cloud["weather.cloud_base_height"])
    top = base + float(cloud["weather.cloud_thickness"])
    assert cloud["weather.cloud_genus"] == "Cumulus"
    assert under < base < position(cloud)[1] < top < above
    assert float(reports[13]["player.pitch_radians"]) > 0.3
    assert float(reports[15]["player.pitch_radians"]) < -0.2
    verify_gorge(reports[17:23])
    assert reports[22]["player.position"] == reports[23]["player.position"]
    assert float(reports[25]["ship.fuel"]) > 78


def verify_pair(report, clay, path):
    for key in ("camera.position", "camera.target", "camera.fov_y_degrees", "player.position",
                "ship.travelled", "weather.name"):
        assert report[key] == clay[key], (path, key)
    for suffix in ("far_pending", "live_pending", "target_missing_sections"):
        key = "render.coverage." + suffix
        assert report[key] == clay[key] == "0", (path, key)
    for suffix in ("far_patches", "far_faces", "monument_parts", "live_requested"):
        key = "render.coverage." + suffix
        assert report[key] == clay[key], (path, key)
    with Image.open(path.with_suffix(".png")) as image:
        r, g, b = image.convert("RGB").split()
        assert not ImageChops.difference(r, g).getbbox(), path
        assert not ImageChops.difference(r, b).getbbox(), path
        assert ImageStat.Stat(r).stddev[0] > 5, path


def verify_valley_wall(path):
    # At the gorge entrance the saddle occludes the entire lower half of
    # the sky. The open sides of the chamber look into rock, not daylight.
    with Image.open(path.with_suffix('.png')) as image:
        clay = image.convert('L')
        w, h = clay.size
        sky = clay.crop((7*w//16, 0, 9*w//16, h//32)).getextrema()
        assert sky[0] == sky[1], (path, 'no clear sky above the gorge', sky)
        below = clay.crop((0, h//2, w, h))
        leaks = below.histogram()[sky[0]]
        assert leaks == 0, (path, 'sky visible through the gorge wall', leaks)


def verify(run):
    report_paths = sorted((run / "screenshots").glob("*.txt"))
    assert len(report_paths) == 79 + len(PAIR_FRAMES), (run, len(report_paths))
    log = (run / "game.log").read_text()
    assert "DEBUG_SCRIPT exit code=0" in log
    assert "DEBUG_CONTROL hud visible=0" in log
    assert log.count("DEBUG_CONTROL ship exit ok") == 2
    assert log.count("DEBUG_CONTROL mouse right queued") == 3
    for cmd in ("teleport", "surface monument ", "surface address", "surface pose",
                "ship begin", "ship enter", "ship refuel", "load", "fly on"):
        assert "DEBUG_CONTROL " + cmd not in log, cmd
    reports = []
    paired = []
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
        if s["render.debug_mode"] == "clay":
            paired.append(len(reports))
            verify_pair(reports[-1], s, path)
            if len(reports) == 18:
                verify_valley_wall(path)
        else:
            assert s["render.debug_mode"] == "final", path
            reports.append(s)
    assert tuple(paired) == PAIR_FRAMES, paired
    assert len(reports) == 79
    assert all(state["player.driving"] == "false" for state in reports[:4] + reports[43:47])
    assert all(state["player.driving"] == "true" for state in reports[4:43] + reports[47:77])
    assert all(state["player.on_ground"] == "true" for state in reports[43:47])
    assert len({s["ship.fuel"] for s in reports[42:47]}) == 1
    dock = position(reports[43])
    away = position(reports[44])
    assert hypot((dock[0] - away[0]) * cos(dock[2] / 166886.054), dock[2] - away[2]) > 10
    distance = [float(s["ship.travelled"]) for s in reports]
    assert all(a <= b for a, b in zip(distance[:46], distance[1:47]))
    verify_outbound(reports[:26])
    assert 30700 < distance[25] < 31200 and 34450 < distance[26] < 34850
    assert 44800 < distance[42] == distance[46] < 45400
    assert 425 < distance[47] < distance[48] < 490
    contacts = [int(s["ship.contacts"]) for s in reports]
    assert contacts == [0] * 42 + [1] * 5 + [0] * 29 + [1] * 3, contacts
    assert distance[48] == distance[49]
    assert all(a < b for a, b in zip(distance[49:76], distance[50:77]))

    # Screens 50 through 65 stay over the same point while crossing both
    # the editable ceiling and the boundary of the physical footprint.
    flight = reports[49:65]
    launch, orbit, arrival = flight[0], flight[10], flight[-1]
    track = [position(r) for r in flight]
    assert len({(x, z) for x, _, z in track}) == 1, track
    height = [y for _, y, _ in track]
    assert 285000 < height[10] < 380000 and 3000 < height[-1] < 4500
    assert all(a < b for a, b in zip(height[:10], height[1:11]))
    assert all(a > b for a, b in zip(height[10:], height[11:]))
    assert abs(distance[64] - distance[49] - (2 * height[10] - height[0] - height[-1])) < 2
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

    # Screens 66 through 79 fly back to the deployment site, touch down,
    # disembark and walk to the original spawn. Nothing resets after orbit.
    origin = position(reports[0])
    pad = position(reports[5])
    homeward = reports[64:]
    points = [position(s) for s in homeward]
    for a, b in zip(points[:8], points[1:9]):
        assert all(u > v for u, v in zip(a, b)), (a, b)
    assert all(s["player.driving"] == "true" for s in homeward[:-2])
    assert 21000 < distance[73] - distance[64] < 22500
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
    assert reserve[64] > reserve[-1] > 1
    print(f"Flew under the island at {position(reports[10])[1]:.1f} m, "
          f"through the gorge at {position(reports[19])[1]:.1f} m, "
          f"over the summit at {position(reports[22])[1]:.1f} m, "
          f"landed at the ring after {distance[42]:.1f} m, reached {height[10]:.1f} m, "
          f"flew {distance[-1] - distance[64]:.1f} m back to the forest, "
          f"walked to within {error:.2f} m of spawn with {reserve[-1]:.2f} fuel", run)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix="planet-grand-expedition-"))
        subprocess.run(["scripts/run-scene.sh", "--no-trace", "--scene-file",
                        "docs/visual/planet-grand-expedition.dsl", "--run-dir", directory,
                        "--timeout", "2200"], check=True)
        verify(directory)
