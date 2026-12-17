#include "app/game_debug_topology.h"

#include "app/game_runtime.h"
#include "core/debug_control.h"
#include "gameplay/player.h"
#include "gameplay/player_motion.h"
#include "gameplay/player_state.h"
#include "world/chunks.h"
#include "world/block_types.h"
#include "world/surface_topology.h"
#include "presentation/homeworld_map.h"
#include "world/world_state.h"
#include "app/game_world_transition.h"
#include "app/game_internal.h"
#include "world/world_surface_snapshot.h"
#include "world/surface_contract.h"
#include "world/surface_pose.h"
#include "world/monument.h"

#include <math.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

typedef struct GameDebugTopologyInfo {
    uint32_t bodyId;
    Vector2 canonical;
    SurfaceMapProjection projection;
    SurfaceMapCell canonicalCell;
    bool longitudeAlias;
    bool northPoleAlias;
    bool southPoleAlias;
    ChunkCanonicalIdentityStats chunks;
    WorldSurfaceRebaseEvent lastRebase;
} GameDebugTopologyInfo;

static bool SurfaceAliasMatches(uint32_t bodyId, Vector2 canonical,
                                float aliasX, float aliasZ)
{
    SurfaceSpatialKey expected = SurfaceSpatialKeyFromMapCoordinates(
        bodyId, canonical.x, canonical.y, 0);
    SurfaceSpatialKey alias = SurfaceSpatialKeyFromMapCoordinates(
        bodyId, aliasX, aliasZ, 0);
    return SurfaceSpatialKeyEqual(expected, alias);
}

static GameDebugTopologyInfo TopologyAt(const GameRuntime *game)
{
    float mapX = (float)WorldSurfaceMapOriginX() + game->player.position.x;
    float mapZ = (float)WorldSurfaceMapOriginZ() + game->player.position.z;
    SurfaceMapProjection projection = SurfaceProjectMapCoordinates(mapX, mapZ);
    Vector2 canonical = SurfaceCanonicalMapPosition(mapX, mapZ, NULL);
    SurfaceMapCell canonicalCell = SurfaceCanonicalMapCell(mapX, mapZ);
    const float halfEquator = (float)SURFACE_EQUATOR_BLOCKS * 0.5f;
    const float poleToPole = (float)SURFACE_POLE_TO_POLE_BLOCKS;
    uint32_t bodyId = WorldCurrentSurfaceId();
    WorldSurfaceRebaseEvent lastRebase = WorldLastSurfaceRebaseEvent();
    if (lastRebase.bodyId != bodyId) lastRebase.valid = false;
    return (GameDebugTopologyInfo){
        .bodyId = bodyId,
        .canonical = canonical,
        .projection = projection,
        .canonicalCell = canonicalCell,
        .longitudeAlias = SurfaceAliasMatches(
            bodyId, canonical,
            canonical.x + (float)SURFACE_EQUATOR_BLOCKS, canonical.y),
        .northPoleAlias = SurfaceAliasMatches(
            bodyId, canonical, canonical.x + halfEquator,
            poleToPole - canonical.y),
        .southPoleAlias = SurfaceAliasMatches(
            bodyId, canonical, canonical.x + halfEquator,
            -poleToPole - canonical.y),
        .chunks = ChunksGetCanonicalIdentityStats(),
        .lastRebase = lastRebase
    };
}

static bool DslBool(DebugDslValue *outValue, bool value)
{
    *outValue = (DebugDslValue){
        .type = DEBUG_DSL_VALUE_BOOL,
        .as.boolean = value
    };
    return true;
}

static bool DslNumber(DebugDslValue *outValue, double value)
{
    *outValue = (DebugDslValue){
        .type = DEBUG_DSL_VALUE_NUMBER,
        .as.number = value
    };
    return true;
}

static bool DslVec3(DebugDslValue *outValue, Vector3 value)
{
    *outValue = (DebugDslValue){
        .type = DEBUG_DSL_VALUE_VEC3,
        .as.vec3 = { value.x, value.y, value.z }
    };
    return true;
}

