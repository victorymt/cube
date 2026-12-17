"""Capture and package the six-stop Motherworld exhibit with the game DSL."""
import argparse
import base64
from contextlib import contextmanager
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from time import monotonic

import numpy as np
from PIL import Image


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
if not __package__:
    sys.path.insert(0, str(ROOT))
SITES = json.loads((HERE / "sites.json").read_text())
ALTITUDES = {key: height for site in SITES for key, _, height in site["shots"]}
SECONDS = {site["clip"]: site["seconds"] for site in SITES}
COVERS = {"ring": ("peak", 13), "islands": ("skylands", 62), "caves": ("lake", 0)}
WIDTHS = (112, 160, 224, 320, 448, 640, 896, 1280, 1920)
RESOLUTION = "3840x2160"
OUTPUT = "voxelcraft-motherworld-aa.html"
CAPTURE_TIMINGS = ("capture.prepare_ms", "capture.render_ms", "capture.readback_ms",
                   "capture.encode_ms", "capture.write_ms")
# This counter includes terrain outside the view. Record it separately.
GLOBAL_MISSING = "render.coverage.target_missing_sections"
VISIBLE_COVERAGE = tuple("render.coverage." + field for field in (
    "live_missing", "live_duplicates", "far_missing", "monument_missing",
    "main_target_lod_missing_sections", "shadow_target_lod_missing_sections"))
LINEAR = np.arange(256, dtype=np.float32) / 255.0
LINEAR = np.where(LINEAR <= .04045, LINEAR / 12.92, ((LINEAR + .055) / 1.055) ** 2.4)


def check(ok, *context):
    if not ok:
        raise ValueError(" ".join(map(str, context)))


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def plan():
    jobs = {}
    photos = []
    for scene in sorted((HERE / "stills").glob("*.dsl")):
        text = scene.read_text()
        tags = re.findall(r"^# ([a-z]+\d+)\nscreenshot$", text, re.M)
        check(tags and len(tags) == text.splitlines().count("screenshot"), "shot labels", scene)
        photos.extend(tags)
        jobs[f"stills/{scene.stem}"] = (scene, tags, len(tags), 0)
    check(sorted(photos) == sorted(ALTITUDES), "photo inventory")
    for name, seconds in SECONDS.items():
        scene = HERE / "films" / f"{name}.dsl"
        count, = re.findall(r"^repeat (\d+) \{$", scene.read_text(), re.M)
        frames = int(count)
        fps = round(frames / seconds)
        check(frames == round(seconds * fps), "duration", name)
        jobs[f"films/{name}"] = (scene, [], frames, fps)
    return jobs


def fields(path):
    return dict(row.split("=", 1) for row in path.read_text().splitlines() if "=" in row)


def check_coverage(report, image):
    total = report.get(GLOBAL_MISSING)
    check(isinstance(total, str) and total.isdecimal(), "invalid counter", GLOBAL_MISSING, image)
    for field in VISIBLE_COVERAGE:
        check(report.get(field) == "0", "incomplete coverage", field, image)


