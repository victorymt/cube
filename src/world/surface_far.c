#define _POSIX_C_SOURCE 200809L
#include "world/surface_far.h"
#include "world/surface_pose.h"
#include "world/home_tree_wood.h"
#include "world/chunks_internal.h"
#include "world/surface_cube_contract.h"
#include "world/surface_contract_factory.h"
#include "world/terrain_cube_flora.h"
#include "world/world_surface_snapshot.h"
#include <fcntl.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <unistd.h>

Vector3 FarPoint(SurfaceFace face, float u, float v, float height)
{
    Vector3 point = {0};
    SurfaceCubeVertex(face, u, v, height, &point);
    return point;
}

SurfaceAddress FarAcross(SurfaceAddress cell, int side)
{
    SurfaceCubeCellNeighbor(cell, (SurfaceCubeEdge)side, &cell, NULL);
    return cell;
}

// Bounded, disposable, direct-mapped cache. Only deterministic column samples
// live here. Edits and their neighbors always take the exact column path.
// A collision, interrupted write or concurrent replacement is a cache miss.
typedef struct SampleRecord {
    uint32_t key[11];
    FarCell cells[16 * 16];
    uint32_t checksum;
} SampleRecord;

// Height, water and surface material generation all contribute to this key.
enum { SAMPLE_REVISION = 27 };

static uint32_t Hash(const void *data, size_t n)
{
    const unsigned char *bytes = data;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ bytes[i])*16777619u;
    return h;
}

static int cacheFile = -1;
static pthread_once_t cacheOnce = PTHREAD_ONCE_INIT;

static void OpenCache(void)
{
    const char *dir = getenv("XDG_CACHE_HOME");
    const char *suffix = "";
    if (!dir || *dir != '/') {
        dir = getenv("HOME");
        suffix = "/.cache";
    }
    if (!dir || *dir != '/') return;
    char path[4096];
    int len = snprintf(path, sizeof(path), "%s%s/voxelcraft-far.bin", dir, suffix);
    if (len > 0 && (size_t)len < sizeof(path))
        cacheFile = open(path, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
}

static bool ValidCachedCells(const SampleRecord *record, int count)
{
    for (int i=0; i<count; ++i) {
        const FarCell *cell = &record->cells[i];
        if (cell->bed <= SURFACE_MIN_Y || cell->water < cell->bed ||
            cell->water > SURFACE_MAX_Y_EXCLUSIVE ||
            !TerrainLayersFit(&cell->layers,cell->bed,cell->water)) return false;
    }
    return true;
}

static bool SamplePatch(FarPatch *p, const TerrainCubeContext *terrain)
{
    if (!terrain || p->step <= 0 || p->size <= 0 || p->size % p->step ||
        p->size / p->step > 16) return false;
    WorldSurfaceContext world = TerrainCubeContextSnapshot(terrain)->context;
    SampleRecord record = {.key = {SAMPLE_REVISION, TERRAIN_GENERATION_CUBE, world.seed, world.bodyId,
        world.topology.kind, world.topology.version, p->origin.face, p->origin.u,
        p->origin.v, p->size, p->step}};
    pthread_once(&cacheOnce, OpenCache);
    int fd = cacheFile;
    off_t offset = (Hash(record.key, sizeof(record.key)) % 16381u)*sizeof(record);
    SampleRecord prior;
    if (fd >= 0 && pread(fd, &prior, sizeof(prior), offset) == sizeof(prior) &&
        !memcmp(record.key, prior.key, sizeof(record.key)) &&
        prior.checksum == Hash(&prior, offsetof(SampleRecord, checksum)) &&
        ValidCachedCells(&prior,(p->size/p->step)*(p->size/p->step))) {
        memcpy(p->cells, prior.cells, sizeof(p->cells));
        p->cached = true;
        return true;
    }
    int index = 0;
    for (int v = 0; v < p->size; v += p->step) {
        for (int u = 0; u < p->size; u += p->step) {
            SurfaceAddress a = p->origin;
            a.u += u;
            a.v += v;
            if (!FarSampleCell(terrain, a, p->step, &p->cells[index++])) return false;
        }
    }
    if (fd >= 0) {
        memcpy(record.cells, p->cells, sizeof(record.cells));
        record.checksum = Hash(&record, offsetof(SampleRecord, checksum));
        // No retry is required. The next read verifies the entire record.
        ssize_t written = pwrite(fd, &record, sizeof(record), offset);
        (void)written;
    }
    return true;
}

typedef struct Vertex { Vector3 position, normal; Vector2 uv; } Vertex;
typedef struct Buffer {
    SurfaceVector anchor;
    Vertex *data;
    int count, capacity;
    bool failed;
} Buffer;

static Vector3 Relative(Buffer *b, SurfaceFace face, double u, double v, double h)
{
    SurfaceVector point;
    if (!SurfacePointFromCoordinates((SurfaceCoordinates){face,u,v,h}, &point)) {
        b->failed = true;
        return (Vector3){0};
    }
    SurfaceVector d = SurfaceVectorSubtract(point, b->anchor);
    return (Vector3){d.x,d.y,d.z};
}

static void Triangle(Buffer *b, Vector3 a, Vector3 c, Vector3 d, const Vector2 uv[3])
{
    if (b->failed) return;
    if (b->count+3 > b->capacity) {
        int cap = b->capacity ? 2*b->capacity : 768;
        Vertex *next = realloc(b->data, sizeof(*next)*cap);
        if (!next) { b->failed = true; return; }
        b->data = next;
        b->capacity = cap;
    }
    Vector3 normal = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(c,a),Vector3Subtract(d,a)));

    b->data[b->count++] = (Vertex){a,normal,uv[0]};
    b->data[b->count++] = (Vertex){c,normal,uv[1]};
    b->data[b->count++] = (Vertex){d,normal,uv[2]};
}

