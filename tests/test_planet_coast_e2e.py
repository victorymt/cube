"""Keep the ocean open while retaining the distant ice and foreground summit."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image


def verify(run):
    shots = sorted((run / "screenshots").glob("*.txt"))
    assert len(shots) == 2, run
    for report in shots:
        state = dict(line.split("=", 1) for line in report.read_text().splitlines() if "=" in line)
        assert state["ship.waits"] == state["ship.contacts"] == "0", report
        assert state["render.coverage.far_missing"] == state["render.coverage.live_missing"] == "0"
        assert state["camera.inside_solid"] == "false"
    assert 1720 < float(state["ship.travelled"]) < 1810, run
    assert float(state["ship.speed"]) > 173
    with Image.open(shots[-1].with_suffix(".png")) as frame:
        assert frame.size == (1280, 720)
        rgb = frame.convert("RGB")

        def count(box, predicate):
            section = rgb.crop(box)
            pixels = getattr(section, "get_flattened_data", section.getdata)()
            return sum(predicate(*pixel) for pixel in pixels)

        # The water in front of the ice edge used to be filled with
        # pale grey blocks, each the width of one remote sample.
        sea = (16, 444, 215, 566)
        rock = count(sea, lambda r, g, b: r > 85 and b - r < 55)
        assert rock < 120, (run, rock)
        assert count(sea, lambda r, g, b: b - r > 55 and b < 164) > 22000
        assert count((232, 346, 322, 386), lambda r, g, b: r > 128 and b > g > r) > 250
        assert count((750, 308, 910, 430), lambda r, g, b: r < 100 and b < 124) > 5000
    print("coastal descent passed", run)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        for directory in sys.argv[1:]:
            verify(Path(directory))
    else:
        directory = Path(tempfile.mkdtemp(prefix="planet-coast-"))
        subprocess.run(["scripts/run-scene.sh", "--no-trace", "--scene-file",
                        "docs/visual/planet-coast-perf.dsl", "--run-dir", directory,
                        "--timeout", "420"], check=True)
        verify(directory)
