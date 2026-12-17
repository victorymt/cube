#include "gameplay/ship_docking.h"
#include "gameplay/ship_internal.h"
#include "core/config.h"
#include "core/game_notice.h"
#include "raymath.h"
#include "world/world_environment.h"

#include <math.h>

// The locator retains the canonical map cell for travel between worlds.
// For local markers use the physical direction in the observer's tangent frame.
static void Coordinates(const ActorBody *ship, int *x, int *y, int *z)
{
    *x=(int)floor((double)ship->position.x+ship->surfaceRemainder.x);
    *y=(int)floor((double)ship->position.y+ship->surfaceRemainder.y);
    *z=(int)floor((double)ship->position.z+ship->surfaceRemainder.z);
}

bool ShipDockedTarget(Vector3 observer, ShipLocatorTarget *out)
{
    const LandedHull *hull=WorldLandedHull();
    Vector3 offset;
    ActorBody ship;
    if (!out || !WorldHullInView(hull,observer,&offset) || !WorldHullToActor(hull,&ship))
        return false;
    *out=(ShipLocatorTarget){.status=SHIP_LOCATOR_TARGET_LOCAL,
        .dimension=WORLD_DIMENSION_HOME,.location="Homeworld"};
    Coordinates(&ship,&out->blockX,&out->blockY,&out->blockZ);
    out->distance=Vector3Length(offset);
    offset.y+=ShipHull.height*.5f;
    out->position=Vector3Add(observer,offset);
    return true;
}

static bool Deploy(const LandedHull *hull)
{
    ActorBody ship;
    if (!WorldHullToActor(hull,&ship)) return false;
    int x,y,z;
    Coordinates(&ship,&x,&y,&z);
    WorldInstallLandedHull(hull);
    ShipTrackParkedAt(x,y,z);
    return true;
}

ShipLanding ShipCheckLanding(const ActorBody *pilot, LandedHull *parked, ActorBody *passenger)
{
    if (!pilot || !parked || !passenger || !ShipIsDriving() || !WorldFlightActive())
        return SHIP_LANDING_OUT_OF_RANGE;
    if (Vector3LengthSqr(pilot->velocity)>.25f) return SHIP_LANDING_SLOW_DOWN;
    const ActorCollider walker={.radius=PLAYER_RADIUS,.height=PLAYER_HEIGHT};
    return WorldFindTouchdown(pilot,&ShipHull,&walker,SHIP_DOCK_DROP,parked,passenger) ?
        SHIP_LANDING_READY : SHIP_LANDING_BLOCKED;
}

bool ShipDockSurface(ActorBody *pilot)
{
    ActorBody passenger;
    LandedHull parked;
    ShipLanding landing=ShipCheckLanding(pilot,&parked,&passenger);
    if (landing==SHIP_LANDING_OUT_OF_RANGE) return false;
    if (landing==SHIP_LANDING_SLOW_DOWN) {
        GameNoticePost("Brake to a stop before leaving the ship.");
        return false;
    }
    if (landing!=SHIP_LANDING_READY || !Deploy(&parked)) {
        GameNoticePost("Land on level ground with room beside the ship.");
        return false;
    }
    *pilot=passenger;
    return true;
}

// Probe a bounded neighbourhood in metres. Each candidate must leave
// space below, beside and immediately above the craft. The preview and
// the inventory transaction select the same spot on the same world.
bool ShipDeploySurface(SurfaceAddress cell, const ActorBody *owner, bool commit,
                       Vector3 *preview)
{
    if (!owner || ShipIsDriving() || WorldLandedHull() || !WorldFlightActive()) return false;
    LandedHull site={.yaw=owner->yaw};
    if (cell.bodyId || !SurfacePoseFromAddress(cell,0,0,&site.feet)) return false;
    const int steps[][2]={{0,0},{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}};
    for (unsigned i=0; i<sizeof(steps)/sizeof(*steps); ++i) {
        LandedHull candidate=site, result;
        ActorBody start;
        Vector3 offset;
        if (!SurfacePoseDisplace(&site.feet,steps[i][0]*1.25,steps[i][1]*1.25,0,
                                 &candidate.feet) ||
            !WorldHullInView(&candidate,owner->position,&offset)) continue;
        if (!i && preview) {
            *preview=Vector3Add(owner->position,offset);
            preview->y-=.5f;
        }
        if (Vector3Length(offset)>REACH_DISTANCE+.5f ||
            (fabsf(offset.x)<ShipHull.radius+PLAYER_RADIUS &&
             fabsf(offset.z)<ShipHull.radius+PLAYER_RADIUS &&
             offset.y<PLAYER_HEIGHT+.8f && offset.y>-ShipHull.height)) continue;
        if (!WorldHullToActor(&candidate,&start) ||
            !WorldFindTouchdown(&start,&ShipHull,NULL,.8f,&result,NULL) ||
            !WorldHullToActor(&result,&start) ||
            WorldFlightMove(&start,&ShipHull,(Vector3){0,16,0})!=FLIGHT_CLEAR ||
            !WorldHullInView(&result,owner->position,&offset)) continue;
        if (preview) *preview=Vector3Add(owner->position,offset);
        return !commit || Deploy(&result);
    }
    return false;
}

bool ShipStowDocked(void)
{
    ActorBody ship;
    if (!WorldHullToActor(WorldLandedHull(),&ship)) return false;
    int x,y,z;
    Coordinates(&ship,&x,&y,&z);
    WorldInstallLandedHull(NULL);
    ShipForgetParkedAt(x,y,z);
    return true;
}

bool ShipTakeDocked(ActorBody *pilot)
{
    const LandedHull *hull=WorldLandedHull();
    ActorBody ship;
    Vector3 offset;
    if (!pilot || !WorldHullInView(hull,pilot->position,&offset) ||
        Vector3Length(offset)>REACH_DISTANCE+ShipHull.radius ||
        !WorldHullToActor(hull,&ship)) return false;
    // The departing hull must clear terrain even if a block changed while
    // the player was away. Only mask its own parked collider during the query.
    LandedHull saved=*hull;
    WorldInstallLandedHull(NULL);
    bool clear=WorldFlightClearance(&ship,&ShipHull)==FLIGHT_CLEAR;
    WorldInstallLandedHull(&saved);
    if (!clear || !ShipStowDocked()) return false;
    *pilot=ship;
    return true;
}