static void Quad(Buffer *b, Vector3 a, Vector3 c, Vector3 d, Vector3 e, BlockType block, int face)
{
    Vector2 uv[6];
    AtlasUVs(TextureForBlockFace(block, face), uv);
    Triangle(b,a,c,d,uv);
    Triangle(b,a,d,e,uv+3);
}

typedef struct Payload {
    Mesh mesh;
    ChunkUpload upload;
} Payload;

typedef struct EdgeRun {
    int end, step;
} EdgeRun;

struct FarJob {
    TerrainCubeContext *terrain;
    FarPatch patch;
    Payload land, water;
    EdgeRun *edges;
    int first[4];
    bool done, cancelled, success;
    struct FarJob *next;
};

static bool Pack(Buffer *b, Payload *payload)
{
    if (b->failed) return false;
    Mesh mesh = {.vertexCount=b->count, .triangleCount=b->count/3};
    if (b->count) {
        mesh.vertices = malloc(b->count * sizeof(Vector3));
        mesh.normals = malloc(b->count * sizeof(Vector3));
        mesh.texcoords = malloc(b->count * sizeof(Vector2));
        mesh.texcoords2 = malloc(b->count * sizeof(Vector2));
        mesh.colors = malloc(b->count * sizeof(Color));
        if (!mesh.vertices || !mesh.normals || !mesh.texcoords || !mesh.texcoords2 || !mesh.colors) {
            FreeMeshData(&mesh);
            return false;
        }
        for (int i = 0; i < b->count; i++) {
            Vertex v = b->data[i];
            memcpy(mesh.vertices+3*i, &v.position, sizeof(Vector3));
            memcpy(mesh.normals+3*i, &v.normal, sizeof(Vector3));
            memcpy(mesh.texcoords+2*i, &v.uv, sizeof(Vector2));
            mesh.texcoords2[2*i] = 1;
            mesh.texcoords2[2*i+1] = 0;
        }
        memset(mesh.colors, 255, b->count*sizeof(Color));
    }
    payload->mesh = mesh;
    payload->upload = (ChunkUpload){PackChunkVertices(&mesh, false), false};
    return true;
}

