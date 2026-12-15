#include "world/subvoxel_scene.h"
#include "core/config.h"
#include "world/subvoxel_internal.h"
#include "world/block_edits.h"
#include "world/world_environment.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Recipe 1. The persisted fine coordinates refer to this exact layout. */
static const SubvoxelBox bounds = {{-52, -8, -18}, {52, 48, 18}};
static const SubvoxelShape recipe[] = {
    {SUBVOXEL_BOX, {BLOCK_DRESSED_STONE, 0}, .geometry.box = {{-52, -8, -18}, {52, 0, 18}}},
    /* Slender birch and a wider, forked oak. */
    {SUBVOXEL_SEGMENT, {BLOCK_BIRCH_LOG, 1}, .geometry.segment = {{-42, 0, 0}, {-41, 38, 0}, 2.5, 1}},
    {SUBVOXEL_SEGMENT, {BLOCK_BIRCH_LOG, 1}, .geometry.segment = {{-41, 21, 0}, {-47, 30, 1}, 1, .5}},
    {SUBVOXEL_SEGMENT, {BLOCK_BIRCH_LOG, 1}, .geometry.segment = {{-41, 26, 0}, {-35, 35, -2}, 1, .5}},
    {SUBVOXEL_SEGMENT, {BLOCK_OAK_LOG, 2}, .geometry.segment = {{-22, 0, 0}, {-21, 38, 1}, 7, 2}},
    {SUBVOXEL_SEGMENT, {BLOCK_OAK_LOG, 2}, .geometry.segment = {{-21, 19, 0}, {-11, 34, 3}, 3, 1}},
    {SUBVOXEL_SEGMENT, {BLOCK_OAK_LOG, 2}, .geometry.segment = {{-21, 26, 1}, {-31, 38, -2}, 2.5, .75}},
    {SUBVOXEL_SEGMENT, {BLOCK_OAK_LOG, 2}, .geometry.segment = {{-22, 7, 0}, {-31, 0, 6}, 4, 1.5}},
    {SUBVOXEL_SEGMENT, {BLOCK_OAK_LOG, 2}, .geometry.segment = {{-22, 7, 0}, {-15, 0, 9}, 4, 1.5}},
    {SUBVOXEL_SEGMENT, {BLOCK_OAK_LOG, 2}, .geometry.segment = {{-22, 7, 0}, {-19, 0, -10}, 4, 1.5}},
    /* Tunnel and window pierce the entire object. */
    {SUBVOXEL_ELLIPSOID, {BLOCK_STONE, 3}, .geometry.ellipsoid = {{4, 9, 0}, {14, 12, 10}}},
    {SUBVOXEL_ELLIPSOID, {BLOCK_AIR, 0}, .geometry.ellipsoid = {{4, 10, 0}, {5, 5, 24}}},
    {SUBVOXEL_BOX, {BLOCK_BRICK, 4}, .geometry.box = {{21, 0, -2}, {49, 27, 2}}},
    {SUBVOXEL_BOX, {BLOCK_AIR, 0}, .geometry.box = {{27, 8, -2}, {43, 21, 2}}},
};

typedef struct SceneState {
    SubvoxelScene view;
    SubvoxelVolume *volume;
    Vector2 map;
    float height, yaw;
    SubvoxelRemoval *journal;
    unsigned count, length;
} SceneState;

static SceneState live;
static uint64_t revision;

const SubvoxelScene *SubvoxelSceneCurrent(void)
{
    return live.volume && WorldCurrentDimension() == WORLD_DIMENSION_HOME ? &live.view : NULL;
}

static void Release(SceneState *s)
{
    SubvoxelDestroy(s->volume);
    free(s->journal);
    *s = (SceneState){0};
}

static void Install(SceneState next)
{
    if (live.volume) WorldForgetSubvoxelEdits();
    Release(&live);
    live = next;
    live.view.revision = ++revision;
}

void SubvoxelSceneClear(void)
{
    Install((SceneState){0});
}

