"""Check the resident debug-view scripts and capture contracts without a GPU."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.devkit import dsl
from tools.devkit.view_scenes import LIMITS, MODES, NEARBY, SCENES, STARTUP, SUPPORTED, options, script, verify


class ViewSceneTests(unittest.TestCase):
    def test_options(self):
        for scene, fov in SCENES.items():
            self.assertEqual(options({'scene': scene}), dict(scene=scene, fov=fov, mode='final',
                                                             exposure=0, fog=0, light=1))
        for key, (low, high, _) in LIMITS.items():
            for value in (low, high):
                self.assertEqual(options({'scene': 'ring', key: value})[key], value)
            for value in (low - .01, high + .01, False, True, float('inf'), float('nan'),
                          10 ** 1000, '1', '1\nexit 0', None, [], {}):
                with self.assertRaises(ValueError):
                    options({'scene': 'ring', key: value})
        for payload in ([], None, {}, {'scene': []}, {'scene': 'ring\nscreenshot'},
                        {'scene': 'ring', 'mode': 'clay\nexit 0'}, {'scene': 'ring', 'mode': []},
                        {'scene': 'ring', 'path': 'x'}):
            with self.assertRaises(ValueError):
                options(payload)

    def test_scripts(self):
        with tempfile.TemporaryDirectory() as tmp:
            checker = Path(tmp) / 'check'
            dsl.build_checker(checker)
            names = dsl.catalog()
            self.assertFalse(list(dsl.diagnostics(checker, STARTUP.encode(), names)))
            for scene in SCENES:
                for mode in SUPPORTED[scene]:
                    for previous in (None, *SCENES):
                        commands = script({'scene': scene, 'mode': mode}, previous)
                        self.assertEqual('photo on\n' in commands, previous != scene)
                        self.assertEqual('photo move ' in commands, scene == 'canyon' and previous != scene)
                        self.assertEqual('!ecology.catchup_pending' in commands, previous != scene)
                        self.assertTrue(commands.endswith('screenshot\nwait frames 1\n'))
                        self.assertEqual(commands.count('screenshot'), 1)
                        self.assertEqual('render.coverage.landscape_pending == 0' in commands,
                                         mode in ('final', 'clay', 'shadow'))
                        for line in ('photo light 1', 'photo fog 0', 'photo exposure 0',
                                     f'photo fov {SCENES[scene]}', f'render debug {mode}'):
                            self.assertIn(line, commands.splitlines())
                        block = ('repeat 1 {\n' + commands + '}\n').encode()
                        self.assertLess(len(block), 4000)
                        self.assertLess(max(map(len, block.splitlines())), 500)
                        self.assertEqual(list(dsl.diagnostics(checker, block, names)), [])

    def test_ranges(self):
        self.assertEqual(NEARBY, {'ring': 'hall', 'canyon': 'cliff'})
        self.assertEqual(set(SCENES), {*NEARBY, *NEARBY.values(), 'forest'})
        for scene in SCENES:
            allowed = ('final', 'clay', 'shadow') if scene in NEARBY else MODES
            self.assertEqual(SUPPORTED[scene], allowed)
            for mode in set(MODES) - set(allowed):
                with self.assertRaisesRegex(ValueError, NEARBY[scene]):
                    script({'scene': scene, 'mode': mode}, None)

    def test_capture(self):
        settings = options({'scene': 'forest', 'mode': 'clay', 'exposure': -0.5})
        report = {'world.seed': '1448040515', 'world.dimension': 'home', 'world.day_time': '0.405000',
                  'camera.photo': 'true', 'camera.inside_solid': 'false', 'weather.phenomenon': 'Clear',
                  'camera.position': '310332.5,160.55,166402.5', 'camera.target': '311008,273,167164',
                  'camera.fov_y_degrees': '78', 'camera.light': '1', 'camera.fog': '0', 'camera.exposure': '-0.5',
                  'capture.simulation_tick': '1911', 'chunks.simulation_tick': '1911',
                  'render.debug_mode': 'clay', 'render.coverage.far_patches': '501'}
        for key in ('live_pending', 'live_duplicates', 'live_missing', 'far_pending', 'far_missing',
                    'monument_missing', 'target_missing_sections', 'landscape_pending'):
            report['render.coverage.' + key] = '0'
        verify(settings, report)
        for key in report:
            with self.assertRaises(RuntimeError, msg=key):
                verify(settings, {k: v for k, v in report.items() if k != key})
        for key, value in (('render.coverage.far_patches', '0'), ('render.coverage.far_pending', '3'),
                           ('render.coverage.landscape_pending', '1'),
                           ('camera.position', 'nan,1,2'), ('camera.target', '1,2,3'), ('camera.fov_y_degrees', '88'),
                           ('camera.exposure', '0'), ('chunks.simulation_tick', '1910')):
            with self.assertRaises(RuntimeError, msg=key):
                verify(settings, {**report, key: value})
        report.update({'render.debug_mode': 'albedo', 'render.coverage.far_patches': '0',
                       'render.coverage.landscape_pending': '1'})
        verify({**settings, 'mode': 'albedo'}, report)


if __name__ == '__main__':
    unittest.main()