void GameDebugTopologyReply(GameRuntime *game)
{
    GameDebugTopologyInfo info = TopologyAt(game);
    if (!info.lastRebase.valid) {
        DebugControlReply(
            &game->debugControl,
            "DEBUG_CONTROL world topology ok body=%u canonical=%.6f,%.6f "
            "longitude=%.9f latitude=%.9f north_sign=%.0f "
            "aliases=longitude:%d,north:%d,south:%d "
            "loaded_canonical_chunks=%d duplicate_canonical_chunks=%d "
            "last_rebase=none\n",
            info.bodyId, info.canonical.x, info.canonical.y,
            info.projection.longitude, info.projection.latitude,
            info.projection.northDirection,
            info.longitudeAlias ? 1 : 0, info.northPoleAlias ? 1 : 0,
            info.southPoleAlias ? 1 : 0, info.chunks.unique,
            info.chunks.duplicates);
        return;
    }
    DebugControlReply(
        &game->debugControl,
        "DEBUG_CONTROL world topology ok body=%u canonical=%.6f,%.6f "
        "longitude=%.9f latitude=%.9f north_sign=%.0f "
        "aliases=longitude:%d,north:%d,south:%d "
        "loaded_canonical_chunks=%d duplicate_canonical_chunks=%d "
        "last_rebase=sequence:%llu,from:%.6f,%.6f,to:%.6f,%.6f,north:%.0f\n",
        info.bodyId, info.canonical.x, info.canonical.y,
        info.projection.longitude, info.projection.latitude,
        info.projection.northDirection,
        info.longitudeAlias ? 1 : 0, info.northPoleAlias ? 1 : 0,
        info.southPoleAlias ? 1 : 0, info.chunks.unique,
        info.chunks.duplicates,
        (unsigned long long)info.lastRebase.sequence,
        info.lastRebase.previous.x, info.lastRebase.previous.y,
        info.lastRebase.canonical.x, info.lastRebase.canonical.y,
        info.lastRebase.northDirection);
}

static bool MonumentField(const GameRuntime *game, const char *field, DebugDslValue *value)
{
    const MonumentAtlas *atlas = WorldIsSurfaceActive() ?
        SurfaceContractMonuments(WorldCurrentSurfaceContract()) : NULL;
    if (!strcmp(field,"count")) return DslNumber(value,atlas ? atlas->count : 0);
    const MonumentSite *nearest = NULL;
    SurfacePose pose;
    double distance = INFINITY;
    if (atlas && PlayerSurfacePoseFromLocal(game->player.position,&pose)) {
        for (int i=0; i<atlas->count; ++i) {
            const MonumentSite *s = &atlas->sites[i];
            double d = SurfaceVectorLength(SurfaceVectorSubtract(s->frame.origin,pose.position));
            if (d<distance) {
                distance = d;
                nearest = s;
            }
        }
    }
    if (!strcmp(field,"kind")) {
        *value = (DebugDslValue){.type=DEBUG_DSL_VALUE_STRING};
        value->as.string = nearest ? MonumentName(nearest->kind) : "none";
        return true;
    }
    if (!strcmp(field,"key")) return DslNumber(value,nearest ? nearest->key : 0);
    if (!strcmp(field,"span")) return DslNumber(value,nearest ? nearest->span : 0);
    if (!strcmp(field,"datum")) return DslNumber(value,nearest ? nearest->datum : 0);
    if (!strcmp(field,"local")) return DslVec3(value,nearest ?
        SurfacePointToLocal(&nearest->frame,pose.position) : (Vector3){0});
    return false;
}

