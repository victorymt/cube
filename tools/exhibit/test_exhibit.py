"""Offline checks with synthetic images and the actual export codecs."""
import base64
import fcntl
import io
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import numpy as np
from PIL import Image

import exhibit as ex
from tools.devkit import gpu_queue


class ExhibitTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.work = Path(self.temp.name)
        self.lock = self.work / "gpu.lock"
        self.enterContext(patch.dict(os.environ, CUBE_GPU_LOCK=str(self.lock), CUBE_GPU_LEASE="",
                                     CUBE_CPU_LEASE=""))
        self.vram = self.enterContext(patch.object(gpu_queue, "free_vram_mib", return_value=4096))

    def test_inventory(self):
        jobs = ex.plan()
        self.assertEqual(len(jobs), 16)
        self.assertEqual(sum(len(job[1]) for job in jobs.values()), 34)
        self.assertEqual(sum(n for _, _, n, fps in jobs.values() if fps), 712)
        self.assertAlmostEqual(sum(ex.SECONDS.values()), 35.3)
        self.assertEqual({s["clip"]: s["cover"] for s in ex.SITES if "cover" in s},
                         {k: v[0] for k, v in ex.COVERS.items()})
        for key, (_, index) in ex.COVERS.items():
            self.assertLess(index, jobs[f"films/{key}"][2])

    def test_levels_and_linear_filter(self):
        # Black/white stripes integrate to sRGB 188 in linear light.
        im = Image.fromarray(np.tile(np.uint8([0, 0, 0, 255, 255, 255]), (2160, 640))).convert("RGB")
        expected = ex.webp(ex.resize(ex.planes(im), 1280), 97, 5)
        master, direct = ex.photo_levels(im)
        source = self.work / "v1.webp"
        source.write_bytes(ex.webp(master, 95, 6))
        preview = self.work / "v1@1280.webp"
        preview.write_bytes(direct)
        cover = self.work / "peak.png"
        im.save(cover)
        with Image.open(source) as lossy:
            self.assertNotEqual(expected, ex.webp(ex.resize(ex.planes(lossy), 1280), 97, 5))
        with patch.dict(ex.ALTITUDES, {"v1": 2145}, clear=True), \
                patch.dict(ex.COVERS, {"ring": ("peak", 13)}, clear=True), \
                patch.dict(ex.SECONDS, clear=True):
            html = b"".join(ex.assemble({"v1": source, "v1@1280": preview, "peak": cover}))
        catalog = json.loads(html.split(b'type="application/json">')[1].split(b"</script>")[0])
        for key in ("v1@1280", "peak@1280"):
            self.assertEqual(base64.b64decode(catalog["assets"][key][1]), expected)
        for width, name in catalog["levels"]["v1"]:
            mime, payload = catalog["assets"][name]
            self.assertEqual(mime, "image/webp")
            with Image.open(io.BytesIO(base64.b64decode(payload))) as variant:
                self.assertEqual(variant.size, (width, width * 9 // 16))
                if width == 112:
                    self.assertAlmostEqual(variant.convert("L").getpixel((56, 31)), 188, delta=3)
        self.assertEqual([row[0] for row in catalog["levels"]["v1"]], list(ex.WIDTHS))

    def test_visible_coverage(self):
        state = dict.fromkeys(ex.VISIBLE_COVERAGE, "0")
        state["render.coverage.target_missing_sections"] = "12"
        ex.check_coverage(state, "v6")
        for key in ex.VISIBLE_COVERAGE:
            with self.subTest(field=key), self.assertRaisesRegex(ValueError, key):
                ex.check_coverage({**state, key: "1"}, "v6")
        for key in state:
            with self.subTest(missing=key), self.assertRaisesRegex(ValueError, key):
                ex.check_coverage({k: v for k, v in state.items() if k != key}, "v6")
        state[ex.GLOBAL_MISSING] = "unknown"
        with self.assertRaisesRegex(ValueError, ex.GLOBAL_MISSING):
            ex.check_coverage(state, "v6")

    def test_resume_and_reject_faulty_retake(self):
        def fake_runner(cmd, **kwargs):
            lease, = gpu_queue.snapshot()["jobs"]
            self.assertEqual((lease["label"], lease["mode"], lease["state"]),
                             ("exhibit-stills-dock", "exclusive", "running"))
            self.assertEqual(kwargs["env"]["CUBE_GPU_LEASE"], "exclusive")
            ticket, gpu = kwargs["pass_fds"]
            self.assertTrue(os.path.samestat(os.fstat(gpu), self.lock.stat()))
            self.assertNotEqual(ticket, gpu)
            with self.lock.open("ab") as rival, self.assertRaises(BlockingIOError):
                fcntl.flock(rival, fcntl.LOCK_SH | fcntl.LOCK_NB)
            run = Path(cmd[cmd.index("--run-dir") + 1])
            (run / "screenshots").mkdir(parents=True)
            scene = Path(cmd[cmd.index("--scene-file") + 1])
            (run / "scene.dsl").write_bytes(scene.read_bytes())
            (run / "manifest.txt").write_text("ok=true\nresolution=3840x2160\nframebuffer=3840x2160\n"
                                              "capture_count=1\nreport_count=1\n")
            (run / "game.log").write_text("DEBUG_CONTROL capture ok png=screenshots/a.png "
                                          "report=screenshots/a.txt\n")
            Image.new("RGB", (3840, 2160), "indigo").save(run / "screenshots/a.png")
            (run / "screenshots/a.txt").write_text(
                "image.path=screenshots/a.png\nworld.seed=1448040515\nrender.debug_mode=final\n"
                "render.coverage.target_missing_sections=12\n"
                "render.coverage.live_missing=0\nrender.coverage.far_missing=0\n"
                "render.coverage.live_duplicates=0\nrender.coverage.main_target_lod_missing_sections=0\n"
                "render.coverage.shadow_target_lod_missing_sections=0\n"
                "render.coverage.monument_missing=0\ncapture.frame_id=5\nplayer.position=0,1232,0\n"
                "camera.position=0,1233,0\ncamera.target=1,1233,0\ncamera.fov_y_degrees=90\n"
                f"weather.cloud_genus=None\nworld.day_time=0.4\ncamera.inside_solid={inside}\n")

        inspect = ex.inspect_run

        def after_capture(run, tags, count):
            self.assertEqual(gpu_queue.snapshot()["jobs"], [])
            with self.lock.open("ab") as other:
                fcntl.flock(other, fcntl.LOCK_EX | fcntl.LOCK_NB)
            # Older binaries omit screenshot timings. Never infer them from the batch.
            _, old = inspect(run, tags, count)
            self.assertFalse(set(ex.CAPTURE_TIMINGS) & old[0].keys())
            with (run / "screenshots/a.txt").open("a") as report:
                report.write("capture.render_ms=12.000\ncapture.readback_ms=2.250\n"
                             "capture.encode_ms=205.750\ncapture.write_ms=0.000\n")
            return inspect(run, tags, count)

        args = ["exhibit.py", "capture", "stills/dock", "--binary", __file__, "--work", str(self.work)]
        folder = self.work / "stills/dock"
        inside = "false"
        with (patch("sys.argv", args), patch.object(ex.subprocess, "run", side_effect=fake_runner) as runner,
              patch.object(ex, "inspect_run", side_effect=after_capture)):
            ex.main()
            before = ex.digest(folder / "take.json")
            take = json.loads((folder / "take.json").read_text())
            self.assertEqual(take["vram_free_mib"], 4096)
            self.assertEqual(take["gpu_wait_ms"], float(runner.call_args.kwargs["env"]["CUBE_GPU_WAIT_MS"]))
            for key in ("gpu_wait_ms", "run_ms", "postprocess_ms"):
                self.assertGreaterEqual(take[key], 0)
            record = take["records"][0]
            self.assertEqual(record["render.coverage.target_missing_sections"], "12")
            self.assertNotIn("capture.prepare_ms", record)
            self.assertEqual([record[key] for key in ex.CAPTURE_TIMINGS[1:]], [12, 2.25, 205.75, 0])
            ex.main()
            self.assertEqual(runner.call_count, 1)
            self.vram.assert_called_once()
            inside = "true"
            args.append("--retake")
            with self.assertRaisesRegex(ValueError, "invalid frame"):
                ex.main()
            self.assertEqual(ex.digest(folder / "take.json"), before)
            ex.verify_take(folder, ex.plan()["stills/dock"], ex.digest(Path(__file__)))
            preview = folder / "a54@1280.webp"
            preview.write_bytes(b"truncated")
            with self.assertRaisesRegex(ValueError, "bad media digest"):
                ex.verify_take(folder, ex.plan()["stills/dock"])
            preview.unlink()
            with self.assertRaisesRegex(ValueError, "missing media, use --retake"):
                ex.verify_take(folder, ex.plan()["stills/dock"])

    def test_capture_refuses_nested_lease_and_inherited_flock(self):
        args = ["exhibit.py", "capture", "films/canyon", "--binary", __file__, "--work", str(self.work)]
        with patch("sys.argv", args), patch.object(ex.subprocess, "run") as runner:
            with patch.dict(os.environ, CUBE_GPU_LEASE="exclusive"), self.assertRaisesRegex(ValueError, "嵌套"):
                ex.main()
            with self.lock.open("ab") as owner:
                os.set_inheritable(owner.fileno(), True)
                fcntl.flock(owner, fcntl.LOCK_EX)
                with self.assertRaisesRegex(ValueError, "flock"):
                    ex.main()
            runner.assert_not_called()
            self.vram.assert_not_called()

    def test_video_encoding_runs_after_release(self):
        def run(cmd, **kwargs):
            run = Path(cmd[cmd.index("--run-dir") + 1])
            run.mkdir()
            (run / "scene.dsl").write_bytes(scene.read_bytes())

        def encode(*args):
            self.assertEqual(gpu_queue.snapshot()["jobs"], [])
            with self.lock.open("ab") as other:
                fcntl.flock(other, fcntl.LOCK_EX | fcntl.LOCK_NB)
            raise RuntimeError("interrupted encode")

        job = ex.plan()["films/canyon"]
        scene = job[0]
        with (patch.object(ex.subprocess, "run", side_effect=run),
              patch.object(ex, "inspect_run", return_value=([], [])),
              patch.object(ex, "encode_video", side_effect=encode),
              self.assertRaisesRegex(RuntimeError, "interrupted encode")):
            ex.record(self.work, job, scene, ex.digest(scene), self.work)
        self.assertFalse((self.work / "take.json").exists())

    def test_video_checkpoint(self):
        scene = self.work / "caves.dsl"
        scene.write_text("repeat 2 {\n    screenshot\n}\n")
        frames = [self.work / name for name in ("lake.png", "next.png")]
        for image, color in zip(frames, ("salmon", "indigo")):
            Image.new("RGB", (640, 360), color).save(image)
        video = self.work / "caves.webm"
        ex.encode_video(frames, 20, video)
        job = scene, [], 2, 20
        files = {path.name: ex.digest(path) for path in (frames[0], video)}
        coverage = dict.fromkeys((*ex.VISIBLE_COVERAGE, ex.GLOBAL_MISSING), "0")
        records = [dict(coverage, png_sha256=ex.digest(path)) for path in frames]
        info = dict(engine="0" * 64, dsl=ex.digest(scene), files=files, records=records, fps=20)
        (self.work / "take.json").write_text(json.dumps(info))
        self.assertEqual(ex.verify_take(self.work, job), info["engine"])
        with self.assertRaisesRegex(ValueError, "different binary"):
            ex.verify_take(self.work, job, "1" * 64)
        field = "render.coverage.main_target_lod_missing_sections"
        records[-1][field] = "1"
        (self.work / "take.json").write_text(json.dumps(info))
        with self.assertRaisesRegex(ValueError, field):
            ex.verify_take(self.work, job)
        records[-1][field] = "0"
        (self.work / "take.json").write_text(json.dumps(info))
        with self.assertRaisesRegex(ValueError, "video mismatch"):
            ex.probe(video, 3, 20)
        video.write_bytes(b"truncated")
        with self.assertRaisesRegex(ValueError, "bad media digest"):
            ex.verify_take(self.work, job)
        scene.write_text("exit 0\n")
        with self.assertRaisesRegex(ValueError, "plan changed"):
            ex.verify_take(self.work, job)


if __name__ == "__main__":
    unittest.main()
