"""Walking across a polar lake must not expose water between ice meshes."""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image


def verify(run):
    shots = sorted((run / "screenshots").glob("*.txt"))
    assert len(shots) == 8, run
    positions = []
    for report in shots:
        state = dict(line.split("=", 1) for line in report.read_text().splitlines() if "=" in line)
        assert state["camera.inside_solid"] == state["environment.underwater"] == "false"
        assert state["render.coverage.far_missing"] == state["render.coverage.live_missing"] == "0"
        x, y, z = map(float, state["player.position"].split(","))
        assert 150 <= y < 150.1 and abs(x) > 400000, report
        positions.append((x, z))
        # Below the horizon and reticle, above the inventory. The lit ice
        # is bright here even in albedo, normal and shadow debug passes.
        with Image.open(report.with_suffix(".png")) as image:
            assert image.size == (1280, 720)
            ice = image.crop((160, 430, 1100, 615)).convert("RGB")
            pixels = getattr(ice, "get_flattened_data", ice.getdata)()
            dark = sum(max(rgb) < 148 for rgb in pixels)
            assert dark < 8, (report, dark)
    assert abs(positions[0][0] - positions[-1][0]) > 50
    print("polar ice walk passed", run)


if __name__ == "__main__":
    if len(sys.argv) == 2:
        verify(Path(sys.argv[1]))
    else:
        directory = Path(tempfile.mkdtemp(prefix="planet-ice-"))
        subprocess.run(["scripts/run-scene.sh", "--no-trace", "--scene-file",
                        "docs/visual/planet-ice-seam.dsl", "--run-dir", directory,
                        "--timeout", "420"], check=True)
        verify(directory)