static bool Build(SceneState *s)
{
    if (!isfinite(s->map.x) || !isfinite(s->map.y) || !isfinite(s->yaw) || !isfinite(s->height) ||
        fabsf(s->map.x) > SURFACE_EQUATOR_BLOCKS || fabsf(s->map.y) > SURFACE_POLE_TO_POLE_BLOCKS ||
        s->height < 0 || s->height > SURFACE_MAX_Y_EXCLUSIVE - 6)
        return false;
    SurfaceMapProjection geo = SurfaceProjectMapCoordinates(s->map.x, s->map.y);
    SurfacePose pose;
    if (geo.northDirection < 0 ||
        !SurfacePoseFromGeographic(0, geo.longitude, geo.latitude, s->height, s->yaw, 0, &pose) ||
        !SurfacePoseBasis(&pose, &s->view.basis))
        return false;
    s->volume = SubvoxelCreate(NULL, NULL);
    if (!s->volume || !SubvoxelApply(s->volume, bounds, recipe, sizeof(recipe) / sizeof(*recipe))) {
        Release(s);
        return false;
    }
    s->view.volume = s->volume;
    s->view.bounds = bounds;
    s->view.radius = (double)SURFACE_RADIUS_BLOCKS + s->height;
    return true;
}

bool SubvoxelScenePlace(Vector2 map, float height, float yaw)
{
    SceneState next = {.map = map, .height = height, .yaw = yaw};
    if (WorldCurrentDimension() != WORLD_DIMENSION_HOME || !Build(&next)) return false;
    Install(next);
    return true;
}

bool SubvoxelSceneReplay(unsigned begin, unsigned end, bool forward)
{
    if (!live.volume || begin >= end || end > live.length || live.count != (forward ? begin : end) ||
        !SubvoxelReplayRemovals(live.volume, live.journal + begin, end - begin, forward))
        return false;
    live.count = forward ? end : begin;
    live.view.revision = ++revision;
    return true;
}

static bool Inside(SubvoxelPos p)
{
    return p.x >= bounds.min.x && p.y >= bounds.min.y && p.z >= bounds.min.z && p.x < bounds.max.x &&
           p.y < bounds.max.y && p.z < bounds.max.z;
}

static unsigned Remove(SubvoxelBox box, uint32_t owner)
{
    SubvoxelPos a = box.min, b = box.max;
    if (!SubvoxelSceneCurrent() || !Inside(a) || a.x >= b.x || a.y >= b.y || a.z >= b.z ||
        b.x > bounds.max.x || b.y > bounds.max.y || b.z > bounds.max.z)
        return 0;
    unsigned capacity = (b.x - a.x) * (b.y - a.y) * (b.z - a.z);
    SubvoxelRemoval *cells = malloc(capacity * sizeof(*cells));
    if (!cells) return 0;
    unsigned n = 0;
    for (int y = a.y; y < b.y; ++y)
        for (int z = a.z; z < b.z; ++z)
            for (int x = a.x; x < b.x; ++x) {
                SubvoxelPos p = {x, y, z};
                SubvoxelValue v;
                if (!SubvoxelRead(live.volume, p, &v)) {
                    free(cells);
                    return 0;
                }
                if (v.material && (!owner || v.owner == owner)) cells[n++] = (SubvoxelRemoval){p, v};
            }
    unsigned start = live.count, end = start + n;
    /* Reserve before publishing. Keep the redo tail intact on any failure. */
    if (end > live.length) {
        SubvoxelRemoval *journal = realloc(live.journal, end * sizeof(*journal));
        if (!journal) {
            free(cells);
            return 0;
        }
        live.journal = journal;
    }
    if (!n || !SubvoxelReplayRemovals(live.volume, cells, n, true)) {
        free(cells);
        return 0;
    }
    memcpy(live.journal + start, cells, n * sizeof(*cells));
    free(cells);
    live.length = live.count = end;
    live.view.revision = ++revision;
    WorldRecordSubvoxelEdit(start, end);
    return n;
}

unsigned SubvoxelSceneCarve(SubvoxelBox box)
{
    return Remove(box, 0);
}

