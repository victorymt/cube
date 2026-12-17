"""Keep the exhaust behind the cockpit, with two visible external nozzles."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image


def verify(run):
    reports = sorted((run / "screenshots").glob("*.txt"))
    assert len(reports) == 14, run
    lamps = []
    for index, report in enumerate(reports):
        state = dict(line.split("=", 1) for line in report.read_text().splitlines() if "=" in line)
        assert state["camera.inside_solid"] == "false" and float(state["ship.speed"]) > 140
        assert state["ship.waits"] == state["ship.contacts"] == "0"
        assert state["camera.third_person"] == ("false" if index < 11 else "true")
        assert state["render.coverage.far_missing"] == "0"
        with Image.open(report.with_suffix(".png")) as image:
            assert image.size == (1280, 720)
            rgb = image.convert("RGB")

            def count(box, predicate):
                patch = rgb.crop(box)
                pixels = getattr(patch, "get_flattened_data", patch.getdata)()
                return sum(predicate(*pixel) for pixel in pixels)

            if index < 11:
                # One extra tick of inherited velocity carried a particle
                # from a nozzle past the camera into this otherwise clear sky.
                for side in [(0, 235, 180, 560), (1100, 235, 1280, 560)]:
                    flash = count(side, lambda r, g, b: b - r > 104)
                    assert flash < 65, (report, side, flash)
            else:
                lamps.append([count((x, 310, x+60, 406),
                                    lambda r, g, b: min(g, b) > 220 and r > 200)
                              for x in (562, 655)])
    # Cruise, nearly idle and full thrust, in the same exterior view.
    for cruise, idle, full in zip(*lamps):
        assert min(cruise, full) > idle + 20, lamps
    print("cockpit and twin plumes passed", lamps, run)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix="planet-exhaust-"))
        subprocess.run(["scripts/run-scene.sh", "--no-trace", "--scene-file",
                        "docs/visual/planet-exhaust.dsl", "--run-dir", directory,
                        "--timeout", "420"], check=True)
        verify(directory)
