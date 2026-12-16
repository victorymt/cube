"""Check the ground below the pilot during the rock arch traversal."""
from pathlib import Path
import subprocess
import sys
import tempfile
from PIL import Image


def verify(run):
    shots = sorted((run / "screenshots").glob("*.txt"))
    assert len(shots) == 16, run
    distances = []
    for index, report in enumerate(shots):
        state = dict(line.split("=", 1) for line in report.read_text().splitlines() if "=" in line)
        assert state["camera.inside_solid"] == "false", report
        assert state["ship.waits"] == state["ship.contacts"] == "0", report
        assert state["render.coverage.far_missing"] == state["render.coverage.live_missing"] == "0"
        requested, local, backup, pending = (int(state["render.coverage.live_" + key])
                                              for key in ("requested", "local", "backup", "pending"))
        assert requested == local + backup + pending, report
        distances.append(float(state["ship.travelled"]))
        if index in (7, 15):
            assert state["ship.speed"] == "0.000000", report
            assert state["render.coverage.far_pending"] == state["render.coverage.live_pending"] == "0"
        # The flight is level. Rock or alluvium must cover the band below
        # the ship and above the inventory in both directions. The clear
        # sky is a pale blue even along a ray into the planet.
        with Image.open(report.with_suffix(".png")) as image:
            assert image.size == (1280, 720)
            ground = image.crop((8, 430, 1200, 620)).convert("RGB")
            pixels = getattr(ground, "get_flattened_data", ground.getdata)()
            sky = sum(r > 168 and g > r+14 and b > g+8 for r, g, b in pixels)
            assert sky < 64, (report, sky)
    assert 1250 < distances[5] < 1350
    assert 1500 < distances[6] == distances[7] < 1600
    assert 3000 < distances[-1] == distances[-2] < 3200
    print("arch flight passed", run)


if __name__ == "__main__":
    if len(sys.argv) == 2:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix="planet-cruise-"))
        subprocess.run(["scripts/run-scene.sh", "--no-trace", "--scene-file",
                        "docs/visual/planet-cruise.dsl", "--run-dir", directory,
                        "--timeout", "420"], check=True)
        verify(directory)
