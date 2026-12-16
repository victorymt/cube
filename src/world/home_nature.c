#include "world/terrain.h"
#include "world/home_nature.h"
#include "world/chunks_internal.h"

/* The pinned raylib model module already links cgltf. Read CPU triangles
 * directly, without allocating a separate GPU model per palette color. */
#include <external/cgltf.h>

typedef enum NatureKind {
    ROCK, SCREE, STUMP, LOG, ROOT, BRANCH, SHRUB, MOSS, MUSHROOMS, FERN,
    STACK, SHINGLE, DRIFTWOOD, SHELL, STAR, KELP, CORAL, VINE, WETMOSS, NATURE_KINDS
} NatureKind;
static const char *const names[NATURE_KINDS] = {
    "rock", "scree", "stump", "log", "root", "branch", "shrub", "moss", "mushrooms", "fern",
    "stack", "shingle", "driftwood", "shell", "star", "kelp", "coral", "vine", "wetmoss"
};

enum { MAX_VARIANTS = 8 };
static NaturePart library[NATURE_KINDS][MAX_VARIANTS];
static int variants[NATURE_KINDS];

const NatureTriangle *HomeNatureRockTriangles(int *count)
{
    const NaturePart *rock = &library[ROCK][0];
    *count = rock->count;
    return rock->triangles;
}

void HomeNatureUnload(void)
{
    for (int k = 0; k < NATURE_KINDS; k++)
        for (int i = 0; i < MAX_VARIANTS; i++) free(library[k][i].triangles);
    memset(library, 0, sizeof(library));
    memset(variants, 0, sizeof(variants));
}

static bool ReadNaturePart(const cgltf_mesh *mesh, NaturePart *out, int limit, float extent)
{
    int count = 0;
    for (size_t i = 0; i < mesh->primitives_count; i++) {
        const cgltf_primitive *p = mesh->primitives + i;
        if (p->type != cgltf_primitive_type_triangles || !p->indices ||
            p->indices->count % 3 || p->indices->count / 3 > (size_t)(limit-count) ||
            !p->material || !p->material->has_pbr_metallic_roughness) return false;
        count += p->indices->count / 3;
    }
    if (!count || out->triangles) return false;
    out->triangles = calloc(count, sizeof(NatureTriangle));
    if (!out->triangles) return false;
    for (size_t i = 0; i < mesh->primitives_count; i++) {
        const cgltf_primitive *p = mesh->primitives + i;
        const cgltf_accessor *pos = cgltf_find_accessor(p, cgltf_attribute_type_position, 0);
        if (!pos || pos->type != cgltf_type_vec3) return false;
        const float *base = p->material->pbr_metallic_roughness.base_color_factor;
        unsigned char rgb[3];
        for (int c = 0; c < 3; c++) {
            if (!(base[c] >= 0 && base[c] <= 1)) return false;
            rgb[c] = (unsigned char)roundf(255 * powf(base[c], 1.0f/2.2f));
        }
        for (size_t j = 0; j < p->indices->count; j += 3) {
            NatureTriangle *t = &out->triangles[out->count++];
            t->color = (Color){rgb[0], rgb[1], rgb[2], 255};
            for (int v = 0; v < 3; v++) {
                size_t index = cgltf_accessor_read_index(p->indices, j+v);
                float xyz[3];
                if (index >= pos->count || !cgltf_accessor_read_float(pos, index, xyz, 3)) return false;
                for (int a = 0; a < 3; a++) if (!(fabsf(xyz[a]) < extent)) return false;
                t->p[v] = (Vector3){xyz[0], xyz[1], xyz[2]};
            }
            t->normal = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(t->p[1], t->p[0]),
                                                           Vector3Subtract(t->p[2], t->p[0])));
        }
    }
    return true;
}

static cgltf_data *ReadSheet(const char *path)
{
    cgltf_options options = {.type = cgltf_file_type_glb};
    cgltf_data *data = NULL;
    if (!path || cgltf_parse_file(&options, path, &data) != cgltf_result_success) return NULL;
    if (data->buffers_count != 1 || data->buffers[0].uri || !data->bin ||
        cgltf_load_buffers(&options, data, path) != cgltf_result_success ||
        cgltf_validate(data) != cgltf_result_success) {
        cgltf_free(data);
        return NULL;
    }
    return data;
}

