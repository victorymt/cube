#include "world/home_nature.h"
#include "world/chunks_internal.h"

/* The pinned raylib model module already links cgltf. Read CPU triangles
 * directly, without allocating a separate GPU model per palette color. */
#include <external/cgltf.h>

typedef enum NatureKind {
    ROCK, SCREE, STUMP, LOG, ROOT, BRANCH, SHRUB, MOSS, MUSHROOMS, FERN, NATURE_KINDS
} NatureKind;
static const char *const names[NATURE_KINDS] = {
    "rock", "scree", "stump", "log", "root", "branch", "shrub", "moss", "mushrooms", "fern"
};

typedef struct NatureTriangle {
    Vector3 p[3], normal;
    Color color;
} NatureTriangle;

typedef struct Prototype {
    NatureTriangle *triangles;
    int count;
} Prototype;

enum { MAX_VARIANTS = 8 };
static Prototype library[NATURE_KINDS][MAX_VARIANTS];
static int variants[NATURE_KINDS];

void HomeNatureUnload(void)
{
    for (int k = 0; k < NATURE_KINDS; k++)
        for (int i = 0; i < MAX_VARIANTS; i++) free(library[k][i].triangles);
    memset(library, 0, sizeof(library));
    memset(variants, 0, sizeof(variants));
}

static bool ReadPrototype(const cgltf_mesh *mesh, Prototype *out)
{
    int count = 0;
    for (size_t i = 0; i < mesh->primitives_count; i++) {
        const cgltf_primitive *p = mesh->primitives + i;
        if (p->type != cgltf_primitive_type_triangles || !p->indices ||
            p->indices->count % 3 || p->indices->count / 3 > (size_t)(512-count) ||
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
                for (int a = 0; a < 3; a++) if (!(fabsf(xyz[a]) < 2)) return false;
                t->p[v] = (Vector3){xyz[0], xyz[1], xyz[2]};
            }
            t->normal = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(t->p[1], t->p[0]),
                                                           Vector3Subtract(t->p[2], t->p[0])));
        }
    }
    return true;
}

int HomeNatureLoad(const char *path)
{
    HomeNatureUnload();
    cgltf_options options = {.type = cgltf_file_type_glb};
    cgltf_data *data = NULL;
    if (!path || cgltf_parse_file(&options, path, &data) != cgltf_result_success) return 0;
    int loaded = 0;
    if (data->buffers_count != 1 || data->buffers[0].uri || !data->bin ||
        cgltf_load_buffers(&options, data, path) != cgltf_result_success ||
        cgltf_validate(data) != cgltf_result_success) goto failed;
    for (size_t m = 0; m < data->meshes_count; m++) {
        const cgltf_mesh *mesh = data->meshes + m;
        if (!mesh->name) goto failed;
        const char *suffix = strrchr(mesh->name, '_');
        if (!suffix || suffix[1] < '0' || suffix[1] >= '0'+MAX_VARIANTS || suffix[2]) goto failed;
        int k = 0, variant = suffix[1]-'0';
        while (k < NATURE_KINDS && (strlen(names[k]) != (size_t)(suffix-mesh->name) ||
               strncmp(names[k], mesh->name, suffix-mesh->name))) k++;
        if (k == NATURE_KINDS || !ReadPrototype(mesh, &library[k][variant])) goto failed;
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
    const Prototype *model;
    Vector3 origin;
    float scale, cosine, sine;
} Placement;

static uint32_t Scatter(uint32_t seed, int face, int x, int z)
{
    uint32_t h = seed ^ (face * 0x85ebca6bu) ^ (x * 0x9e3779b9u) ^ (z * 0x27d4eb2du);
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return h ^ (h >> 16);
}

static bool SelectProp(BlockType ground, uint32_t h, NatureKind *kind)
{
    switch (ground) {
    case BLOCK_GRASS: case BLOCK_PODZOL: case BLOCK_LOAM: case BLOCK_HUMUS:
    case BLOCK_LEAF_LITTER: case BLOCK_CHERNOZEM:
        *kind = (NatureKind)(h % NATURE_KINDS);
        return *kind != ROOT;
    case BLOCK_STONE: case BLOCK_SHALE: case BLOCK_GRANITE: case BLOCK_BASALT:
    case BLOCK_LIMESTONE: case BLOCK_GRAVEL:
        *kind = h & 1 ? ROCK : SCREE;
        return true;
    default: return false;
    }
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
            mesh->texcoords2[2*v+1] = 0;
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
    Placement list[CHUNK_SIZE*CHUNK_SIZE];
    int count = 0, additional = 0;
    for (int x = 0; x < CHUNK_SIZE; x++) for (int z = 0; z < CHUNK_SIZE; z++) {
        int u = key.u * CHUNK_SIZE + x, v = key.v * CHUNK_SIZE + z;
        uint32_t h = Scatter(seed, key.face, u, v);
        if ((h & 63u) != 0) continue;
        for (int y = SURFACE_SECTION_HEIGHT-1; y >= 0; y--) {
            BlockType block = blocks[x][y][z];
            if (block == BLOCK_AIR) continue;
            NatureKind kind;
            if (!SelectProp(block, h >> 6, &kind)) break;
            int above = y + 1;
            if (above == SURFACE_SECTION_HEIGHT) {
                if (!boundary->known[x+1][above+1][z+1] ||
                    boundary->blocks[x+1][above+1][z+1] != BLOCK_AIR ||
                    boundary->volumes[x+1][above+1][z+1]) break;
            } else if (volumes && volumes[(x*SURFACE_SECTION_HEIGHT+above)*CHUNK_SIZE+z]) break;
            int angle = (h >> 12) & 3;
            if (kind == LOG) {
                int dx = !(angle & 1), dz = angle & 1;
                if (!x || !z || x == CHUNK_SIZE-1 || z == CHUNK_SIZE-1 || above == SURFACE_SECTION_HEIGHT ||
                    blocks[x-dx][y][z-dz] != block || blocks[x+dx][y][z+dz] != block ||
                    blocks[x-dx][above][z-dz] || blocks[x+dx][above][z+dz]) break;
            }
            float yaw = angle * PI * .5f;
            const Prototype *model = &library[kind][(h >> 16) % variants[kind]];
            list[count++] = (Placement){model, {u+.5f, above-.012f, v+.5f},
                .75f + .23f*(h >> 24)/255, cosf(yaw), sinf(yaw)};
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
