"""Build editable, flat-shaded Homeworld props in block units, with local ground at Z=0."""
from math import cos, sin, tau
from pathlib import Path
from random import Random

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0


def linear(hex_color):
    return tuple((int(hex_color[i:i+2], 16) / 255)**2.2 for i in (0, 2, 4)) + (1,)


class Prop:
    def __init__(self, name):
        self.name = name
        self.vertices = []
        self.faces = []
        self.colors = []
        self.rng = Random(name)

    def face(self, indices, color):
        self.faces.append(indices)
        self.colors.append(color)

    def loft(self, rings, palette, cap=None):
        n = len(rings[0])
        first = len(self.vertices)
        for ring in rings:
            self.vertices.extend(ring)
        self.face(list(reversed(range(first, first+n))), palette[0])
        for layer in range(len(rings)-1):
            base = first + layer*n
            for j in range(n):
                a, b = base+j, base+(j+1) % n
                self.face([a, b, b+n, a+n], palette[(layer+j) % len(palette)])
        top = first + n*(len(rings)-1)
        self.face(list(range(top, top+n)), cap or palette[-1])

    def rock(self, x, y, z, rx, ry, h, palette, n=5):
        outline = [(cos(i*tau/n)*rx*self.rng.uniform(.8, 1.1),
                    sin(i*tau/n)*ry*self.rng.uniform(.8, 1.1)) for i in range(n)]
        self.loft([[(x+u*s+dx, y+v*s, z+h*t+u*.12) for u, v in outline]
                   for s, dx, t in [(1, 0, -.22), (.96, 0, .54), (.64, rx*.12, 1)]], palette)

    def limb(self, start, end, width, tip, palette, cap=None, n=4):
        axis = (Vector(end)-Vector(start)).normalized()
        right = axis.orthogonal().normalized()
        front = axis.cross(right)
        self.loft([[Vector(center)+r*(right*cos(a*tau/n+.785)+front*sin(a*tau/n+.785))
                    for a in range(n)] for center, r in [(start,width),(end,tip)]], palette, cap)

    def finish(self, index):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.vertices, [], self.faces)
        assert not mesh.validate()
        for c in dict.fromkeys(self.colors):
            mat = bpy.data.materials.get(c) or bpy.data.materials.new(c)
            mat.diffuse_color = linear(c)
            mat.use_nodes = True
            mat.node_tree.nodes.get("Principled BSDF").inputs["Base Color"].default_value = linear(c)
            mesh.materials.append(mat)
        for poly, c in zip(mesh.polygons, self.colors):
            poly.material_index = mesh.materials.find(c)
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.collection.objects.link(obj)
        obj.location = ((index % 5)*2.7, (index//5)*2.5, 0)


STONE = ['676269', '827e78', '99938c', '777579', 'aba398']
BARK = ['4a3028', '744833', '613c2c', '8b593b']
MOSS = ['455b31', '5b7835', '789142', '90a74e']
LEAVES = ['284b37', '39693b', '528536', '759840']


def build(prop, kind, variant):
    rng = prop.rng
    if kind == 'rock':
        prop.rock(0, 0, 0, .46, .35, .29+.13*variant, STONE, 5+variant%3)
    if kind == 'scree':
        for i in range(3):
            a = i*tau/3
            prop.rock(.23*cos(a), .21*sin(a), 0, .19-.03*i, .14, .13-.02*i, STONE, 4)
    if kind == 'stump':
        prop.limb((0,0,-.09), (.03,0,.44), .39, .29, BARK, 'd19a56', 6)
        prop.limb((.03,0,.44), (.03,0,.46), .18, .18, BARK, 'a47142', 6)
        prop.limb((.16,0,.16), (.38,0,.39), .12, .09, BARK, 'd7a255')
    if kind == 'log':
        prop.limb((-.84,0,.2), (.86,.02,.22), .28, .24, BARK, 'cd995d', 6)
        prop.limb((-.23,0,.3), (-.43,.14,.56), .11, .065, BARK, 'd7ae70')
        prop.rock(.34,0,.4,.32,.13,.08,MOSS)
    if kind == 'root':
        prop.limb((-.53,0,.24), (.03,.04,.08), .23, .16, BARK)
        for s in [-1, 1]:
            prop.limb((0,.04,.09), (.48,s*.24,-.035), .14, .055, BARK)
    if kind == 'branch':
        prop.limb((-.42,-.16,.02), (.43,.12,.04), .065, .035, BARK)
        prop.limb((0,0,.02), (.24,-.22,.02), .045, .02, BARK)
    if kind in ('shrub','moss'):
        for i in range(4):
            a = i*2.4
            h = (.54-.08*i) if kind == 'shrub' else .08
            prop.rock(.22*cos(a), .22*sin(a), 0, .27, .235, h,
                      LEAVES if kind == 'shrub' else MOSS, 4)
    if kind == 'mushrooms':
        for x,y,h in [(0,.1,.24), (-.21,-.14,.13), (.23,-.08,.17)]:
            prop.limb((x,y,-.025), (x,y,h), .29*h, .23*h, ['dfbf89','ffe1ac'])
            prop.rock(x,y,h,.84*h,.82*h,.52*h,['8d3926','bd4826','dc6b2f','f7a349'])
    if kind == 'fern':
        for i in range(7):
            a = i*tau/7
            tip = (.42*cos(a),.42*sin(a),rng.uniform(.16,.48))
            bend = (.22*cos(a),.22*sin(a),tip[2]+.055)
            prop.limb((0,0,-.03), bend, .026, .075, LEAVES, n=3)
            prop.limb(bend, tip, .075, .01, LEAVES[1:]+['a8bf4d'], n=3)


for index, kind in enumerate(['rock','scree','stump','log','root','branch','shrub','moss','mushrooms','fern']):
    prop = Prop(f'{kind}_0')
    build(prop, kind, 0)
    prop.finish(index)

bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'nature.blend'), compress=True)
# Keep the editable sheet spaced out. Runtime prototypes share their local pivot.
for obj in bpy.context.scene.objects:
    obj.location = (0,0,0)
bpy.context.view_layer.update()
bpy.ops.export_scene.gltf(filepath=str(ROOT/'nature.glb'), export_format='GLB',
                          export_animations=False, export_yup=True, export_normals=False)