bool HomeWindmillRead(const char *path, NaturePart *tower, NaturePart *rotor)
{
    NaturePart base = {0}, wheel = {0};
    cgltf_data *data = ReadSheet(path);
    if (!data) return false;
    if (data->nodes_count != 2 || data->meshes_count != 2) goto failed;
    for (int i = 0; i < 2; i++) {
        const cgltf_node *node = data->nodes+i;
        if (!node->mesh || !node->name || node->parent || node->has_rotation ||
            node->has_matrix || node->has_scale) goto failed;
        if (!strcmp(node->name, "tower")) {
            if (node->has_translation || !ReadNaturePart(node->mesh, &base, 4096, 16)) goto failed;
        } else if (!strcmp(node->name, "rotor")) {
            if (!node->has_translation || !ReadNaturePart(node->mesh, &wheel, 2048, 8)) goto failed;
            const float *p = node->translation;
            if (!(fabsf(p[0]) < .01f && p[1] > 7 && p[1] < 10 && p[2] > 3 && p[2] < 4)) goto failed;
            wheel.pivot = (Vector3){p[0], p[1], p[2]};
        } else goto failed;
    }
    cgltf_free(data);
    *tower = base;
    *rotor = wheel;
    return true;
failed:
    cgltf_free(data);
    free(base.triangles);
    free(wheel.triangles);
    return false;
}

int HomeNatureLoad(const char *path)
{
    HomeNatureUnload();
    cgltf_data *data = ReadSheet(path);
    if (!data) return 0;
    int loaded = 0;
    for (size_t m = 0; m < data->meshes_count; m++) {
        const cgltf_mesh *mesh = data->meshes + m;
        if (!mesh->name) goto failed;
        const char *suffix = strrchr(mesh->name, '_');
        if (!suffix || suffix[1] < '0' || suffix[1] >= '0'+MAX_VARIANTS || suffix[2]) goto failed;
        int k = 0, variant = suffix[1]-'0';
        while (k < NATURE_KINDS && (strlen(names[k]) != (size_t)(suffix-mesh->name) ||
               strncmp(names[k], mesh->name, suffix-mesh->name))) k++;
        if (k == NATURE_KINDS || !ReadNaturePart(mesh, &library[k][variant], 512, 2)) goto failed;
        variants[k]++;
        loaded++;
    }
    for (int k = 0; k < NATURE_KINDS; k++) {
        if (!variants[k]) goto failed;
        for (int v = 0; v < variants[k]; v++) if (!library[k][v].count) goto failed;
    }
    cgltf_free(data);
    return loaded;
failed:
    cgltf_free(data);
    HomeNatureUnload();
    return 0;
}

typedef struct Placement {
    const NaturePart *model;
    Vector3 origin;
    float scale, cosine, sine;
    float bend, phase;
} Placement;

static uint32_t Scatter(uint32_t seed, int face, int x, int z)
{
    uint32_t h = seed ^ (face * 0x85ebca6bu) ^ (x * 0x9e3779b9u) ^ (z * 0x27d4eb2du);
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return h ^ (h >> 16);
}

static bool Trunk(BlockType block)
{
    return block == BLOCK_WOOD || block == BLOCK_OAK_LOG || block == BLOCK_PINE_LOG ||
           block == BLOCK_WILLOW_LOG || block == BLOCK_BIRCH_LOG ||
           block == BLOCK_ASPEN_LOG || block == BLOCK_SPRUCE_LOG;
}

static bool Stone(BlockType block)
{
    return block == BLOCK_STONE || block == BLOCK_SHALE || block == BLOCK_GRANITE ||
           block == BLOCK_BASALT || block == BLOCK_LIMESTONE || block == BLOCK_GRAVEL ||
           block == BLOCK_RIVER_PEBBLES;
}

static bool Soil(BlockType block)
{
    return block == BLOCK_GRASS || block == BLOCK_LOAM || block == BLOCK_CHERNOZEM ||
           block == BLOCK_PODZOL || block == BLOCK_HUMUS || block == BLOCK_LEAF_LITTER;
}

/* Global patches cross chunk boundaries. Each clearing has a jittered centre,
 * a few related neighbours and a margin free of large props. */
static int Patch(uint32_t seed, int face, int u, int v, unsigned *family)
{
    uint32_t patch = Scatter(seed ^ 0x97edaf11u, face, u/7, v/7);
    int du = u%7 - 1 - (int)((patch >> 5)%5);
    int dv = v%7 - 1 - (int)((patch >> 12)%5);
    *family = patch % 5;
    return (patch & 3) == 0 ? 99 : du*du + dv*dv;
}

static NatureKind Woodland(unsigned family, bool center, bool slope, bool damp, uint32_t h)
{
    static const NatureKind focus[] = {SHRUB, LOG, ROCK, STUMP, FERN};
    static const NatureKind fringe[][3] = {
        {FERN, BRANCH, MOSS}, {BRANCH, MUSHROOMS, MOSS}, {SCREE, MOSS, ROCK},
        {MUSHROOMS, FERN, BRANCH}, {MOSS, FERN, MUSHROOMS}
    };
    if (slope) family = 2;
    else if (damp && family == 2) family = 4;
    return center ? focus[family] : fringe[family][(h >> 6)%3];
}