def inspect_run(run, tags, count):
    manifest = fields(run / "manifest.txt")
    check(manifest["ok"] == "true" and manifest["resolution"] == manifest["framebuffer"] == RESOLUTION,
          "capture failed or framebuffer mismatch", run)
    # Use the engine's capture order even when a wall clock changes mid-shot.
    pairs = re.findall(r"^DEBUG_CONTROL capture ok png=screenshots/([\w.-]+\.png) "
                       r"report=screenshots/([\w.-]+\.txt)$", (run / "game.log").read_text(), re.M)
    check(len(pairs) == int(manifest["capture_count"]) == int(manifest["report_count"]) == count,
          "incomplete take", run)
    images, records = [], []
    for i, (png, txt) in enumerate(pairs):
        image = run / "screenshots" / png
        state = fields(image.with_name(txt))
        check(image.with_suffix(".txt").name == txt and state["image.path"] == f"screenshots/{png}",
              "image/report mismatch", png)
        check(state["world.seed"] == "1448040515" and state["camera.inside_solid"] == "false"
              and state["render.debug_mode"] == "final", "invalid frame", png)
        check_coverage(state, png)
        if tags:
            check(abs(float(state["player.position"].split(",")[1]) - ALTITUDES[tags[i]]) < 1,
                  "caption altitude changed", tags[i])
        else:
            check(state["ship.waits"] == state["ship.contacts"] == "0", "flight interrupted", png)
        with Image.open(image) as im:
            check(im.format == "PNG" and im.size == (3840, 2160), "unexpected PNG", image)
        record = {key: state[key] for key in (
            "camera.position", "camera.target", "camera.fov_y_degrees", "world.day_time",
            "weather.cloud_genus", GLOBAL_MISSING, *VISIBLE_COVERAGE)}
        for key in CAPTURE_TIMINGS:
            if key in state:
                value = float(state[key])
                check(0 <= value < float("inf"), "invalid timing", key, png)
                record[key] = value
        record.update(frame=int(state["capture.frame_id"]), png_sha256=digest(image))
        check(not records or record["frame"] > records[-1]["frame"], "frame order", png)
        records.append(record)
        images.append(image)
    check(len({r["png_sha256"] for r in records}) == count, "duplicate frames", run)
    return images, records


def planes(image):
    return [Image.fromarray(LINEAR[np.asarray(channel)]) for channel in image.convert("RGB").split()]


def resize(channels, width):
    # Average in linear light before converting to sRGB.
    bands = []
    for channel in channels:
        small = channel.resize((width, width * 9 // 16), Image.Resampling.LANCZOS)
        x = np.asarray(small).clip(0, 1)
        srgb = np.where(x <= .0031308, 12.92 * x, 1.055 * x ** (1 / 2.4) - .055)
        bands.append(Image.fromarray((srgb * 255 + .5).astype(np.uint8)))
    return Image.merge("RGB", bands)


def webp(image, quality, method=5):
    buf = io.BytesIO()
    image.save(buf, format="WEBP", method=method, quality=quality)
    return buf.getvalue()


def photo_levels(image):
    # Keep the 720p variant independent of the lossy 1080p checkpoint.
    channels = planes(image)
    return resize(channels, 1920), webp(resize(channels, 1280), 97)


def encode_video(images, fps, output):
    # Filter before subsampling chroma. Explicit matrix and range avoid a
    # brightness change between the full-range PNG and the VP9 player.
    vf = ("format=gbrp,zscale=w=1280:h=720:filter=spline36:matrixin=gbr:rangein=full:"
          "matrix=709:range=limited,format=yuv420p,"
          "setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709")
    cmd = ["ffmpeg", "-loglevel", "error", "-xerror", "-threads", "1", "-filter_threads", "2",
           "-f", "image2pipe", "-framerate", str(fps), "-c:v", "png", "-i", "-", "-an",
           "-vf", vf, "-c:v", "libvpx-vp9", "-threads", "3", "-row-mt", "1", "-deadline", "good",
           "-cpu-used", "3", "-g", str(2 * fps), "-b:v", "0", "-crf", "21", "-colorspace", "bt709",
           "-color_trc", "bt709", "-color_primaries", "bt709", "-color_range", "tv", "-n", output]
    with subprocess.Popen(cmd, stdin=subprocess.PIPE) as encoder:
        for image in images:
            encoder.stdin.write(image.read_bytes())
    check(encoder.returncode == 0, "encoding failed", output)


def probe(path, frames, fps):
    info = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-threads", "1", "-count_frames", "-of", "json", "-show_entries",
        "stream=codec_name,pix_fmt,color_space,width,height,nb_read_frames,avg_frame_rate:format=duration",
        path]))
    stream, = info["streams"]
    check(stream["codec_name"] == "vp9" and stream["pix_fmt"] == "yuv420p"
          and stream["color_space"] == "bt709" and (stream["width"], stream["height"]) == (1280, 720)
          and int(stream["nb_read_frames"]) == frames and stream["avg_frame_rate"] == f"{fps}/1"
          and float(info["format"]["duration"]) == frames / fps, "video mismatch", path)


