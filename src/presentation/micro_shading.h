#ifndef VOXELCRAFT_MICRO_SHADING_H
#define VOXELCRAFT_MICRO_SHADING_H

/* Keep lighting identical in both paths. Depth encodes radial metres over
 * [0,16]. Mask and step diagnostics reserve magenta for a visible hit. */
#define MICRO_SHADE_GLSL \
    "vec4 microShade(vec3 albedo, vec3 normal, float distanceToEye, int steps, int view) {\n" \
    "  if (view == 1) return vec4(normal * 0.5 + 0.5, 1.0);\n" \
    "  if (view == 2) return vec4(vec3(clamp(distanceToEye / 16.0, 0.0, 1.0)), 1.0);\n" \
    "  if (view == 3) return vec4(1.0, float(steps) / 255.0, 1.0, 1.0);\n" \
    "  if (view == 4) return vec4(1.0, 0.0, 1.0, 1.0);\n" \
    "  float key = max(dot(normal, normalize(vec3(-0.52,0.83,0.34))), 0.0);\n" \
    "  vec3 sky = vec3(0.60,0.66,0.76) * (1.0 + 0.2 * normal.y);\n" \
    "  return vec4(albedo * (sky + vec3(0.51,0.46,0.38)*key), 1.0);\n" \
    "}\n"

#endif
