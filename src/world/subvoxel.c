#include "world/subvoxel_internal.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct Tile {
    uint16_t material[SUBVOXEL_COUNT];
    uint32_t owner[SUBVOXEL_COUNT];
} Tile;

/* Each edit copies the sorted index and only the tiles it touches. A NULL
 * before pointer means the parent was supplied by the background before. */
typedef struct Entry {
    SubvoxelPos parent;
    Tile *tile, *before;
} Entry;

struct SubvoxelVolume {
    SubvoxelBase base;
    void *context;
    Entry *entries;
    size_t count;
    uint64_t revision;
};

struct SubvoxelEdit {
    SubvoxelVolume next;
    size_t capacity;
    bool touched;
};

static int ParentAxis(int i)
{
    return i / SUBVOXEL_SIDE - (i % SUBVOXEL_SIDE < 0);
}

int SubvoxelSplit(SubvoxelPos p, SubvoxelPos *parent)
{
    *parent = (SubvoxelPos){ ParentAxis(p.x), ParentAxis(p.y), ParentAxis(p.z) };
    int x = p.x - parent->x * SUBVOXEL_SIDE;
    int y = p.y - parent->y * SUBVOXEL_SIDE;
    int z = p.z - parent->z * SUBVOXEL_SIDE;
    return (y * SUBVOXEL_SIDE + z) * SUBVOXEL_SIDE + x;
}

SubvoxelVolume *SubvoxelCreate(SubvoxelBase base, void *context)
{
    SubvoxelVolume *v = calloc(1, sizeof(*v));
    if (v) {
        v->base = base;
        v->context = context;
    }
    return v;
}

static void ReleaseIndex(SubvoxelVolume *v, bool discardCurrent)
{
    for (size_t i = 0; i < v->count; ++i) {
        Entry e = v->entries[i];
        if (e.tile != e.before) free(discardCurrent ? e.tile : e.before);
    }
    free(v->entries);
}

void SubvoxelDestroy(SubvoxelVolume *v)
{
    if (!v) return;
    for (size_t i = 0; i < v->count; ++i) {
        Entry e = v->entries[i];
        if (e.before != e.tile) free(e.before);
        free(e.tile);
    }
    free(v->entries);
    free(v);
}

uint64_t SubvoxelRevision(const SubvoxelVolume *v)
{
    return v->revision;
}
size_t SubvoxelParentCount(const SubvoxelVolume *v)
{
    return v->count;
}

static int Compare(SubvoxelPos a, SubvoxelPos b)
{
    if (a.y != b.y) return a.y - b.y;
    if (a.z != b.z) return a.z - b.z;
    return a.x - b.x;
}