def outputs(scene, tags):
    if tags:
        return [f"{key}{suffix}.webp" for key in tags for suffix in ("", "@1280")]
    names = [f"{scene.stem}.webm"]
    if scene.stem in COVERS:
        names.append(COVERS[scene.stem][0] + ".png")
    return names


def verify_take(folder, job, engine=None):
    scene, tags, count, fps = job
    meta = json.loads((folder / "take.json").read_text())
    check(re.fullmatch("[0-9a-f]{64}", meta["engine"]) and engine in (None, meta["engine"]),
          "different binary, choose a fresh --work directory", folder)
    check(meta["dsl"] == digest(scene) and len(meta["records"]) == count and meta["fps"] == fps,
          "recording plan changed, use --retake", folder)
    for index, record in enumerate(meta["records"]):
        check_coverage(record, f"{folder} frame {index}, use --retake")
    for name in outputs(scene, tags):
        check(name in meta["files"] and (folder / name).is_file(), "missing media, use --retake", name)
        check(digest(folder / name) == meta["files"][name], "bad media digest", name)
    if fps:
        probe(folder / f"{scene.stem}.webm", count, fps)
        if scene.stem in COVERS:
            key, frame = COVERS[scene.stem]
            check(meta["files"][key + ".png"] == meta["records"][frame]["png_sha256"],
                  "cover frame mismatch", key)
    return meta["engine"]


@contextmanager
def staging(folder):
    folder.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix="capture-", dir=folder))
    try:
        yield stage
    except BaseException:
        print("kept failed capture", stage)
        raise
    else:
        shutil.rmtree(stage)


def record(folder, job, binary, engine, cache):
    # The offline commands do not need Linux GPU scheduling.
    from tools.devkit import gpu_queue

    scene, tags, count, fps = job
    with staging(folder) as stage:
        run = stage / "run"
        with gpu_queue.large_capture(f"exhibit-{scene.parent.name}-{scene.stem}") as lease:
            env = dict(os.environ, XDG_CACHE_HOME=str(cache), CUBE_GPU_LEASE="exclusive",
                       CUBE_GPU_WAIT_MS=str(lease.wait_ms))
            started = monotonic()
            subprocess.run([ROOT / "scripts/run-scene.sh", "--scene-file", scene, "--binary", binary,
                            "--resolution", RESOLUTION, "--timeout", "1200", "--no-trace", "--run-dir", run],
                           env=env, pass_fds=lease.fds, check=True)
            run_ms = round((monotonic() - started) * 1000, 3)
        started = monotonic()
        check(digest(binary) == engine and digest(run / "scene.dsl") == digest(scene), "inputs changed")
        images, records = inspect_run(run, tags, count)
        if fps:
            encode_video(images, fps, stage / f"{scene.stem}.webm")
            if scene.stem in COVERS:
                key, frame = COVERS[scene.stem]
                shutil.copyfile(images[frame], stage / f"{key}.png")
        else:
            for key, png in zip(tags, images):
                with Image.open(png) as image:
                    master, direct = photo_levels(image)
                    (stage / f"{key}.webp").write_bytes(webp(master, 95, 6))
                    (stage / f"{key}@1280.webp").write_bytes(direct)
        files = {name: digest(stage / name) for name in outputs(scene, tags)}
        info = dict(engine=engine, dsl=digest(scene), fps=fps, files=files, records=records,
                    gpu_wait_ms=lease.wait_ms, vram_free_mib=lease.vram_free_mib, run_ms=run_ms,
                    postprocess_ms=round((monotonic() - started) * 1000, 3))
        (stage / "take.json").write_text(json.dumps(info, indent=2) + "\n")
        verify_take(stage, job, engine)
        # Publish the checkpoint last. A half-written batch cannot be resumed.
        for name in [*files, "take.json"]:
            (stage / name).replace(folder / name)


def collect(work, jobs):
    media = {}
    engine = None
    for name, job in jobs.items():
        folder = work / name
        engine = verify_take(folder, job, engine)
        for filename in outputs(*job[:2]):
            path = folder / filename
            check(path.stem not in media, "duplicate asset", filename)
            media[path.stem] = path
    return media, engine


