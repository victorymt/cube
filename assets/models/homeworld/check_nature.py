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
    assert {f'{name}_0' for name in ('rock', 'scree', 'stump', 'log', 'root',
           'branch', 'shrub', 'moss', 'mushrooms', 'fern')} <= models.keys()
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