static bool Upload(Payload *payload, Model *model, bool *hasModel, FarPatch *patch)
{
    int vertices = payload->mesh.vertexCount;
    uint8_t stride = ReplaceChunkModel(model, hasModel, &payload->mesh, vertices > 0,
                                       false, &payload->upload, false);
    payload->mesh = (Mesh){0};
    if (!vertices) return true;
    if (!*hasModel || model->meshCount <= 0 || !model->meshes[0].vboId ||
        !model->meshes[0].vboId[0]) return false;
    // Pack supplies five vertex arrays. The raylib fallback keeps all five
    // on the CPU as well. A successful static packed upload frees them.
    if (!stride) {
        stride = 2*sizeof(Vector3) + 2*sizeof(Vector2) + sizeof(Color);
        patch->cpuVertexBytes += (uint64_t)vertices * stride;
    }
    patch->gpuVertexBytes += (uint64_t)vertices * stride;
    return true;
}

// Outward winding on all six faces. The same edge coordinates are used by
// the cap and its wall, including sub-edges against higher resolution tiles.
static Vector3 Edge(Buffer *b, SurfaceAddress a, int step, int side, int t, int h)
{
    int x = side == 0 ? 0 : side == 1 ? step : t;
    int z = side == 2 ? 0 : side == 3 ? step : t;
    return Relative(b,a.face,a.u+x,a.v+z,h);
}

static void Cap(Buffer *b, SurfaceAddress a, int step, int side, int first, int last,
                int h, BlockType type)
{
    Vector3 mid = Relative(b,a.face,a.u+step*.5f,a.v+step*.5f,h);
    Vector2 uv[6];
    AtlasUVs(TextureForBlockFace(type, 2), uv);
    const int corners[4][2] = {{0,5},{1,2},{0,1},{5,2}};
    Vector2 x = uv[corners[side][0]], y = uv[corners[side][1]];
    Vector2 triangle[3] = {Vector2Lerp(x,y,(float)first/step), Vector2Lerp(x,y,(float)last/step),
                           Vector2Lerp(uv[0],uv[2],.5f)};
    Triangle(b, Edge(b,a,step,side,first,h), Edge(b,a,step,side,last,h), mid, triangle);
}

static void Wall(Buffer *b, SurfaceAddress a, int step, int side, int first, int last,
                 int h, int low, BlockType type)
{
    if (low >= h) return;
    Vector3 p = Edge(b,a,step,side,first,h), q = Edge(b,a,step,side,last,h);
    Vector3 r = Edge(b,a,step,side,first,low), s = Edge(b,a,step,side,last,low);
    Quad(b,q,p,r,s,type,0);
}

static FarCell At(const FarPatch *p, SurfaceAddress a)
{
    int x = (a.u-p->origin.u)/p->step, z = (a.v-p->origin.v)/p->step;
    return p->cells[z*(p->size/p->step)+x];
}

// Keep the fan subdivision of the surface. Reverse it for ceilings.
static void Boundary(Buffer *land, Buffer *water, SurfaceAddress a, int step, int side,
                     int first, int last, FarCell c, int y)
{
    BlockType below = FarMaterial(c,y-1), above = FarMaterial(c,y);
    bool pool = below == BLOCK_WATER && above == BLOCK_AIR;
    if (pool && y <= HOME_SEA_LEVEL) {
        // An explicit underground lake can lie below the sea datum. Do
        // not draw incidental flooded mask cells through the open ocean.
        pool = false;
        for (int i=0; i<c.layers.cavities; ++i) {
            TerrainLayer s = c.layers.spans[i];
            if (s.waterEnd == y && s.waterEnd > s.low) pool = true;
        }
    }
    if (pool || (below != BLOCK_AIR && below != BLOCK_WATER &&
        (above == BLOCK_AIR || above == BLOCK_WATER)))
        Cap(pool ? water : land,a,step,side,first,last,y,below);
    if (above != BLOCK_AIR && above != BLOCK_WATER &&
        (below == BLOCK_AIR || below == BLOCK_WATER))
        Cap(land,a,step,side,last,first,y,above);
}

