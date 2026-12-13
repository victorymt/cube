"""Verify the exported Homeworld GLB without a desktop or a Blender install."""
import json
from pathlib import Path
import struct


def check(path):
    data = path.read_bytes()
    magic, version, size, json_size, chunk = struct.unpack_from('<4sIII4s', data)
    assert (magic, version, size, chunk) == (b'glTF', 2, len(data), b'JSON')
    gltf = json.loads(data[20:20+json_size])
    assert len(gltf['buffers']) == 1 and 'uri' not in gltf['buffers'][0]
    assert 'images' not in gltf
    models = {mesh['name']: mesh for mesh in gltf['meshes']}
    assert len(models) == len(gltf['meshes']) == len(gltf['nodes'])
    required = dict(rock=6, scree=4, root=4, log=4, stump=3, shrub=5,
                    fern=3, mushrooms=4, moss=3, branch=3, stack=1, shingle=1, driftwood=1,
                    shell=1, star=1, kelp=1, coral=1, vine=1, wetmoss=1)
    assert {f'{name}_{i}' for name,n in required.items() for i in range(n)} == models.keys()
    shapes = set()
    for mesh in models.values():
        bounds = [gltf['accessors'][p['attributes']['POSITION']] for p in mesh['primitives']]
        shape = tuple((min(a['min'][i] for a in bounds), max(a['max'][i] for a in bounds))
                      for i in range(3))
        assert shape not in shapes and shape[1][0] < .02 and shape[1][1] > .02, mesh['name']
        shapes.add(shape)
    for node in gltf['nodes']:
        assert not {'matrix', 'rotation', 'scale', 'translation'} & node.keys()
        assert gltf['meshes'][node['mesh']]['name'] == node['name']
    for material in gltf['materials']:
        color = bytes.fromhex(material['name'])
        factors = material['pbrMetallicRoughness']['baseColorFactor']
        assert len(color) == 3 and factors[3] == 1
        assert all(abs(factors[i] - (v/255)**2.2) < .0001 for i, v in enumerate(color))
    triangles = 0
    for mesh in models.values():
        assert mesh['primitives']
        for prim in mesh['primitives']:
            assert prim.get('mode', 4) == 4 and 0 <= prim['material'] < len(gltf['materials'])
            coords = gltf['accessors'][prim['attributes']['POSITION']]
            assert coords['type'] == 'VEC3' and coords['componentType'] == 5126
            assert max(map(abs, coords['min'] + coords['max'])) < 2
            count = gltf['accessors'][prim['indices']]['count']
            assert count > 0 and count % 3 == 0
            triangles += count // 3
    print(f"{len(models)} prototypes, {len(gltf['materials'])} colors, {triangles} triangles")


if __name__ == '__main__':
    check(Path(__file__).with_name('nature.glb'))
