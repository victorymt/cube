#include "app/game_debug_ship.h"

#include "app/game_debug_value.h"
#include "app/game_internal.h"
#include "gameplay/map_markers.h"
#include "gameplay/ship.h"
#include "gameplay/ship_docking.h"
#include "world/landed_hull.h"

#include <string.h>

static bool ResolveNavigation(GameRuntime *game, const char *key, DebugDslValue *outValue)
{
    MapFlightGuidance nav = GameFlightGuidance(game);
    if (!strcmp(key, "active")) return GameDebugDslBool(outValue, nav.target.id != 0);
    if (!strcmp(key, "bearing_valid")) return GameDebugDslBool(outValue, nav.hasBearing);
    if (!strcmp(key, "overhead")) return GameDebugDslBool(outValue, nav.overhead);
    if (!strcmp(key, "brake")) return GameDebugDslBool(outValue, nav.brakeNow);
    if (!strcmp(key, "turn")) return GameDebugDslNumber(outValue, nav.turnRadians * RAD2DEG);
    if (!strcmp(key, "distance")) return GameDebugDslNumber(outValue, nav.distance);
    if (!strcmp(key, "closing")) return GameDebugDslNumber(outValue, nav.closingSpeed);
    if (!strcmp(key, "eta")) return GameDebugDslNumber(outValue, nav.etaSeconds);
    return false;
}

bool GameDebugShipResolve(GameRuntime *game, const char *name, DebugDslValue *outValue)
{
    if (!game || !name || !outValue || strncmp(name, "ship.", 5)) return false;
    const char *field = name + 5;
    if (!strncmp(field, "nav.", 4)) return ResolveNavigation(game, field + 4, outValue);
    if (!strcmp(field, "autopilot.active")) return GameDebugDslBool(outValue, ShipAutopilotActive());
    if (!strcmp(field, "autopilot.phase")) return GameDebugDslString(outValue, ShipAutopilotPhase());
    if (!strcmp(field, "autopilot.altitude")) return GameDebugDslNumber(outValue, ShipAutopilotAltitude());
    if (!strcmp(field, "driving")) return GameDebugDslBool(outValue, ShipIsDriving());
    if (!strcmp(field, "mode")) return GameDebugDslString(outValue, ShipDriveModeName());
    if (!strcmp(field, "docked")) return GameDebugDslBool(outValue, WorldLandedHull() != NULL);
    if (!strcmp(field, "dock_distance")) {
        ShipLocatorTarget target;
        return GameDebugDslNumber(outValue, ShipDockedTarget(game->player.position, &target) ?
                                  target.distance : -1);
    }
    if (!strcmp(field, "speed")) return GameDebugDslNumber(outValue, ShipRelativeSpeed());
    if (!strcmp(field, "target_speed")) return GameDebugDslNumber(outValue, ShipTargetSpeed());
    if (!strcmp(field, "braking_distance")) return GameDebugDslNumber(outValue, ShipTargetBrakingDistance());
    if (!strcmp(field, "travelled")) return GameDebugDslNumber(outValue, ShipSurfaceDistance());
    if (!strcmp(field, "contact")) return GameDebugDslBool(outValue, ShipHullContact());
    if (!strcmp(field, "contacts")) return GameDebugDslNumber(outValue, ShipSurfaceContacts());
    if (!strcmp(field, "waits")) return GameDebugDslNumber(outValue, ShipSurfaceWaits());
    if (!strcmp(field, "waiting")) return GameDebugDslBool(outValue, ShipWaitingForTerrain());
    if (!strcmp(field, "braking")) return GameDebugDslBool(outValue, ShipSurfaceBraking());
    if (!strcmp(field, "fuel")) return GameDebugDslNumber(outValue, ShipGetFuel());
    if (!strcmp(field, "input_frames")) return GameDebugDslNumber(outValue, game->scriptedShipInputFrames);
    return false;
}
