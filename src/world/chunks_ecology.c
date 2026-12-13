#include "world/chunks_internal.h"

#include "core/simulation_time.h"
#include "world/flora_taxa.h"

static void PrepareCubeFloraWind(Vector3 *rest, const Mesh *mesh,
                                 const FloraVisualInstance *instance)
{
    int start = instance->firstVertex;
    int count = instance->vertexCount;
    if (start < 0 || start >= mesh->vertexCount || count <= 0 ||
        count > mesh->vertexCount - start) return;
    float top = -INFINITY;
    for (int i = start; i < start + count; i++) {
        const float *v = mesh->vertices + 3*i;
        top = fmaxf(top, v[1]);
        rest[i] = (Vector3){v[0], 0.0f, v[2]};
    }
    float localHeight = top - instance->anchor.y;
    if (!(localHeight > 0.001f) || !isfinite(localHeight)) return;
    float height = instance->height > 0.001f && isfinite(instance->height)
        ? instance->height : localHeight;
    for (int i = start; i < start + count; i++) {
        float dy = mesh->vertices[3*i + 1] - instance->anchor.y;
        rest[i].y = Clamp(dy / height, 0.0f, 1.0f);
    }
}

void InitializeFloraTargets(
    ChunkSection *section, const FloraVisualInstance *sourceInstances,
    int sourceInstanceCount)
{
    ClearSectionFloraRuntime(section);
    if (!section || !section->hasFloraModel || section->floraModel.meshCount <= 0) return;

    Mesh *mesh = &section->floraModel.meshes[0];
    if (mesh->vertexCount <= 0 || !mesh->vertices || !mesh->colors) return;
    bool hasSourceInstances = sourceInstances && sourceInstanceCount > 0;
    int count = hasSourceInstances ? sourceInstanceCount :
                (mesh->vertexCount + 11) / 12;
    bool windOnly = hasSourceInstances;
    for (int i = 0; windOnly && i < count; i++) {
        windOnly = sourceInstances[i].cubeNative && sourceInstances[i].rootAddress.bodyId == 0;
    }
    section->floraTargetWind = malloc((size_t)count * sizeof(float));
    section->floraTargetWindAngle = malloc((size_t)count * sizeof(float));
    if (windOnly) {
        section->floraWindRest = malloc((size_t)mesh->vertexCount * sizeof(Vector3));
        if (!section->floraWindRest) goto failed;
    } else {
        section->floraTargetScales = malloc((size_t)count * sizeof(float));
        section->floraTargetPresence = malloc((size_t)count * sizeof(float));
        section->floraBaseVertices = malloc(
            (size_t)mesh->vertexCount * 3u * sizeof(float));
        section->floraBaseColors = malloc((size_t)mesh->vertexCount * 4u);
        if (!section->floraTargetScales || !section->floraTargetPresence ||
            !section->floraBaseVertices || !section->floraBaseColors) goto failed;
        memcpy(section->floraBaseVertices, mesh->vertices,
               (size_t)mesh->vertexCount * 3u * sizeof(float));
        memcpy(section->floraBaseColors, mesh->colors,
               (size_t)mesh->vertexCount * 4u);
    }
    section->floraVisualInstances = malloc(
        (size_t)count * sizeof(FloraVisualInstance));
    if (!section->floraTargetWind || !section->floraTargetWindAngle ||
        !section->floraVisualInstances) goto failed;
    if (hasSourceInstances) {
        memcpy(section->floraVisualInstances, sourceInstances,
               (size_t)count * sizeof(FloraVisualInstance));
    }
    for (int index = 0; index < count; index++) {
        if (!hasSourceInstances) {
            int firstVertex = index * 12;
            int vertexCount = mesh->vertexCount - firstVertex;
            if (vertexCount > 12) vertexCount = 12;
            float groundY = INFINITY;
            for (int vertex = firstVertex;
                 vertex < firstVertex + vertexCount; vertex++) {
                groundY = fminf(groundY, mesh->vertices[vertex * 3 + 1]);
            }
            float firstX = mesh->vertices[firstVertex * 3];
            float firstZ = mesh->vertices[firstVertex * 3 + 2];
            section->floraVisualInstances[index] = (FloraVisualInstance){
                .firstVertex = firstVertex,
                .vertexCount = vertexCount,
                .taxonId = FLORA_TAXON_COUNT,
                .anchor = {
                    floorf(firstX) + 0.5f,
                    groundY,
                    floorf(firstZ) + 0.5f
                },
                .height = 0.4f,
                .windResponse = 1.0f
            };
        }
        if (windOnly) {
            PrepareCubeFloraWind(section->floraWindRest, mesh, &sourceInstances[index]);
        } else {
            section->floraTargetScales[index] = 1.0f;
            section->floraTargetPresence[index] = 1.0f;
        }
        section->floraTargetWind[index] = 0.0f;
        section->floraTargetWindAngle[index] = 0.0f;
    }
    section->floraTargetScaleCount = count;
    return;
failed:
    ClearSectionFloraRuntime(section);
}