unsigned SubvoxelSceneCut(SubvoxelHit hit, bool section)
{
    SubvoxelPos p = hit.cell;
    SubvoxelValue v;
    if (!live.volume || hit.revision != live.view.revision || !Inside(p) ||
        !SubvoxelRead(live.volume, p, &v) || !v.material || v.owner != hit.value.owner ||
        v.material != hit.value.material)
        return 0;
    if (section && v.owner && (v.material == BLOCK_OAK_LOG || v.material == BLOCK_BIRCH_LOG)) {
        SubvoxelPos parent;
        SubvoxelSplit(p, &parent);
        SubvoxelBox band = bounds;
        band.min.y = parent.y * SUBVOXEL_SIDE;
        band.max.y = band.min.y + SUBVOXEL_SIDE;
        return Remove(band, v.owner);
    }
    return Remove((SubvoxelBox){p, {p.x + 1, p.y + 1, p.z + 1}}, 0);
}

/* Little-endian binary32 anchor and unique local cell indices. The recipe
 * supplies the original value, so neither native structs nor undo data leak. */
static bool WriteWord(FILE *f, uint32_t word)
{
    for (int i = 0; i < 4; i++)
        if (fputc((word >> (8 * i)) & 255, f) == EOF) return false;
    return true;
}
static bool ReadWord(FILE *f, uint32_t *word)
{
    unsigned char b[4];
    if (fread(b, 1, 4, f) != 4) return false;
    *word = b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    return true;
}

bool SubvoxelSceneSave(FILE *file)
{
    if (!file || fwrite("SUBVOX01", 1, 8, file) != 8 || !WriteWord(file, live.volume ? 1 : 0))
        return false;
    if (!live.volume) return true;
    float anchor[] = {live.map.x, live.map.y, live.height, live.yaw};
    for (int i = 0; i < 4; ++i) {
        uint32_t bits;
        memcpy(&bits, anchor + i, sizeof(bits));
        if (!WriteWord(file, bits)) return false;
    }
    if (!WriteWord(file, live.count)) return false;
    for (unsigned i = 0; i < live.count; ++i) {
        SubvoxelPos p = live.journal[i].pos;
        uint32_t index = ((p.y - bounds.min.y) * (bounds.max.z - bounds.min.z) + p.z - bounds.min.z) *
                             (bounds.max.x - bounds.min.x) +
                         p.x - bounds.min.x;
        if (!WriteWord(file, index)) return false;
    }
    return true;
}

static bool ReadJournal(FILE *file, SceneState *s)
{
    unsigned width = bounds.max.x - bounds.min.x, depth = bounds.max.z - bounds.min.z;
    unsigned limit = width * depth * (bounds.max.y - bounds.min.y);
    uint32_t count;
    if (!ReadWord(file, &count) || count > limit) return false;
    if (!count) return true;
    s->journal = calloc(count, sizeof(*s->journal));
    if (!s->journal) return false;
    unsigned char *seen = calloc(limit, 1);
    if (!seen) return false;
    for (unsigned i = 0; i < count; ++i) {
        uint32_t k;
        if (!ReadWord(file, &k) || k >= limit || seen[k]) break;
        seen[k] = 1;
        SubvoxelPos p = {bounds.min.x + (int)(k % width), bounds.min.y + (int)(k / width / depth),
                         bounds.min.z + (int)(k / width % depth)};
        SubvoxelValue v;
        if (!SubvoxelRead(s->volume, p, &v) || !v.material) break;
        s->journal[s->count++] = (SubvoxelRemoval){p, v};
    }
    free(seen);
    s->length = s->count;
    return s->count == count && SubvoxelReplayRemovals(s->volume, s->journal, count, true);
}

bool SubvoxelSceneLoad(FILE *file)
{
    char magic[8];
    uint32_t version;
    if (!file || fread(magic, 1, 8, file) != 8 || memcmp(magic, "SUBVOX01", 8) ||
        !ReadWord(file, &version) || version > 1)
        return false;
    SceneState next = {0};
    if (version) {
        float *anchor[] = {&next.map.x, &next.map.y, &next.height, &next.yaw};
        for (int i = 0; i < 4; ++i) {
            uint32_t bits;
            if (!ReadWord(file, &bits)) return false;
            memcpy(anchor[i], &bits, sizeof(bits));
        }
        if (!Build(&next) || !ReadJournal(file, &next)) {
            Release(&next);
            return false;
        }
    }
    Install(next);
    return true;
}