static size_t Find(const SubvoxelVolume *v, SubvoxelPos parent)
{
    size_t lo = 0, hi = v->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (Compare(v->entries[mid].parent, parent) < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

static bool Background(const SubvoxelVolume *v, SubvoxelPos parent, WorldCell *out)
{
    *out = (WorldCell){ BLOCK_AIR, 0 };
    if (v->base && !v->base(v->context, parent, out)) return false;
    return WorldCellIsValid(*out);
}

bool SubvoxelRead(const SubvoxelVolume *v, SubvoxelPos p, SubvoxelValue *out)
{
    SubvoxelPos parent;
    int i = SubvoxelSplit(p, &parent);
    size_t k = Find(v, parent);
    if (k < v->count && Compare(v->entries[k].parent, parent) == 0) {
        const Tile *tile = v->entries[k].tile;
        *out = (SubvoxelValue){ tile->material[i], tile->owner[i] };
        return true;
    }
    WorldCell cell;
    if (!Background(v, parent, &cell)) return false;
    *out = (SubvoxelValue){ cell.block, 0 };
    return true;
}

static bool Reserve(SubvoxelEdit *edit, size_t capacity)
{
    if (capacity <= edit->capacity) return true;
    if (capacity > SIZE_MAX / sizeof(Entry)) return false;
    Entry *entries = realloc(edit->next.entries, capacity * sizeof(Entry));
    if (!entries) return false;
    edit->next.entries = entries;
    edit->capacity = capacity;
    return true;
}

bool SubvoxelWrite(SubvoxelEdit *edit, SubvoxelPos p, SubvoxelValue value)
{
    SubvoxelVolume *v = &edit->next;
    SubvoxelPos parent;
    int i = SubvoxelSplit(p, &parent);
    size_t k = Find(v, parent);
    if (k == v->count || Compare(v->entries[k].parent, parent) != 0) {
        WorldCell cell;
        if (!Background(v, parent, &cell) || cell.waterVolume) return false;
        if (v->count == edit->capacity && !Reserve(edit, v->count * 2 + 1)) return false;
        Tile *tile = calloc(1, sizeof(*tile));
        if (!tile) return false;
        for (int j = 0; j < SUBVOXEL_COUNT; ++j) tile->material[j] = cell.block;
        memmove(v->entries + k + 1, v->entries + k, (v->count - k) * sizeof(Entry));
        v->entries[k] = (Entry){ parent, tile, NULL };
        ++v->count;
    }
    Entry *e = &v->entries[k];
    if (e->tile == e->before) {
        Tile *copy = malloc(sizeof(*copy));
        if (!copy) return false;
        *copy = *e->tile;
        e->tile = copy;
    }
    e->tile->material[i] = value.material;
    e->tile->owner[i] = value.material == BLOCK_AIR ? 0 : value.owner;
    edit->touched = true;
    return true;
}

static bool Begin(const SubvoxelVolume *v, SubvoxelEdit *edit)
{
    *edit =
        (SubvoxelEdit){ .next = { .base = v->base, .context = v->context, .revision = v->revision + 1 } };
    if (!Reserve(edit, v->count)) return false;
    for (size_t i = 0; i < v->count; ++i) {
        Entry e = v->entries[i];
        e.before = e.tile;
        edit->next.entries[i] = e;
    }
    edit->next.count = v->count;
    return true;
}

static bool Finish(SubvoxelVolume *v, SubvoxelEdit *edit, bool ok)
{
    if (ok && edit->touched) {
        ReleaseIndex(v, false);
        *v = edit->next;
    } else {
        ReleaseIndex(&edit->next, true);
    }
    return ok;
}

static bool Valid(SubvoxelValue value)
{
    return WorldCellBlockIsValid(value.material) && value.material != BLOCK_WATER;
}

bool SubvoxelApply(SubvoxelVolume *v, SubvoxelBox clip, const SubvoxelShape *shapes, size_t count)
{
    SubvoxelEdit edit;
    if (!SubvoxelBoundsValid(clip) || (!shapes && count) || !Begin(v, &edit)) return false;
    for (size_t i = 0; i < count; ++i) {
        if (!Valid(shapes[i].value) || !SubvoxelRasterize(&edit, clip, &shapes[i]))
            return Finish(v, &edit, false);
    }
    return Finish(v, &edit, true);
}

bool SubvoxelSet(SubvoxelVolume *v, SubvoxelPos p, SubvoxelValue value)
{
    SubvoxelEdit edit;
    if (!Valid(value) || !Begin(v, &edit)) return false;
    return Finish(v, &edit, SubvoxelWrite(&edit, p, value));
}

bool SubvoxelReplayRemovals(SubvoxelVolume *v, const SubvoxelRemoval *cells,
                             size_t count, bool forward)
{
    SubvoxelEdit edit;
    if (!cells || !count || !Begin(v, &edit)) return false;
    for (size_t i = 0; i < count; ++i) {
        SubvoxelValue value = forward ? (SubvoxelValue){ 0 } : cells[i].previous;
        if (!SubvoxelWrite(&edit, cells[i].pos, value)) return Finish(v, &edit, false);
    }
    return Finish(v, &edit, true);
}

bool SubvoxelUndo(SubvoxelVolume *v)
{
    size_t keep = 0;
    bool changed = false;
    for (size_t i = 0; i < v->count; ++i) {
        Entry e = v->entries[i];
        if (e.tile != e.before) {
            free(e.tile);
            e.tile = e.before;
            changed = true;
        }
        if (e.tile) v->entries[keep++] = e;
    }
    v->count = keep;
    if (changed) ++v->revision;
    return changed;
}

bool SubvoxelVisitFaces(const SubvoxelVolume *v, SubvoxelBox bounds, SubvoxelFaceVisitor visit,
                        void *context)
{
    static const SubvoxelPos normals[] = { { -1, 0, 0 }, { 1, 0, 0 },  { 0, -1, 0 },
                                           { 0, 1, 0 },  { 0, 0, -1 }, { 0, 0, 1 } };
    SubvoxelPos lo = bounds.min, hi = bounds.max;
    if (!visit || !SubvoxelBoundsValid(bounds) || lo.x == INT_MIN || lo.y == INT_MIN || lo.z == INT_MIN)
        return false;
    for (int y = lo.y; y < hi.y; ++y)
        for (int z = lo.z; z < hi.z; ++z)
            for (int x = lo.x; x < hi.x; ++x) {
                SubvoxelPos p = { x, y, z };
                SubvoxelValue value, neighbor;
                if (!SubvoxelRead(v, p, &value)) return false;
                if (value.material == BLOCK_AIR) continue;
                for (int i = 0; i < 6; ++i) {
                    SubvoxelPos n = normals[i], q = { x + n.x, y + n.y, z + n.z };
                    if (!SubvoxelRead(v, q, &neighbor)) return false;
                    if (neighbor.material == BLOCK_AIR && !visit(context, p, n, value)) return false;
                }
            }
    return true;
}