static void Cell(Buffer *land, Buffer *water, const FarPatch *p, SurfaceAddress a,
                 const FarJob *job)
{
    FarCell c = At(p,a);
    int step = p->step;
    for (int side = 0; side < 4; side++) {
        for (int t = 0; t < step;) {
            SurfaceAddress b = a;
            b.u += side < 2 ? (side == 1 ? step-1 : 0) : t;
            b.v += side >= 2 ? (side == 3 ? step-1 : 0) : t;
            int along = side < 2 ? b.v - p->origin.v : b.u - p->origin.u;
            bool outside = side == 0 ? b.u == p->origin.u : side == 1 ? b.u == p->origin.u+p->size-1 :
                           side == 2 ? b.v == p->origin.v : b.v == p->origin.v+p->size-1;
            b = FarAcross(b,side);
            int width = step;
            if (outside) {
                const EdgeRun *run = job->edges + job->first[side];
                while (along >= run->end) run++;
                width = run->step;
            }
            FarCell n;
            if (!outside) n = At(p,b);
            else if (!FarSampleCell(job->terrain, b, width, &n)) {
                land->failed = true;
                return;
            }
            if (width > step-t) width = step-t;
            int first = side == 0 || side == 3 ? t : t+width;
            int last = first == t ? t+width : t;
            Cap(land,a,step,side,first,last,c.bed,c.block);
            if (c.water > c.bed) Cap(water,a,step,side,first,last,c.water,BLOCK_WATER);
            // Test both sides of each rim. The shallow mask owns all
            // boundaries in its range, including intersections with caves.
            for (int i=0; i<c.layers.count; ++i) {
                TerrainLayer span = c.layers.spans[i];
                int rims[] = {span.low,span.high,span.waterEnd};
                int count = span.waterEnd > span.low && span.waterEnd < span.high ? 3 : 2;
                for (int j=0; j<count; ++j) {
                    int y = rims[j];
                    if ((c.air || c.flooded) && y < c.bed && y >= c.bed-1-FAR_DEPTH) continue;
                    Boundary(land,water,a,step,side,first,last,c,y);
                }
            }
            if (c.air || c.flooded) {
                for (int y=c.bed-1; y>=c.bed-1-FAR_DEPTH; --y)
                    Boundary(land,water,a,step,side,first,last,c,y);
            }
            FarWall walls[FAR_MAX_WALLS];
            int count = FarWalls(c,n,walls);
            for (int i = 0; i < count; i++) {
                FarWall wall = walls[i];
                // Transparent ocean draws do not write depth. A second,
                // submerged aquifer must not blend over the sea surface.
                if (wall.block == BLOCK_WATER && wall.high <= HOME_SEA_LEVEL+1 &&
                    wall.low < c.bed && !c.layers.cavities) continue;
                Wall(wall.block == BLOCK_WATER ? water : land,a,step,side,first,last,
                     wall.high,wall.low,wall.block);
            }
            t += width;
        }
    }
}

// Keep the root, crown extent and species of the generated tree. Projection
// in the root tangent frame lets crowns overhang adjoining faces.
static void TreeTier(Buffer *b, Vector3 center, Vector3 x, Vector3 z, Vector3 rise,
                     float taper, BlockType block)
{
    Vector3 top[4], bottom[4];
    for (int i = 0; i < 4; i++) {
        Vector3 offset = Vector3Add(Vector3Scale(x, i >= 2 ? 1 : -1),
                                    Vector3Scale(z, i == 1 || i == 2 ? 1 : -1));
        bottom[i] = Vector3Add(center,offset);
        top[i] = Vector3Add(Vector3Add(center, rise), Vector3Scale(offset, taper));
    }
    Quad(b,top[0],top[1],top[2],top[3],block,2);
    for (int i = 0; i < 4; i++) {
        int j = (i+1)%4;
        Quad(b,top[j],top[i],bottom[i],bottom[j],block,0);
    }
}

