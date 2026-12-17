#define _POSIX_C_SOURCE 200809L
#include "world/surface_far_internal.h"
#include "world/terrain_cube_internal.h"

#include <fcntl.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// Bounded, disposable, direct-mapped cache. Only deterministic column samples
// live here. Edits and their neighbors always take the exact column path.
// A collision, interrupted write or concurrent replacement is a cache miss.
typedef struct SampleRecord {
    uint32_t key[13];
    char sampler[64];
    FarCell cells[16 * 16];
    uint32_t checksum;
} SampleRecord;

// Record layout only. The build fingerprints the generator independently.
enum { SAMPLE_REVISION = 29 };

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

bool FarSamplePatch(FarPatch *p, const TerrainCubeContext *terrain, const char *sampler)
{
    if (!p || !terrain || p->step <= 0 || p->size <= 0 || p->size % p->step ||
        p->size / p->step > 16) return false;
    WorldSurfaceContext world = TerrainCubeContextSnapshot(terrain)->context;
    if (p->origin.bodyId != world.bodyId) return false;
    uint64_t identity = TerrainCubeContextSampleIdentity(terrain);
    SampleRecord record = {.key = {SAMPLE_REVISION, TERRAIN_GENERATION_CUBE, world.seed, world.bodyId,
        world.topology.kind, world.topology.version, p->origin.face, p->origin.u,
        p->origin.v, p->size, p->step, (uint32_t)identity, (uint32_t)(identity >> 32)}};
    p->cached = false;
    int fd = -1;
    if (sampler && strlen(sampler) == sizeof(record.sampler)) {
        memcpy(record.sampler, sampler, sizeof(record.sampler));
        pthread_once(&cacheOnce, OpenCache);
        fd = cacheFile;
    }
    // A digest prefix spreads different builds across the same bounded
    // file. Only the full digest can validate a record at a colliding slot.
    size_t slotKey = offsetof(SampleRecord, sampler) + 8;
    off_t offset = (Hash(&record, slotKey) % 16381u)*sizeof(record);
    SampleRecord prior;
    if (fd >= 0 && pread(fd, &prior, sizeof(prior), offset) == sizeof(prior) &&
        !memcmp(&record, &prior, offsetof(SampleRecord, cells)) &&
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