bool DeformFloraMeshInstance(
    float *vertices, const float *baseVertices, int vertexCount,
    const FloraVisualInstance *instance, float targetScale, float blend,
    float sway, float windAngle, float *outScale, bool *outChanged)
{
    if (!outScale || !outChanged) return false;
    *outScale = 1.0f;
    *outChanged = false;
    if (!vertices || !baseVertices || !instance || vertexCount <= 0 ||
        !isfinite(targetScale) || !isfinite(blend) || !isfinite(sway) ||
        !isfinite(windAngle)) {
        return false;
    }

    int firstVertex = instance->firstVertex;
    if (firstVertex < 0 || firstVertex >= vertexCount ||
        instance->vertexCount <= 0) {
        return false;
    }
    int count = instance->vertexCount;
    int available = vertexCount - firstVertex;
    if (count > available) count = available;
    int lastVertex = firstVertex + count;

    float baseTopY = -INFINITY;
    float currentTopY = -INFINITY;
    for (int vertex = firstVertex; vertex < lastVertex; vertex++) {
        const float *base = &baseVertices[vertex * 3];
        const float *current = &vertices[vertex * 3];
        if (!isfinite(base[0]) || !isfinite(base[1]) ||
            !isfinite(base[2]) || !isfinite(current[1])) {
            return false;
        }
        baseTopY = fmaxf(baseTopY, base[1]);
        currentTopY = fmaxf(currentTopY, current[1]);
    }

    float localBaseHeight = baseTopY - instance->anchor.y;
    float instanceHeight = instance->height > 0.001f &&
                           isfinite(instance->height) ?
                           instance->height : localBaseHeight;
    if (!(localBaseHeight > 0.001f) || !isfinite(localBaseHeight) ||
        !(instanceHeight > 0.001f) || !isfinite(instanceHeight)) {
        return false;
    }
    float oldScale = (currentTopY - instance->anchor.y) / localBaseHeight;
    if (!(oldScale > 0.01f) || !isfinite(oldScale)) return false;

    float amount = fminf(fmaxf(blend, 0.0f), 1.0f);
    float boundedTargetScale = fmaxf(targetScale, 0.01f);
    float newScale = amount >= 1.0f ? boundedTargetScale :
                     oldScale + (boundedTargetScale - oldScale) * amount;
    float swayX = cosf(windAngle) * sway;
    float swayZ = sinf(windAngle) * sway;
    bool changed = false;
    for (int vertex = firstVertex; vertex < lastVertex; vertex++) {
        float *current = &vertices[vertex * 3];
        const float *base = &baseVertices[vertex * 3];
        float heightFraction = fminf(fmaxf(
            (base[1] - instance->anchor.y) / instanceHeight, 0.0f), 1.0f);
        float targetX = base[0] + swayX * heightFraction;
        float targetY = instance->anchor.y +
                        (base[1] - instance->anchor.y) * newScale;
        float targetZ = base[2] + swayZ * heightFraction;
        if (fabsf(current[0] - targetX) >= 0.0001f ||
            fabsf(current[1] - targetY) >= 0.0001f ||
            fabsf(current[2] - targetZ) >= 0.0001f) {
            changed = true;
        }
        current[0] = targetX;
        current[1] = targetY;
        current[2] = targetZ;
    }
    *outScale = newScale;
    *outChanged = changed;
    return true;
}

bool ApplyCubeFloraWind(Mesh *mesh, const Vector3 *rest,
                        const FloraVisualInstance *instance, float sway, float angle)
{
    if (!mesh || !mesh->vertices || !instance || !rest ||
        !isfinite(sway) || !isfinite(angle)) return false;
    int start = instance->firstVertex;
    int count = instance->vertexCount;
    if (start < 0 || start >= mesh->vertexCount || count <= 0 ||
        count > mesh->vertexCount - start) return false;
    float dx = cosf(angle) * sway;
    float dz = sinf(angle) * sway;
    bool changed = false;
    for (int i = start; i < start + count; i++) {
        float *v = mesh->vertices + 3*i;
        float x = rest[i].x + dx * rest[i].y;
        float z = rest[i].z + dz * rest[i].y;
        if (fabsf(v[0] - x) >= 0.0001f || fabsf(v[2] - z) >= 0.0001f) {
            changed = true;
        }
        v[0] = x;
        v[2] = z;
    }
    return changed;
}