static void Trees(Buffer *b, FarPatch *p, const TerrainCubeContext *terrain)
{
    if (p->size > 64) return;
    for (int v = 0; v < p->size; v++) for (int u = 0; u < p->size; u++) {
        SurfaceAddress a = p->origin;
        a.u += u; a.v += v;
        TerrainCubeHomeTree tree;
        if (!TerrainCubeHomeTreeAt(terrain,a,&tree)) continue;
        const FloraTaxon *taxon = FloraTaxonAt(tree.taxonId);
        int ground = At(p,a).bed;
        int height = tree.bounds.maxY + 1 - tree.baseY;
        HomeTreeProfile profile = HomeTreeProfileFor(tree.taxonId, tree.shapeHash, height);
        float base = fminf(ground, tree.baseY);
        Vector3 root = Relative(b,a.face, a.u+.5f, a.v+.5f, base);
        Vector3 up = Vector3Normalize(FarPoint(a.face, a.u+.5f, a.v+.5f, base));
        Vector3 x = Vector3Subtract(Relative(b,a.face, a.u+1, a.v+.5f, base), root);
        Vector3 z = Vector3Subtract(Relative(b,a.face, a.u+.5f, a.v+1, base), root);
        float trunk = tree.baseY - base + profile.crownBase;
        float taper = 1 - (1 - profile.tipRadius / profile.radius) *
            (profile.crownBase - 1) / (profile.trunkHeight - 1);
        TreeTier(b, root, Vector3Scale(Vector3Normalize(x), profile.radius),
                 Vector3Scale(Vector3Normalize(z), profile.radius),
                 Vector3Scale(up, trunk), taper, taxon->primaryBlock);
        HomeTreeTier tiers[3];
        int count = HomeTreeCrown(tree.taxonId, tree.shapeHash, height,
            tree.bounds.maxX - tree.bounds.minX + 1, tree.bounds.maxZ - tree.bounds.minZ + 1, tiers);
        for (int i = 0; i < count; ++i) {
            HomeTreeTier t = tiers[i];
            Vector3 center = Vector3Add(root, Vector3Scale(up, tree.baseY - base + t.bottom));
            TreeTier(b, center, Vector3Scale(x, 2*t.halfU+1), Vector3Scale(z, 2*t.halfV+1),
                     Vector3Scale(up, t.top-t.bottom+1), 1, taxon->accentBlock);
        }
    }
}

// A deep seabed must not expand the water bounds all the way down to
// the cave floor. Bound each submitted mesh by its own vertices.
static void Bounds(const Buffer *buffer, Vector3 *center, float *radius)
{
    if (!buffer->count) return;
    Vector3 low = buffer->data[0].position, high = low;
    for (int i = 1; i < buffer->count; i++) {
        Vector3 point = buffer->data[i].position;
        low = Vector3Min(low,point);
        high = Vector3Max(high,point);
    }
    *center = Vector3Scale(Vector3Add(high,low),.5f);
    float max = 0;
    for (int i = 0; i < buffer->count; i++)
        max = fmaxf(max,Vector3DistanceSqr(*center,buffer->data[i].position));
    *radius = sqrtf(max)+.01f;
}

static bool Build(FarJob *job)
{
    FarPatch *p = &job->patch;
    if (!p->sampled && !SamplePatch(p, job->terrain)) return false;
    p->sampled = true;
    if (!SurfacePointFromCoordinates((SurfaceCoordinates){p->origin.face,
            p->origin.u+p->size/2, p->origin.v+p->size/2, 0}, &p->anchor)) return false;
    Buffer land = {.anchor=p->anchor}, water = {.anchor=p->anchor};
    for (int v = 0; v < p->size; v += p->step) for (int u = 0; u < p->size; u += p->step) {
        SurfaceAddress a = p->origin;
        a.u += u; a.v += v;
        Cell(&land,&water,p,a,job);
    }
    Trees(&land,p,job->terrain);
    Bounds(&land, &p->center, &p->radius);
    Bounds(&water, &p->waterCenter, &p->waterRadius);
    bool ok = Pack(&land, &job->land) && Pack(&water, &job->water);
    free(land.data);
    free(water.data);
    return ok;
}