def assets(media, levels):
    for key, sizes in levels.items():
        with Image.open(media[key]) as image:
            if key not in ALTITUDES:
                master, direct = photo_levels(image)
                data = webp(master, 95)
            else:
                check(image.format == "WEBP" and image.size == (1920, 1080), "bad still", key)
                master, data = image, media[key].read_bytes()
                direct = media[f"{key}@1280"].read_bytes()
                with Image.open(io.BytesIO(direct)) as preview:
                    check(preview.format == "WEBP" and preview.size == (1280, 720), "bad 720p still", key)
            channels = planes(master)
        for width, variant in sizes[:-1]:
            encoded = direct if width == 1280 else webp(resize(channels, width), 89 if width < 640 else 92)
            yield variant, "image/webp", encoded
        yield key, "image/webp", data
    for key in SECONDS:
        yield key, "video/webm", media[key].read_bytes()


def assemble(media):
    """Emit catalog entries one by one to keep only one film in memory."""
    covers = [key for key, _ in COVERS.values()]
    levels = {key: [[w, f"{key}@{w}"] for w in WIDTHS[:-1]] + [[WIDTHS[-1], key]]
              for key in [*ALTITUDES, *covers]}
    prefix, suffix = (HERE / "index.tpl").read_bytes().split(b"@@CATALOG@@")
    catalog = json.dumps(dict(places=SITES, levels=levels), ensure_ascii=False, separators=(",", ":"))
    yield prefix + catalog[:-1].replace("<", "\\u003c").encode() + b',"assets":{'
    for index, (key, mime, data) in enumerate(assets(media, levels)):
        check(re.fullmatch(r"[a-z0-9@]+", key), "invalid asset name", key)
        yield (b"," if index else b"") + f'"{key}":["{mime}","'.encode()
        yield base64.b64encode(data)
        yield b'"]'
    yield b"}}" + suffix


def main():
    jobs = plan()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["list", "capture", "pack", "verify"])
    parser.add_argument("takes", nargs="*", help="capture selected groups, e.g. stills/canyon films/canyon")
    parser.add_argument("--work", type=Path, default=ROOT / "build/exhibit")
    parser.add_argument("--binary", type=Path, default=ROOT / "build/normal/voxelcraft")
    parser.add_argument("--retake", action="store_true", help="replace the named takes after success")
    args = parser.parse_args()
    work = args.work.resolve()
    if (args.takes or args.retake) and args.action != "capture":
        parser.error("only capture supports takes or --retake")
    if args.action == "list":
        for name, (_, tags, count, fps) in jobs.items():
            print(name, f"{count} frames at {fps} fps" if fps else " ".join(tags))
    elif args.action == "capture":
        if set(args.takes) - jobs.keys() or (args.retake and not args.takes):
            parser.error("specify groups from 'list' for a retake")
        binary = args.binary.resolve()
        engine = digest(binary)
        cache = work / "cache" / engine
        cache.mkdir(parents=True, exist_ok=True)
        for name in args.takes or jobs:
            folder = work / name
            if (folder / "take.json").exists() and not args.retake:
                verify_take(folder, jobs[name], engine)
                print("reused", name)
            else:
                record(folder, jobs[name], binary, engine, cache)
    else:
        media, engine = collect(work, jobs)
        package = work / OUTPUT
        checksum = hashlib.sha256()
        if args.action == "pack":
            with tempfile.TemporaryDirectory(dir=work) as scratch:
                temporary = Path(scratch) / OUTPUT
                with temporary.open("wb") as out:
                    for chunk in assemble(media):
                        out.write(chunk)
                        checksum.update(chunk)
                check(digest(temporary) == checksum.hexdigest(), "write failed")
                temporary.replace(package)
        else:
            for chunk in assemble(media):
                checksum.update(chunk)
            check(digest(package) == checksum.hexdigest(), "package mismatch", package)
        print(package, checksum.hexdigest(), "engine", engine)


if __name__ == "__main__":
    main()