static bool MapField(const char *field, DebugDslValue *value)
{
    HomeWorldMapSelection point = HomeWorldMapSelectedPoint();
    if (!strcmp(field,"slice")) {
        *value = (DebugDslValue){.type=DEBUG_DSL_VALUE_STRING};
        value->as.string = point.slice;
        return true;
    }
    if (!strcmp(field,"view")) return DslVec3(value,point.view);
    if (!strcmp(field,"relief")) return DslBool(value,point.relief);
    if (!strcmp(field,"azimuth")) return DslNumber(value,point.azimuth);
    if (!strcmp(field,"tilt")) return DslNumber(value,point.tilt);
    if (!strcmp(field,"rasters")) return DslNumber(value,point.rasters);
    if (!strcmp(field,"projections")) return DslNumber(value,point.projections);
    if (!strcmp(field,"focus")) return DslVec3(value,point.focus);
    if (!strcmp(field,"target")) return DslVec3(value,point.target);
    if (!strcmp(field,"zooming")) return DslBool(value,point.zooming);
    if (!strcmp(field,"contours")) return DslNumber(value,point.contours);
    if (!strcmp(field,"interval")) return DslNumber(value,point.interval);
    if (!strcmp(field,"geology")) return DslBool(value,point.geology);
    if (!strcmp(field,"sampled")) return DslBool(value,point.sampled);
    if (!strcmp(field,"sample")) {
        *value = (DebugDslValue){.type=DEBUG_DSL_VALUE_STRING,
            .as.string=point.sampled ? BlockName(point.sample) : "none"};
        return true;
    }
    if (!strcmp(field,"depth")) return DslNumber(value,point.sampled ? point.depth : -1);
    if (!strcmp(field,"sample_y")) return DslNumber(value,point.sampled ? point.sampleY : 0);
    if (!strcmp(field,"moisture")) return DslNumber(value,point.sampled ? point.moisture : -1);
    if (!strcmp(field,"hardness"))
        return DslNumber(value,point.sampled ? BlockMaterialFor(point.sample)->hardness : -1);
    if (!strcmp(field,"density"))
        return DslNumber(value,point.sampled ? BlockMaterialFor(point.sample)->densityKgM3 : -1);
    if (!strcmp(field,"present")) return DslBool(value,point.present);
    if (!strcmp(field,"shaft")) return DslBool(value,point.shaft);
    if (!strcmp(field,"point")) {
        SurfaceAddress a = point.address;
        return DslVec3(value,HomeWorldMapIsOpen() ? (Vector3){a.face,a.u,a.v} : (Vector3){-1,-1,-1});
    }
    if (!strcmp(field,"span"))
        return DslVec3(value,(Vector3){point.span.low,point.span.waterEnd,point.span.high});
    return false;
}

bool GameDebugTopologyDslResolve(const GameRuntime *game, const char *name,
                                 DebugDslValue *outValue)
{
    if (!game || !name || !outValue ||
        (strncmp(name, "world.", 6u) != 0 &&
         strncmp(name, "weather.", 8u) != 0 &&
         strncmp(name, "ecology.", 8u) != 0)) {
        return false;
    }
    if (!strncmp(name,"world.map_",10)) return MapField(name+10,outValue);
    if (!strncmp(name,"world.monument_",15)) return MonumentField(game,name+15,outValue);
    if (!strcmp(name, "world.cube_cell")) {
        // Resolve the actor before any projection onto the map. The two
        // sides of an edge may map to neighbouring float coordinates.
        Vector3 cell = {-1, -1, -1};
        SurfacePose pose;
        SurfaceAddress address;
        const SurfaceContract *contract = WorldCurrentSurfaceContract();
        if (WorldIsSurfaceDimension(WorldCurrentDimension()) &&
            SurfaceContractSupportsPhysicalPose(contract) &&
            PlayerSurfacePoseFromLocal(game->player.position, &pose) &&
            SurfaceCellFromPoint(SurfaceContractBodyId(contract), pose.position, &address)) {
            cell = (Vector3){(float)address.face, (float)address.u, (float)address.v};
        }
        return DslVec3(outValue, cell);
    }
    if (strcmp(name, "world.surface_topology") == 0 ||
        strcmp(name, "world.surface_topology_version") == 0) {
        SurfaceTopologyVersion topology = WorldCurrentSurfaceContext().topology;
        // Nether is backed by Home terrain but is not a surface dimension.
        if (!WorldIsSurfaceDimension(WorldCurrentDimension())) {
            topology = (SurfaceTopologyVersion){ SURFACE_TOPOLOGY_NONE, 0u };
        }
        if (strcmp(name, "world.surface_topology_version") == 0) {
            return DslNumber(outValue, topology.version);
        }
        *outValue = (DebugDslValue){ .type = DEBUG_DSL_VALUE_STRING };
        outValue->as.string = SurfaceTopologyName(topology);
        return true;
    }
    GameDebugTopologyInfo topology = TopologyAt(game);
    if (strcmp(name, "weather.canonical_cell") == 0 ||
        strcmp(name, "ecology.canonical_cell") == 0) {
        return DslVec3(outValue, (Vector3){
            (float)topology.canonicalCell.x, game->player.position.y,
            (float)topology.canonicalCell.z
        });
    }
    if (strcmp(name, "ecology.region_x") == 0) {
        return DslNumber(outValue, floorf(
            (float)topology.canonicalCell.x / 64.0f));
    }
    if (strcmp(name, "ecology.region_z") == 0) {
        return DslNumber(outValue, floorf(
            (float)topology.canonicalCell.z / 64.0f));
    }
    if (strcmp(name, "world.surface_body") == 0) {
        return DslNumber(outValue, topology.bodyId);
    }
    if (strcmp(name, "world.longitude") == 0) {
        return DslNumber(outValue, topology.projection.longitude);
    }
    if (strcmp(name, "world.latitude") == 0) {
        return DslNumber(outValue, topology.projection.latitude);
    }
    if (strcmp(name, "world.north_sign") == 0) {
        return DslNumber(outValue, topology.projection.northDirection);
    }
    if (strcmp(name, "world.canonical_position") == 0) {
        return DslVec3(outValue,
                       (Vector3){ topology.canonical.x,
                                  game->player.position.y,
                                  topology.canonical.y });
    }
    if (strcmp(name, "world.loaded_canonical_chunks") == 0) {
        return DslNumber(outValue, topology.chunks.unique);
    }
    if (strcmp(name, "world.duplicate_canonical_chunks") == 0) {
        return DslNumber(outValue, topology.chunks.duplicates);
    }
    if (strcmp(name, "world.longitude_alias") == 0) {
        return DslBool(outValue, topology.longitudeAlias);
    }
    if (strcmp(name, "world.north_pole_alias") == 0) {
        return DslBool(outValue, topology.northPoleAlias);
    }
    if (strcmp(name, "world.south_pole_alias") == 0) {
        return DslBool(outValue, topology.southPoleAlias);
    }
    if (strcmp(name, "world.last_rebase") == 0) {
        return DslBool(outValue, topology.lastRebase.valid);
    }
    if (strcmp(name, "world.last_rebase_from") == 0) {
        Vector2 position = topology.lastRebase.previous;
        return DslVec3(outValue, (Vector3){ position.x, 0.0f, position.y });
    }
    if (strcmp(name, "world.last_rebase_to") == 0) {
        Vector2 position = topology.lastRebase.canonical;
        return DslVec3(outValue, (Vector3){ position.x, 0.0f, position.y });
    }
    if (strcmp(name, "world.last_rebase_north_sign") == 0) {
        return DslNumber(outValue, topology.lastRebase.northDirection);
    }
    if (strcmp(name, "world.rebase_count") == 0) {
        return DslNumber(outValue, topology.lastRebase.valid
            ? topology.lastRebase.sequence : 0u);
    }
    return false;
}