void FarReleasePatch(FarPatch *p)
{
    if (p->solid) UnloadModel(p->terrain);
    if (p->wet) UnloadModel(p->water);
}

// The main thread owns a ticket until it publishes or cancels it. Workers
// never reference the renderer, the current contract, or a neighbor's model.
static struct {
    pthread_mutex_t lock;
    pthread_cond_t wake;
    pthread_t workers[5];
    unsigned started;
    bool stopping;
    FarJob *head, *tail;
} queue = {.lock = PTHREAD_MUTEX_INITIALIZER, .wake = PTHREAD_COND_INITIALIZER};

static void Dispose(FarJob *job)
{
    FreeMeshData(&job->land.mesh);
    FreeMeshData(&job->water.mesh);
    free(job->land.upload.data);
    free(job->water.upload.data);
    free(job->edges);
    TerrainCubeContextRelease(job->terrain);
    free(job);
}

static void *FarWorker(void *unused)
{
    (void)unused;
    for (;;) {
        pthread_mutex_lock(&queue.lock);
        while (!queue.head && !queue.stopping) pthread_cond_wait(&queue.wake, &queue.lock);
        FarJob *job = queue.head;
        if (!job) {
            pthread_mutex_unlock(&queue.lock);
            return NULL;
        }
        queue.head = job->next;
        if (!queue.head) queue.tail = NULL;
        bool cancelled = job->cancelled;
        pthread_mutex_unlock(&queue.lock);
        if (!cancelled) job->success = Build(job);
        pthread_mutex_lock(&queue.lock);
        job->done = true;
        cancelled = job->cancelled;
        pthread_mutex_unlock(&queue.lock);
        if (cancelled) Dispose(job);
    }
}

// A save loaded directly in space has no live surface contract. Build an
// independent, read-only home snapshot only when far samples are requested.
static SurfaceContract *orbitContract;
static uint64_t orbitGeneration;

const SurfaceContract *FarSurfaceContract(void)
{
    WorldSurfaceContext context = WorldCurrentSurfaceContext();
    if (orbitContract && orbitGeneration != WorldCurrentGeneration()) {
        SurfaceContractRelease(orbitContract);
        orbitContract = NULL;
    }
    if (context.kind != WORLD_SURFACE_NONE) return WorldCurrentSurfaceContract();
    if (!orbitContract) {
        WorldSurfaceSnapshot home = {.context = {
            .active = true, .kind = WORLD_SURFACE_HOME, .seed = context.seed,
            .topology = WorldTopologyForSurface(WORLD_SURFACE_HOME)
        }};
        orbitGeneration = WorldCurrentGeneration();
        orbitContract = SurfaceContractCreate(&home, TERRAIN_VARIED, orbitGeneration);
    }
    return orbitContract;
}

