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
        return obj


STONE = ['676269', '827e78', '99938c', '777579', 'aba398']
BARK = ['4a3028', '744833', '613c2c', '8b593b']
MOSS = ['455b31', '5b7835', '789142', '90a74e']
LEAVES = ['284b37', '39693b', '528536', '759840']


VARIANTS = dict(rock=6, scree=4, root=4, log=4, stump=3, shrub=5,
                fern=3, mushrooms=4, moss=3, branch=3, stack=1, shingle=1, driftwood=1,
                    shell=1, star=1, kelp=1, coral=1, vine=1, wetmoss=1)
SLATE = ['444653', '62636d', '808794', '79818c']
BIRCH = ['76533f', 'c6aa84', 'e1cba5', '9c846e']
GOLD = ['5c5c29', '807831', 'ad9c30', 'd4b340']


def build(prop, kind, v):
    rng = prop.rng
    if kind == 'rock':
        stone = SLATE if v % 2 else STONE
        h = (.29, .42, .55, .23, .68, .36)[v]
        prop.rock(0, 0, 0, .45, .36-.06*(v % 3), h, stone, 5+v%3)
        if v in (2, 4):
            prop.rock(.06, .02, h-.024, .24, .16, .07, MOSS, 4)
        if v in (1, 5):
            prop.rock(-.19, .26, 0, .23, .15, h*.53, stone, 4)
    elif kind == 'scree':
        for i in range(2+v):
            a = i*tau/(2+v)
            prop.rock(.24*cos(a), .22*sin(a), 0, .18-.024*i, .13, .13-.017*i,
                      STONE if i%2 else SLATE, 4)
    elif kind == 'stump':
        h, bark = [(.44, BARK), (.29, BIRCH), (.64, BARK)][v]
        prop.limb((0,0,-.09), (.03,0,h), .39, .29, bark, 'd19a56', 6)
        prop.limb((.03,0,h), (.03,0,h+.018), .18, .18, bark, 'a47142', 6)
        if v != 1:
            prop.limb((.16,0,h*.4), (.38,0,h*.9), .12, .09, bark, 'd7a255')
        if v:
            prop.rock(-.19,.11,h-.03,.18,.14,.084,MOSS,4)
    elif kind == 'log':
        length = .82+.1*v
        bark = BIRCH if v == 1 else BARK
        prop.limb((-length,0,.17), (length,.02,.19), .28, .24, bark, 'cd995d', 6)
        for j in range(1+v%2):
            x = -.23+.72*j
            prop.limb((x,0,.3), (x-.2,.14,.56), .11, .065, bark, 'd7ae70')
        if v != 1:
            prop.rock(.34,0,.38,.32+.07*v,.13,.08,MOSS)
    elif kind == 'root':
        prop.limb((-.71,0,.14+.043*v), (-.085,.04,.042), .23, .145, BARK)
        for j in range(2+v%2):
            prop.limb((-.13,.035,.06), (.42-.04*j, (.28*j-.14*(1+v%2)), -.022), .14, .055, BARK)
        if v == 3:
            prop.rock(-.25,0,.194,.16,.12,.08,MOSS,4)
    elif kind == 'branch':
        prop.limb((-.42,-.16,.02), (.43,.12,.04), .065, .035, BARK)
        for i in range(v+1):
            x = -.23+.21*i
            prop.limb((x,.33*x,.02), (x+.19,(-1)**i*.28,.02), .045, .014, BARK, n=3)
    elif kind in ('shrub','moss'):
        shrub = kind == 'shrub'
        palette = ([LEAVES, MOSS, GOLD, LEAVES, LEAVES][v] if shrub else MOSS)
        for i in range(2+v%3):
            a = i*2.4
            h = (.59+.08*v-.094*i) if shrub else .09-.008*i
            prop.rock(.20*cos(a), .20*sin(a), 0, .27, .235, h, palette, 4)
            if shrub and v >= 3:
                berries = ['9a2939', 'df4936', 'ef793e'] if v == 3 else ['434361','6b6798','a7a9dc']
                prop.rock(.32*cos(a),.32*sin(a),h-.03,.07,.07,.09,berries,3)
    elif kind == 'mushrooms':
        palette = [['8d3926','bd4826','dc6b2f','f7a349'], ['774034','9f5b47','c27f59'],
                   ['884c23','d18529','efa834'], ['773c36','ba2932','ec4341']][v]
        for x,y,h in [(0,.09,.24+.035*v), (-.21,-.14,.13), (.23,-.08,.17)][:3-v%3]:
            prop.limb((x,y,-.025), (x,y,h), .29*h, .23*h, ['dfbf89','ffe1ac'])
            prop.rock(x,y,h,.84*h,.82*h,.52*h,palette)
            if v == 3:
                prop.rock(x,y,h*1.48,.22*h,.24*h,.04,['ffe5ab'],3)
    elif kind == 'fern':
        palette = [LEAVES, MOSS, ['204939','276348','519459','87ad50']][v]
        for i in range(5+v):
            a = i*tau/(5+v)
            tip = (.42*cos(a),.42*sin(a),rng.uniform(.16,.48)+.09*v)
            bend = (.22*cos(a),.22*sin(a),tip[2]+.055)
            prop.limb((0,0,-.03), bend, .026, .075, palette, n=3)
            prop.limb(bend, tip, .075, .01, palette[1:]+['a8bf4d'], n=3)

    elif kind == 'stack':
        prop.rock(0,0,0,.43,.38,.21,SLATE,6)
        prop.rock(.01,0,.16,.32,.28,.29,STONE,5)
        prop.rock(-.03,0,.38,.38,.33,.14,['77726d','938775','b4a48c'],6)
    elif kind == 'shingle':
        for i in range(4):
            a = i*tau/4
            prop.rock(.26*cos(a),.25*sin(a),0,.16,.12,.08,SLATE if i%2 else STONE,4)
    elif kind == 'driftwood':
        wood = ['8e765c','a99779','ccba94','e3d1a1']
        prop.limb((-.44,-.13,.07),(.39,.11,.075),.11,.075,wood)
        prop.limb((.1,.02,.08),(.35,-.19,.12),.065,.047,wood)
        prop.limb((-.18,-.07,.07),(-.35,.15,.17),.058,.035,wood)
    elif kind == 'shell':
        for i in range(7):
            a = (i-3)*.32
            prop.limb((0,-.11,.015),(.34*sin(a),.34*cos(a)-.11,.08-.012*abs(i-3)),
                      .024,.065,['de9975','f1bf96','ffeacb'], 'fff1cc', 3)
    elif kind == 'star':
        for i in range(5):
            a = i*tau/5
            prop.limb((0,0,.06),(.34*cos(a),.34*sin(a),.02),.112,.022,
                      ['b44827','ea7436','ffb55d'], n=3)
    elif kind == 'kelp':
        for i in range(5):
            a = i*tau/5
            h = rng.uniform(.38,.84)
            prop.limb((.12*cos(a),.12*sin(a),-.04),(.22*cos(a),.23*sin(a),h),
                      .07,.029,['194642','236959','46945c','97b759'],n=3)
    elif kind == 'coral':
        rose = ['9c3b51','cf5158','ed786b','ffab8d']
        for i in range(4):
            a = i*tau/4
            tip = (.24*cos(a),.24*sin(a),.27+.064*i)
            prop.limb((0,0,-.03),tip,.117,.074,rose,'ffd9b0')
            prop.limb((tip[0]*.68,tip[1]*.68,tip[2]*.67),
                      (.135*cos(a),.135*sin(a),tip[2]+.12),.059,.04,rose,'ffd9b0')
    elif kind == 'vine':
        for i in range(3):
            y = -.25+.24*i
            prop.limb((-.08,y,.015),(.055,y,-.7+.16*i),.035,.02,LEAVES,n=3)
            for j in range(3-i):
                prop.rock(.055,y+.05*(-1)**j,-.24*j-.19,.046,.103,.14,LEAVES,3)
    elif kind == 'wetmoss':
        for i in range(3):
            prop.rock(.22*cos(i*2.1),.22*sin(i*2.1),0,.26,.21,.12,
                      ['254039','33633f','71914b','8fa94b'],4)

if __name__ == '__main__':
    index = 0
    for kind, count in VARIANTS.items():
        for variant in range(count):
            prop = Prop(f'{kind}_{variant}')
            build(prop, kind, variant)
            prop.finish(index)
            index += 1

    bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'nature.blend'), compress=True)
    # Keep the editable sheet spaced out. Runtime prototypes share their local pivot.
    for obj in bpy.context.scene.objects:
        obj.location = (0,0,0)
    bpy.context.view_layer.update()
    bpy.ops.export_scene.gltf(filepath=str(ROOT/'nature.glb'), export_format='GLB',
                              export_animations=False, export_yup=True, export_normals=False)
