"""Blender background build. One block per metre, sails turn about local -Y."""
from math import cos, sin, tau
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
from build_nature import Prop

wood = ['533326', '784634', '683a2a']
slate = ['233a44', '305260', '294451']
plaster = ['f8e4bd', 'ead5b0', 'f3dcb6']
stone = ['777171', '9a9186', '766c64', 'b6a797']
red = ['c24728', '9d341c', 'ae381f']
gold = ['efa23b', 'ffcb65']


def drum(prop, levels, colors, n=12):
    prop.loft([[(r*cos((i+.5)*tau/n), r*sin((i+.5)*tau/n), h)
                for i in range(n)] for h, r in levels], colors)


def plank(prop, pos, size, colors, turn):
    prop.loft([[turn @ (Vector(pos) + Vector((x*size[0], y*size[1], z*size[2]))*.5)
                for x, y in [(-1,-1), (1,-1), (1,1), (-1,1)]] for z in (-1,1)], colors)


tower = Prop('tower')
drum(tower, [(-1.6, 2.57), (.48, 2.57), (.76, 2.36)], stone)
drum(tower, [(.74, 2.36), (6.6, 1.82)], plaster)
drum(tower, [(6.57, 1.94), (9.1, 1.94)], red)
for h, r in [(.78, 2.42), (3.5, 2.20), (6.48, 2.65), (6.67, 2.01), (9.08, 2.25)]:
    drum(tower, [(h-.12,r), (h+.08,r)], wood)
for h, r, top, tip in [(9.15,2.4,9.94,1.44), (9.94,1.59,10.6,.95), (10.6,1.08,11.88,.09)]:
    drum(tower, [(h,r), (top,tip)], slate)
drum(tower, [(11.75,.16), (12.55,.06)], gold, 8)
plank(tower, (.55,0,12.28), (1.06,.07,.41), red, Matrix.Identity(3))
for i in range(12):
    a = Matrix.Rotation(i*tau/12, 3, 'Z')
    def beam(p, q, w):
        tower.limb(a @ Vector(p), a @ Vector(q), w, w, wood)
    beam((.61,-2.29,.75), (.47,-1.76,6.45), .112)
    beam((.49,-1.84,6.62), (.49,-1.84,9.05), .112)
    beam((-.53,-1.84,6.66), (.49,-1.84,9.05), .09)
    beam((0,-1.93,5.15), (0,-2.49,6.45), .125)
    beam((0,-2.49,6.5), (0,-2.49,7.33), .073)
    beam((0,-2.49,7.33), (1.245,-2.156,7.33), .073)
    if i % 3 == 0:
        for h, d in [(4.88,2.0), (1.68,2.29)]:
            door = i == 0 and h < 2
            height = 2.42 if door else 1.12
            if door:
                h, d = 1.23, 2.49
            plank(tower,(0,-d,h),(1.08,.24,height+.24),wood,a)
            plank(tower,(0,-d-.15,h),(.80,.10,height),slate,a)
            plank(tower,(0,-d-.26,h+height/2+.12),(1.29,.53,.16),red,a)
            if door:
                plank(tower,(.26,-d-.25,1.1),(.11,.15,.11),gold,a)
            else:
                for size in [(.075,.1,height), (.85,.1,.075)]:
                    plank(tower,(0,-d-.23,h),size,gold,a)
                plank(tower,(0,-d-.18,h-height/2-.1),(1.23,.43,.13),wood,a)
tower.limb((0,0,8.35), (0,-3.28,8.35), .38,.27, wood, n=8)
tower.finish(0)

rotor = Prop('rotor')
for i in range(4):
    a = Matrix.Rotation(i*tau/4, 3, 'Y')
    plank(rotor, (0,0,3.25), (.19,.21,6.5), wood, a)
    plank(rotor, (1.31,.07,4.13), (.075,.09,4.7), wood, a)
    for j in range(9):
        z = 1.8+j*.58
        plank(rotor, (.53,0,z), (1.79,.105,.084), wood, a)
        if 1 <= j < 8:
            palette = red if j in (1,6) else ['ffeec5','f6dcaa']
            plank(rotor, (.68,.068,z+.29), (1.22,.055,.56), palette,a)
    plank(rotor, (0,-.025,1.07), (.27,.24,.46), red,a)
rotor.limb((0,.16,0), (0,-.30,0), .56,.46, slate, n=10)
rotor.limb((0,-.31,0), (0,-.46,0), .35,.22, gold, n=10)
wheel = rotor.finish(0)
wheel.location = (0,-3.22,8.35)
# The editable scene previews a revolution. The game integrates wind speed.
wheel.driver_add('rotation_euler', 1).driver.expression = '-(frame-1)*2*pi/240'
bpy.context.scene.frame_end = 240
bpy.context.scene.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'windmill.blend'), compress=True)
wheel.driver_remove("rotation_euler", 1)
wheel.rotation_euler = (0, 0, 0)
bpy.context.view_layer.update()
bpy.ops.export_scene.gltf(filepath=str(ROOT/'windmill.glb'), export_format='GLB',
                          export_animations=False, export_yup=True, export_normals=False)
