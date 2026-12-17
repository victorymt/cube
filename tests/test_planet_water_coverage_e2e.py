"""Check spatial and moving-camera aliasing on distant cave water."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat


def jump_fraction(a, b):
    histogram = ImageChops.difference(a, b).histogram()
    return sum(histogram[8:]) / sum(histogram)


def verify(run):
    reports = sorted((run / "screenshots").glob("*.txt"))
    assert len(reports) == 4, run
    positions = set()
    previous = {}
    for report in reports:
        state = dict(line.split("=", 1) for line in report.read_text().splitlines() if "=" in line)
        positions.add(state["camera.position"])
        assert state["environment.underwater"] == state["camera.inside_solid"] == "false", report
        assert state["render.debug_mode"] == "final" and state["weather.name"] == "Clear", report
        assert int(state["render.coverage.far_water"]) > 0, report
        with Image.open(report.with_suffix(".png")) as image:
            assert image.size == (1280, 720), report
            # Keep the two water depths separate. Only the far band may
            # show the repeating arcs on some terrain and LOD settings.
            for box in ((562, 244, 718, 283), (562, 331, 718, 362)):
                water = image.crop(box).convert("RGB")
                red, _, blue = ImageStat.Stat(water).mean
                assert blue > red + 25, (report, box, "water missing")
                y = water.convert("L")
                w, h = y.size
                spatial = jump_fraction(y.crop((0, 0, w - 1, h)), y.crop((1, 0, w, h)))
                assert spatial < 0.03, (report, box, "horizontal jumps", spatial)
                if box in previous:
                    temporal = jump_fraction(y, previous[box])
                    assert temporal < 0.05, (report, box, "flicker", temporal)
                previous[box] = y
    assert len(positions) == len(reports), "camera did not move"
    print("cave water coverage passed", run)


if __name__ == "__main__":
    if len(sys.argv) == 2:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix="planet-water-coverage-"))
        subprocess.run(["scripts/run-scene.sh", "--no-trace", "--scene-file",
                        "docs/visual/planet-water-coverage.dsl", "--run-dir", directory,
                        "--resolution", "1280x720", "--timeout", "420"], check=True)
        verify(directory)
