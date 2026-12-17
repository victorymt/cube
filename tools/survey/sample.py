"""Sample engine-verified Homeworld grids through the built-in terrain probe."""
import csv
from contextlib import contextmanager
import math
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
DRIVER = ('sh', 'tools/probe/probe.sh')
FACE_SIZE = 262144
DEFAULT_SEED = 1448040515
FIELDS = ('seed du dv face u v elevation grade slope wetness area watershed landform '
          'surface_water ocean_depth ice_depth ground lower_mask shaft_mask layers section '
          'x y z sea_level water_level').split()


def build_probe() -> Path:
    """Link once per scan. The caller can fingerprint this exact executable."""
    process = subprocess.run([*DRIVER, 'build', '@terrain'], cwd=ROOT, check=True,
                             stdout=subprocess.PIPE, text=True)
    return Path(process.stdout.splitlines()[-1])


def read_grid(path: Path) -> list[dict]:
    try:
        with path.open(encoding='utf-8', newline='') as stream:
            reader = csv.DictReader(stream, strict=True)
            if reader.fieldnames != FIELDS:
                raise ValueError(f'{path}: unexpected survey CSV header')
            rows = list(reader)
    except csv.Error as error:
        raise ValueError(f'{path}: malformed survey CSV') from error
    if any(None in row or None in row.values() for row in rows):
        raise ValueError(f'{path}: wrong field count in survey CSV')
    return rows


def _check_request(seed, face, u, v, radius, step):
    for name, value, low, high in (
        ('seed', seed, 0, 0xffffffff), ('face', face, 0, 5),
        ('u', u, 0, FACE_SIZE-1), ('v', v, 0, FACE_SIZE-1),
        ('radius', radius, 1, 96), ('step', step, 1, 65535),
    ):
        if type(value) is not int or not low <= value <= high:
            raise ValueError(f'{name} must be an integer in {low}..{high}')
    if radius*step > FACE_SIZE//2:
        raise ValueError('radius * step exceeds half a cube face')


def validate_grid(grid: list[dict], seed: int, face: int, u: int, v: int,
                  radius: int, step: int, *, coarse: bool = False) -> None:
    """Check a single-seed grid, including restored samples from a previous scan."""
    _check_request(seed, face, u, v, radius, step)
    side = radius*2 + 1
    if len(grid) != side*side:
        raise ValueError(f'expected {side*side} samples, got {len(grid)}')
    for i, row in enumerate(grid):
        du, dv = (i % side - radius)*step, (i // side - radius)*step
        if (int(row['seed']), int(row['du']), int(row['dv'])) != (seed or DEFAULT_SEED, du, dv):
            raise ValueError(f'wrong seed or grid order at {du}, {dv}')
        f, a, b = int(row['face']), int(row['u']), int(row['v'])
        if not (0 <= f < 6 and 0 <= a < FACE_SIZE and 0 <= b < FACE_SIZE):
            raise ValueError(f'invalid engine address at {du}, {dv}')
        if not du and not dv and (f, a, b) != (face, u, v):
            raise ValueError('centre column disagrees with the requested scene')
        if bool(row['section']) != (dv == 0 and not coarse):
            raise ValueError(f'unexpected section coverage at {du}, {dv}')
        wet = row['surface_water']
        if wet not in ('0', '1') or bool(row['water_level']) != (wet == '1'):
            raise ValueError(f'inconsistent surface water at {du}, {dv}')
        for key in ('watershed', 'ocean_depth', 'ice_depth', 'lower_mask', 'shaft_mask'):
            if int(row[key]) < 0:
                raise ValueError(f'negative {key} at {du}, {dv}')
        for key in ('elevation', 'grade', 'slope', 'wetness', 'area', 'x', 'y', 'z',
                    'sea_level', 'water_level'):
            if key == 'water_level' and not row[key]:
                continue
            if not math.isfinite(float(row[key])):
                raise ValueError(f'nonfinite {key} at {du}, {dv}')


@contextmanager
def _scene_at(scene: Path, text: str):
    """Use the final path in the probe's location proof. Restore it on failure."""
    with tempfile.TemporaryDirectory(dir=scene.parent) as tmp:
        anchor = Path(tmp)/scene.name
        previous = scene.read_bytes() if scene.exists() else None
        anchor.write_text(text, encoding='ascii')
        anchor.replace(scene)
        try:
            yield Path(tmp)
        except BaseException:
            if previous is None:
                scene.unlink(missing_ok=True)
            else:
                anchor.write_bytes(previous)
                anchor.replace(scene)
            raise


def sample(out: Path, seed: int, face: int, u: int, v: int,
           radius: int, step: int, *, coarse: bool = False) -> Path:
    """Run after build_probe(). Every block has its own scene and location proof."""
    _check_request(seed, face, u, v, radius, step)
    out = out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    stage = 'coarse' if coarse else 'fine'
    scene = out/'anchor.dsl'
    scene_text = f'surface address {face} {u} {v} 0 0 0\n'
    with _scene_at(scene, scene_text) as tmp:
        grid, log = tmp/'terrain.csv', tmp/'probe.log'
        env = dict(os.environ, PROBE_BODY_ID='0', TERRAIN_GRID=str(grid))
        for key in ('PROBE_ADDRESS_INDEX', 'PROBE_ALLOW_UNVERIFIED'):
            env.pop(key, None)
        command = [*DRIVER, 'run', '@terrain', '--reuse', '--scene', str(scene), '--',
                   f'--survey-{stage}', str(radius), str(step), str(seed)]
        with log.open('wb') as stream:
            result = subprocess.run(command, cwd=ROOT, env=env, stdout=stream, stderr=subprocess.STDOUT)
        proof = log.read_text(encoding='utf-8')
        if (result.returncode or f'survey: stage={stage} face_size={FACE_SIZE}\n' not in proof
                or f'terrain: seed={seed or DEFAULT_SEED} radius={radius} stride={step} cube=' not in proof
                or 'probe: derived chunk agrees with the scene (centre column)\n' not in proof
                or not proof.endswith(f'probe: finished verified against {scene}\n')):
            raise RuntimeError(f'failed to verify {scene}\n{proof}')
        validate_grid(read_grid(grid), seed, face, u, v, radius, step, coarse=coarse)
        log.replace(out/log.name)
        return grid.replace(out/grid.name)