static bool Beach(BlockType b)
{
    return b == BLOCK_SAND || b == BLOCK_WET_SAND || b == BLOCK_SILT || b == BLOCK_CLAY ||
           b == BLOCK_CORAL_LIMESTONE || b == BLOCK_SHELL_BED || b == BLOCK_SANDSTONE;
}

static NatureKind Coast(BlockType b, unsigned family, bool center, bool submerged, uint32_t h)
{
    if (submerged) {
        if (center) return family < 2 || b == BLOCK_CORAL_LIMESTONE ? CORAL : KELP;
        return h & 1 ? STAR : SHELL;
    }
    if (Stone(b)) return center ? (family < 2 ? STACK : WETMOSS) : SHINGLE;
    static const NatureKind tideLine[] = {SHELL, DRIFTWOOD, SHELL, STAR, SHINGLE};
    return tideLine[h % 5];
}

static Vector3 Turn(Vector3 p, const Placement *place)
{
    return (Vector3){p.x*place->cosine - p.z*place->sine, p.y,
                     p.x*place->sine + p.z*place->cosine};
}

static void EmitProp(Mesh *mesh, int start, const Placement *place)
{
    Vector2 uv[6];
    AtlasUVs(TEX_WHITE, uv);
    for (int i = 0; i < place->model->count; i++) {
        const NatureTriangle *t = &place->model->triangles[i];
        Vector3 n = Turn(t->normal, place);
        for (int j = 0; j < 3; j++) {
            int v = start + i*3 + j;
            Vector3 p = Turn(t->p[j], place);
            Vector3 point = Vector3Add(place->origin, Vector3Scale(p, place->scale));
            memcpy(mesh->vertices + 3*v, &point, 3*sizeof(float));
            memcpy(mesh->normals + 3*v, &n, 3*sizeof(float));
            memcpy(mesh->colors + 4*v, &t->color, 4);
            memcpy(mesh->texcoords + 2*v, &uv[j], 2*sizeof(float));
            mesh->texcoords2[2*v] = Clamp(.78f + 1.3f*p.y, .64f, 1);
            /* Greedy faces negate both UVs. Only moving props negate U alone.
             * White atlas U is an exact binary fraction, even after adding phase. */
            float weight = Clamp(p.y * place->bend, 0, .99f);
            if (weight > 0) mesh->texcoords[2*v] = -(place->phase + uv[j].x);
            mesh->texcoords2[2*v+1] = weight;
        }
    }
}

/* Assemble once per section. The solid pass owns all geometry, including
 * shadow casting, frustum selection, GPU counters and mesh retirement. */
