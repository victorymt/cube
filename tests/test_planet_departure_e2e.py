"""Exercise a real flight with only one worker publishing terrain columns."""
from pathlib import Path
import subprocess
import tempfile


def departure():
    route = Path("docs/visual/planet-expedition.dsl").read_text()
    start, marker, _ = route.partition("ship cruise 148\n")
    assert marker, "missing forest departure"
    return start + marker + """wait until ship.waits > 0 || ship.contacts > 0 || player.position.y >= 2600 timeout 2400
screenshot
assert ship.contacts == 0 && ship.waits == 0
assert !camera.inside_solid && ship.speed > 147 && ship.travelled > 4800
exit 0
"""


if __name__ == "__main__":
    run = Path(tempfile.mkdtemp(prefix="planet-departure-"))
    print(run, flush=True)
    (run / "assets").symlink_to(Path("assets").resolve(), target_is_directory=True)
    (run / "replay.dsl").write_text(departure())
    with (run / "game.log").open("w") as log:
        subprocess.run([Path("build/normal/voxelcraft").resolve(), "--debug-hidden",
                        "--debug-resolution=1280x720", "--chunk-workers", "1",
                        "--debug-script", "replay.dsl"], cwd=run, stdout=log,
                       stderr=subprocess.STDOUT, check=True, timeout=420)
    assert "DEBUG_SCRIPT exit code=0" in (run / "game.log").read_text()
    reports = sorted((run / "screenshots").glob("*.txt"))
    assert len(reports) == 7
    for path in reports:
        row = dict(line.split("=", 1) for line in path.read_text().splitlines() if "=" in line)
        assert row["camera.inside_solid"] == "false", path
        assert row["ship.waits"] == row["ship.contacts"] == "0", path
        assert row["render.coverage.live_missing"] == row["render.coverage.far_missing"] == "0", path
    print("Single-worker forest departure passed")