bool GameDebugTransitionSurface(GameRuntime *game, bool homeWorld,
                                SolarBodyStyle style, uint32_t seed)
{
    if (!game) return false;
    HomeWorldMapClose();
    return GameWorldTransitionDebugSurface(&game->player, homeWorld, style, seed);
}

bool GameDebugSetSurfacePose(GameRuntime *game)
{
    if (!game || !WorldIsSurfaceActive()) return false;
    const DebugControl *control = &game->debugControl;
    SurfacePose pose;
    if (!SurfacePoseFromGeographic(
            WorldCurrentSurfaceId(), control->surfacePoseLongitude,
            control->surfacePoseLatitude, control->surfacePoseRadial,
            control->surfacePoseYaw, control->surfacePosePitch, &pose)) {
        return false;
    }
    Vector3 local;
    if (!PlayerLocalFromSurfacePose(&pose, &local)) return false;
    PlayerPlaceAt(&game->player, local, (Vector3){ 0 },
                  (float)control->surfacePoseYaw,
                  (float)control->surfacePosePitch, false,
                  game->player.floating);
    PlayerResetRuntimeState(&game->player);
    game->scriptedInputFrames = 0u;
    game->scriptedInputFirstFrame = false;
    GameDebugTraceEvent(game, "surface-pose");
    DebugControlReply(
        &game->debugControl,
        "DEBUG_CONTROL surface pose ok position=%.6f,%.6f,%.6f "
        "longitude=%.9f latitude=%.9f radial=%.6f\n",
        local.x, local.y, local.z, control->surfacePoseLongitude,
        control->surfacePoseLatitude, control->surfacePoseRadial);
    return true;
}