int AppendHomeNature(Mesh *mesh, SurfaceCubeChunkKey key, int sectionY,
                     uint32_t seed, const unsigned short blocks[CHUNK_SIZE][SURFACE_SECTION_HEIGHT][CHUNK_SIZE],
                     const unsigned char *volumes, const SurfaceBoundarySnapshot *boundary)
{
    if (!variants[0] || sectionY < 0 || key.bodyId || !seed || !mesh->vertexCount) return 0;
    // Keep multi-cell props inside this snapshot, including both ends of
    // fallen timber. A cell selected earlier in scan order always wins.
    bool occupied[CHUNK_SIZE][CHUNK_SIZE] = {0};
    Placement list[CHUNK_SIZE*CHUNK_SIZE];
    int count = 0, additional = 0;
    for (int x = 0; x < CHUNK_SIZE; x++) for (int z = 0; z < CHUNK_SIZE; z++) {
        if (occupied[x][z]) continue;
        int u = key.u * CHUNK_SIZE + x, v = key.v * CHUNK_SIZE + z;
        uint32_t h = Scatter(seed, key.face, u, v);
        unsigned family;
        int distance = Patch(seed, key.face, u, v, &family);
        bool cluster = distance == 0 || (distance <= 5 && h%12 == 0);
        int angle = (h >> 12) & 3;
        int dx = (angle == 0) - (angle == 2), dz = (angle == 1) - (angle == 3);
        bool inside = x > 0 && x+1 < CHUNK_SIZE && z > 0 && z+1 < CHUNK_SIZE;
        if (!cluster && (!inside || (h & 1))) continue;
        for (int y = SURFACE_SECTION_HEIGHT-1; y >= 0; y--) {
            BlockType block = blocks[x][y][z];
            if (block == BLOCK_AIR || block == BLOCK_WATER) continue;
            if (!Soil(block) && !Stone(block) && !Beach(block) && block != BLOCK_SNOW) break;
            int above = y + 1;
            int level = sectionY * SURFACE_SECTION_HEIGHT + y - HOME_SEA_LEVEL;
            if (level < -16) break;
            int water;
            if (above == SURFACE_SECTION_HEIGHT) {
                if (!boundary->known[x+1][above+1][z+1]) break;
                BlockType top = boundary->blocks[x+1][above+1][z+1];
                if (top != BLOCK_AIR && top != BLOCK_WATER) break;
                water = boundary->volumes[x+1][above+1][z+1];
            } else {
                water = volumes ? volumes[(x*SURFACE_SECTION_HEIGHT+above)*CHUNK_SIZE+z]
                                : blocks[x][above][z] == BLOCK_WATER ? WATER_VOLUME_CAPACITY : 0;
            }
            if (water && water < (int)WATER_VOLUME_CAPACITY) break;
            bool coast = (Beach(block) || Stone(block)) && (water || (level >= 0 && level <= 4));
            if (!coast && (water || level < 0 || Beach(block))) break;
            bool nearby = inside && above < SURFACE_SECTION_HEIGHT;
            bool root = false;
            if (nearby && Soil(block)) {
                for (int side = 0; side < 4; side++) {
                    int rx = (side == 0) - (side == 2), rz = (side == 1) - (side == 3);
                    if (Trunk(blocks[x-rx][above][z-rz])) {
                        root = true;
                        angle = side;
                        break;
                    }
                }
            }
            if (!cluster && !root) break;
            bool slope = nearby && (!blocks[x-1][y][z] || !blocks[x+1][y][z] ||
                                    !blocks[x][y][z-1] || !blocks[x][y][z+1]);
            bool damp = block == BLOCK_HUMUS || block == BLOCK_PODZOL || block == BLOCK_LEAF_LITTER;
            NatureKind kind = root ? ROOT : Woodland(family, distance == 0,
                                                      slope || Stone(block), damp, h);
            if (Stone(block) && kind == MOSS) kind = SCREE;
            if (kind == LOG && (!nearby || occupied[x-dx][z-dz] || occupied[x+dx][z+dz] ||
                (volumes && (volumes[((x-dx)*SURFACE_SECTION_HEIGHT+above)*CHUNK_SIZE+z-dz] ||
                             volumes[((x+dx)*SURFACE_SECTION_HEIGHT+above)*CHUNK_SIZE+z+dz])) ||
                blocks[x-dx][y][z-dz] != block ||
                blocks[x+dx][y][z+dz] != block || blocks[x-dx][above][z-dz] ||
                blocks[x+dx][above][z+dz])) kind = BRANCH;
            if (coast) kind = Coast(block, family, distance == 0, water > 0, h >> 8);
            // Above the treeline, leave snowfields clear of fallen timber.
            if (block == BLOCK_SNOW && level > 90) break;
            if (block == BLOCK_SNOW) kind = BRANCH;
            if (!water && Stone(block) && nearby && distance == 0 && level < 32 &&
                blocks[x+dx][y][z+dz] == BLOCK_AIR && !blocks[x+dx][above][z+dz]) kind = VINE;
            if (kind == LOG) occupied[x-dx][z-dz] = occupied[x+dx][z+dz] = true;
            occupied[x][z] = true;
            float yaw = angle * PI * .5f;
            const NaturePart *model = &library[kind][(h >> 16) % variants[kind]];
            float scale = root ? .98f : .78f + .20f*(h >> 24)/255;
            float rim = kind == VINE ? .5f : 0;
            list[count++] = (Placement){model, {u+.5f+dx*rim, above-.012f, v+.5f+dz*rim},
                                        scale, cosf(yaw), sinf(yaw),
                kind == KELP ? 1.1f : kind == FERN ? 1.4f : kind == SHRUB ? .75f : 0,
                (kind == KELP ? 17 : 1) + (h & 15)};
            additional += model->count * 3;
            break;
        }
    }
    if (!count) return 0;
    Mesh output;
    int n = mesh->vertexCount;
    if (!ChunkMeshWorkerScratchAcquireMesh(&output, n + additional)) return 0;
    memcpy(output.vertices, mesh->vertices, n*3*sizeof(float));
    memcpy(output.normals, mesh->normals, n*3*sizeof(float));
    memcpy(output.colors, mesh->colors, n*4);
    memcpy(output.texcoords, mesh->texcoords, n*2*sizeof(float));
    memcpy(output.texcoords2, mesh->texcoords2, n*2*sizeof(float));
    for (int i = 0; i < count; i++) {
        EmitProp(&output, n, list+i);
        n += list[i].model->count * 3;
    }
    FreeMeshData(mesh);
    *mesh = output;
    return count;
}