static void UpdateChunkSectionFloraScale(ChunkSection *section,
                                  float elapsed,
                                  float daylight, double simulationTime,
                                  bool refreshTargets)
{
    if (!section || !section->hasFloraModel ||
        section->floraModel.meshCount <= 0) return;

    Mesh *mesh = &section->floraModel.meshes[0];
    if (!mesh->vertices || mesh->vertexCount <= 0 ||
        !section->floraTargetWind || !section->floraTargetWindAngle ||
        !section->floraVisualInstances ||
        section->floraTargetScaleCount <= 0) return;
    if (!section->floraWindRest &&
        (!section->floraTargetScales || !section->floraTargetPresence ||
         !section->floraBaseVertices || !section->floraBaseColors ||
         !mesh->colors)) return;

    float blend = fminf(elapsed * 1.8f, 1.0f);
    float colorBlend = fminf(elapsed * 2.2f, 1.0f);
    float windPhase = (float)SimulationTimePeriodic(simulationTime) * 1.7f;
    float scaleSum = 0.0f;
    int scaleCount = 0;
    bool changed = false;
    for (int group = 0; group < section->floraTargetScaleCount; group++) {
        const FloraVisualInstance *instance =
            &section->floraVisualInstances[group];
        if (!isfinite(instance->anchor.x) ||
            !isfinite(instance->anchor.z)) continue;
        int cellX = instance->cubeNative ? instance->windCell.x :
                    (int)floorf(instance->anchor.x);
        int cellZ = instance->cubeNative ? instance->windCell.z :
                    (int)floorf(instance->anchor.z);

        if (refreshTargets) {
            if (!section->floraWindRest) {
                WorldFloraVisualSample flora = {
                    .activity = 1.0f, .capacity = 1.0f,
                    .growthScale = 1.0f, .visualPresence = 1.0f
                };
                if (WorldCurrentSurfaceContext().kind == WORLD_SURFACE_PLANET) {
                    (void)WorldEcologyFloraVisualAt(
                        cellX, cellZ, daylight, &flora);
                }
                section->floraTargetScales[group] = flora.growthScale;
                section->floraTargetPresence[group] = flora.visualPresence;
            }
            section->floraTargetWind[group] = WeatherFieldSampleAtWorldTime(
                cellX, cellZ, simulationTime).wind;
            section->floraTargetWindAngle[group] = WeatherWindAngleAtWorldTime(
                cellX, cellZ, simulationTime);
        }

        float phase = (float)(Hash3D(cellX, 0, cellZ) & 4095u) * 0.0015339808f;
        float sway = sinf(windPhase + phase) *
                         fmaxf(section->floraTargetWind[group], 0.0f) * 0.07f *
                         fmaxf(instance->windResponse, 0.0f);
        if (section->floraWindRest) {
            changed |= ApplyCubeFloraWind(mesh, section->floraWindRest, instance,
                                         sway, section->floraTargetWindAngle[group]);
            continue;
        }
        float newScale = 1.0f;
        bool instanceChanged = false;
        if (!DeformFloraMeshInstance(
                mesh->vertices, section->floraBaseVertices, mesh->vertexCount,
                instance, section->floraTargetScales[group], blend, sway,
                section->floraTargetWindAngle[group], &newScale,
                &instanceChanged)) {
            continue;
        }
        scaleSum += newScale;
        scaleCount++;
        if (instanceChanged) changed = true;
    }
    if (changed) {
        UpdateMeshBuffer(*mesh, 0, mesh->vertices,
                         mesh->vertexCount * 3 * (int)sizeof(float), 0);
    }
    if (section->floraWindRest) return;
    if (ApplyFloraMeshInstancePresenceColors(
            mesh->colors, section->floraBaseColors, mesh->vertexCount,
            section->floraTargetPresence, section->floraVisualInstances,
            section->floraTargetScaleCount, colorBlend)) {
        UpdateMeshBuffer(*mesh, 3, mesh->colors,
                         mesh->vertexCount * 4 * (int)sizeof(unsigned char), 0);
    }
    if (scaleCount > 0) section->floraVisualScale = scaleSum / (float)scaleCount;
}