FarStatus FarQueuePatch(const FarPatch *patch, FarLookup lookup, FarJob **ticket)
{
    const TerrainCubeContext *terrain = SurfaceCubeContractTerrain(FarSurfaceContract());
    if (!terrain || !lookup || *ticket || patch->size > SURFACE_FACE_BLOCKS) return FAR_FAILED;
    FarJob *job = calloc(1, sizeof(*job));
    if (!job) return FAR_FAILED;
    job->terrain = TerrainCubeContextRetain((TerrainCubeContext *)terrain);
    if (!job->terrain) { free(job); return FAR_FAILED; }
    job->patch.origin = patch->origin;
    job->patch.step = patch->step;
    job->patch.size = patch->size;
    if (patch->sampled) {
        // Border changes do not invalidate this tile's immutable samples.
        memcpy(job->patch.cells, patch->cells, sizeof(patch->cells));
        job->patch.cached = patch->cached;
        job->patch.sampled = true;
    }
    int count = 0, capacity = 0;
    for (int side = 0; side < 4; side++) {
        job->first[side] = count;
        for (int t = 0; t < patch->size;) {
            SurfaceAddress a = patch->origin;
            a.u += side < 2 ? (side ? patch->size - 1 : 0) : t;
            a.v += side >= 2 ? (side == 3 ? patch->size - 1 : 0) : t;
            FarNeighbor other = lookup(FarAcross(a, side));
            if (other.size < CHUNK_SIZE) { Dispose(job); return FAR_FAILED; }
            t += other.size;
            int step = other.step ? other.step : patch->step;
            if (count > job->first[side] && job->edges[count-1].step == step) {
                job->edges[count-1].end = t;
                continue;
            }
            if (count == capacity) {
                capacity = capacity ? 2*capacity : 8;
                EdgeRun *edges = realloc(job->edges, sizeof(*edges)*capacity);
                if (!edges) { Dispose(job); return FAR_FAILED; }
                job->edges = edges;
            }
            job->edges[count++] = (EdgeRun){t, step};
        }
    }
    if (!queue.started) {
        while (queue.started < sizeof(queue.workers)/sizeof(*queue.workers) &&
               pthread_create(&queue.workers[queue.started], NULL, FarWorker, NULL) == 0)
            queue.started++;
    }
    *ticket = job;
    if (!queue.started) {
        job->success = Build(job);
        job->done = true;
        return FAR_READY;
    }
    pthread_mutex_lock(&queue.lock);
    if (queue.tail) queue.tail->next = job;
    else queue.head = job;
    queue.tail = job;
    pthread_cond_signal(&queue.wake);
    pthread_mutex_unlock(&queue.lock);
    return FAR_PENDING;
}

FarStatus FarPublishPatch(FarPatch *patch, FarJob **ticket, bool borderChanged)
{
    FarJob *job = *ticket;
    pthread_mutex_lock(&queue.lock);
    bool done = job->done;
    pthread_mutex_unlock(&queue.lock);
    if (!done) return FAR_PENDING;
    *ticket = NULL;
    FarPatch *next = &job->patch;
    bool valid = job->success && TerrainCubeContextGeneration(job->terrain) == WorldCurrentGeneration();
    if (valid && borderChanged) {
        // Neighbors moved during sampling. Keep only the immutable interior
        // and queue the new edge layout without a second disk round trip.
        memcpy(patch->cells, next->cells, sizeof(patch->cells));
        patch->sampled = true;
        patch->cached = next->cached;
        Dispose(job);
        return FAR_PENDING;
    }
    bool ok = valid && Upload(&job->land, &next->terrain, &next->solid, next) &&
              Upload(&job->water, &next->water, &next->wet, next);
    if (ok) {
        FarReleasePatch(patch);
        *patch = *next;
    } else FarReleasePatch(next);
    Dispose(job);
    return ok ? FAR_READY : FAR_FAILED;
}

void FarCancelPatch(FarJob **ticket)
{
    FarJob *job = *ticket;
    if (!job) return;
    *ticket = NULL;
    pthread_mutex_lock(&queue.lock);
    job->cancelled = true;
    bool done = job->done;
    pthread_mutex_unlock(&queue.lock);
    if (done) Dispose(job);
}

// The renderer has already cancelled every outstanding ticket.
void FarStopWorkers(void)
{
    pthread_mutex_lock(&queue.lock);
    queue.stopping = true;
    pthread_cond_broadcast(&queue.wake);
    pthread_mutex_unlock(&queue.lock);
    for (unsigned i = 0; i < queue.started; i++) pthread_join(queue.workers[i], NULL);
    queue.started = 0;
    queue.stopping = false;
    SurfaceContractRelease(orbitContract);
    orbitContract = NULL;
}