bool GameDebugSetSurfaceAddress(GameRuntime *game)
{
    if (!game || !WorldIsSurfaceActive()) return false;
    const SurfaceContract *contract = WorldCurrentSurfaceContract();
    const DebugControl *control = &game->debugControl;
    if (!contract || strcmp(SurfaceContractBackendName(contract), "cube-grid") != 0 ||
        control->surfaceAddressFace < 0 ||
        control->surfaceAddressFace >= SURFACE_FACE_COUNT ||
        control->surfaceAddressU < 0 ||
        control->surfaceAddressU >= SURFACE_FACE_BLOCKS ||
        control->surfaceAddressV < 0 ||
        control->surfaceAddressV >= SURFACE_FACE_BLOCKS ||
        !isfinite(control->surfaceAddressAltitude)) return false;
    SurfaceAddress address = {
        WorldCurrentSurfaceId(), (SurfaceFace)control->surfaceAddressFace,
        control->surfaceAddressU, control->surfaceAddressV, 0
    };
    SurfaceContractSample sample;
    if (!SurfaceContractSampleAt(contract, address, &sample)) return false;
    double absoluteRadial = (double)sample.elevation +
        control->surfaceAddressAltitude;
    if (!isfinite(absoluteRadial) ||
        absoluteRadial < INT_MIN || absoluteRadial > INT_MAX) return false;
    address.radial = (int)floor(absoluteRadial);
    SurfaceChunkHandle chunk;
    if (!SurfaceContractChunkFromAddress(contract, address, &chunk)) return false;
    SurfacePose pose;
    if (!SurfacePoseFromAddress(address, control->surfaceAddressYaw,
                                control->surfaceAddressPitch, &pose)) return false;
    Vector3 local;
    if (!PlayerLocalFromSurfacePose(&pose, &local)) return false;
    PlayerPlaceAt(&game->player, local, (Vector3){ 0 },
                  (float)control->surfaceAddressYaw,
                  (float)control->surfaceAddressPitch, false,
                  game->player.floating);
    PlayerResetRuntimeState(&game->player);
    game->scriptedInputFrames = 0u;
    game->scriptedInputFirstFrame = false;
    GameDebugTraceEvent(game, "surface-address");
    DebugControlReply(
        &game->debugControl,
        "DEBUG_CONTROL surface address ok face=%d u=%d v=%d radial=%d "
        "altitude=%.6f sample_elevation=%.6f position=%.6f,%.6f,%.6f\n",
        control->surfaceAddressFace, control->surfaceAddressU,
        control->surfaceAddressV, address.radial,
        control->surfaceAddressAltitude, sample.elevation,
        local.x, local.y, local.z);
    return true;
}

bool GameDebugSurfaceMonument(GameRuntime *game, bool list)
{
    if (!game || !WorldIsSurfaceActive()) return false;
    DebugControl *c = &game->debugControl;
    const MonumentAtlas *atlas = SurfaceContractMonuments(WorldCurrentSurfaceContract());
    if (list) {
        DebugControlReply(c,"DEBUG_CONTROL surface monuments count=%d\n",atlas ? atlas->count : 0);
        int index[MONUMENT_KIND_COUNT] = {0};
        for (int i=0; atlas && i<atlas->count; ++i) {
            const MonumentSite *s = &atlas->sites[i];
            DebugControlReply(c,"DEBUG_CONTROL site %s %d key=%u ground=%d,%d,%d,%d "
                "datum=%.0f span=%.0f approach=%d,%d,%d,%.0f\n",
                MonumentName(s->kind),index[s->kind]++,s->key,s->anchor.face,
                s->anchor.u,s->anchor.v,s->anchor.radial,s->datum,s->span,
                s->approach.face,s->approach.u,s->approach.v,s->approachDistance);
        }
        return true;
    }
    const MonumentSite *site = MonumentFind(atlas,c->monumentKind,c->monumentOrdinal);
    const float *v = c->monumentView;
    SurfacePose pose;
    double yaw;
    if (!MonumentView(site,(Vector3){v[0],v[1],v[2]},(Vector3){v[3],v[4],v[5]},
                      &pose,&yaw)) return false;
    Vector3 local, remainder;
    WorldSurfaceContext surface = WorldCurrentSurfaceContext();
    if (!SurfacePoseToMap(&pose,surface.originX,surface.originZ,&local,&remainder) ||
        !PlayerPlaceAt(&game->player,local,(Vector3){0},yaw,pose.pitch,false,game->player.floating))
        return false;
    game->player.surfaceRemainder = remainder;
    PlayerResetRuntimeState(&game->player);
    game->scriptedInputFrames = 0u;
    game->scriptedInputFirstFrame = false;
    GameDebugTraceEvent(game,"surface-monument");
    DebugControlReply(c,"DEBUG_CONTROL surface monument ok kind=%s ordinal=%d key=%u "
        "position=%.6f,%.6f,%.6f yaw=%.7f pitch=%.7f\n",c->monumentKind,c->monumentOrdinal,
        site->key,local.x,local.y,local.z,yaw,pose.pitch);
    return true;
}