static bool ApplyFloraMeshColors(
    unsigned char *colors, const unsigned char *baseColors, int vertexCount,
    const float *targetPresence, const FloraVisualInstance *instances,
    int targetCount, float blend)
{
    static const float dormantFactors[3] = { 0.55f, 0.42f, 0.32f };
    if (!colors || !baseColors || !targetPresence || vertexCount <= 0 ||
        targetCount <= 0) {
        return false;
    }

    float amount = fminf(fmaxf(blend, 0.0f), 1.0f);
    bool changed = false;
    for (int group = 0; group < targetCount; group++) {
        int firstVertex = instances ? instances[group].firstVertex : group * 12;
        int count = instances ? instances[group].vertexCount : 12;
        if (firstVertex < 0 || firstVertex >= vertexCount || count <= 0) {
            continue;
        }
        int lastVertex = firstVertex + count;
        if (lastVertex > vertexCount) lastVertex = vertexCount;
        float presence = fminf(fmaxf(targetPresence[group], 0.0f), 1.0f);
        for (int vertex = firstVertex; vertex < lastVertex; vertex++) {
            int colorIndex = vertex * 4;
            for (int channel = 0; channel < 3; channel++) {
                float base = (float)baseColors[colorIndex + channel];
                float dormant = base * dormantFactors[channel];
                float target = dormant + (base - dormant) * presence;
                float current = (float)colors[colorIndex + channel];
                unsigned char next = (unsigned char)lroundf(
                    current + (target - current) * amount);
                if (next != colors[colorIndex + channel]) {
                    colors[colorIndex + channel] = next;
                    changed = true;
                }
            }
            if (colors[colorIndex + 3] != baseColors[colorIndex + 3]) {
                colors[colorIndex + 3] = baseColors[colorIndex + 3];
                changed = true;
            }
        }
    }
    return changed;
}

bool ApplyFloraMeshPresenceColors(
    unsigned char *colors, const unsigned char *baseColors, int vertexCount,
    const float *targetPresence, int targetCount, float blend)
{
    return ApplyFloraMeshColors(colors, baseColors, vertexCount,
                                targetPresence, NULL, targetCount, blend);
}

bool ApplyFloraMeshInstancePresenceColors(
    unsigned char *colors, const unsigned char *baseColors, int vertexCount,
    const float *targetPresence, const FloraVisualInstance *instances,
    int instanceCount, float blend)
{
    if (!instances) return false;
    return ApplyFloraMeshColors(colors, baseColors, vertexCount,
                                targetPresence, instances, instanceCount,
                                blend);
}

void ChunksUpdateEcologyVisuals(float dt, float daylight,
                                double simulationTime)
{
    bool planetWorld =
        WorldCurrentSurfaceContext().kind == WORLD_SURFACE_PLANET;
    float elapsed = fmaxf(dt, 0.0f);
    for (int index = 0; index < MAX_ACTIVE_CHUNKS; index++) {
        Chunk *chunk = &chunks[index];
        if (!chunk->loaded) continue;
        if (chunk->activeLod != CHUNK_LOD_EXACT) continue;

        chunk->floraSampleTimer -= elapsed;
        bool refreshTargets = chunk->floraSampleTimer <= 0.0f;
        if (refreshTargets) {
            int centerX = chunk->cx * CHUNK_SIZE + CHUNK_SIZE / 2;
            int centerZ = chunk->cz * CHUNK_SIZE + CHUNK_SIZE / 2;
            chunk->floraWindAngle = WeatherWindAngleAtWorldTime(
                centerX, centerZ, simulationTime);
            if (planetWorld) {
                WorldFloraVisualSample flora;
                (void)WorldEcologyFloraVisualAt(
                    centerX, centerZ, daylight, &flora);
                chunk->floraActivity = flora.activity;
                chunk->floraCapacity = flora.capacity;
            } else {
                chunk->floraActivity = 1.0f;
                chunk->floraCapacity = 1.0f;
            }

            unsigned int stagger = Hash3D(chunk->cx, 0, chunk->cz) & 255u;
            chunk->floraSampleTimer = 0.75f + (float)stagger / 510.0f;
        }

        for (int index = 0; index < chunk->sectionCount; index++) {
            UpdateChunkSectionFloraScale(chunk->sections[index], elapsed,
                                         daylight, simulationTime,
                                         refreshTargets);
        }
    }
}
