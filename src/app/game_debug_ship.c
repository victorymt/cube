#include "app/game_debug_ship.h"

#include "app/game_debug_value.h"
#include "app/game_internal.h"
#include "gameplay/map_markers.h"
#include "gameplay/ship.h"
#include "gameplay/ship_flight_controller.h"
#include "gameplay/ship_docking.h"
#include "gameplay/ship_approach.h"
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

static const char *ScanResult(FlightContact contact)
{
    if (contact == FLIGHT_CLEAR) return "clear";
    if (contact == FLIGHT_SOLID) return "solid";
    if (contact == FLIGHT_PENDING) return "pending";
    return "off";
}

static bool ResolveApproach(GameRuntime *game, const char *key, DebugDslValue *outValue)
{
    ActorBody pilot = PlayerActorBody(&game->player);
    ShipApproach scan = ShipScanApproach(&pilot);
    if (!strcmp(key, "active")) return GameDebugDslBool(outValue, scan.active);
    if (!strcmp(key, "below")) return GameDebugDslString(outValue, ScanResult(scan.below));
    if (!strcmp(key, "clearance")) return GameDebugDslNumber(outValue, scan.clearance);
    if (!strcmp(key, "descent")) return GameDebugDslNumber(outValue, scan.descent);
    if (!strcmp(key, "drift")) return GameDebugDslNumber(outValue, scan.drift);
    if (!strcmp(key, "path")) return GameDebugDslString(outValue, ScanResult(scan.path));
    if (!strcmp(key, "range")) return GameDebugDslNumber(outValue, scan.pathRange);
    if (!strcmp(key, "distance")) return GameDebugDslNumber(outValue, scan.impactDistance);
    if (!strcmp(key, "seconds")) return GameDebugDslNumber(outValue, scan.impactSeconds);
    if (!strcmp(key, "brake")) return GameDebugDslBool(outValue, scan.brakeNow);
    if (!strcmp(key, "pad")) {
        const char *status = scan.pad == FLIGHT_PAD_READY ? "ready" :
                             scan.pad == FLIGHT_PAD_BLOCKED ? "blocked" :
                             scan.pad == FLIGHT_PAD_WET ? "wet" :
                             scan.pad == FLIGHT_PAD_PENDING ? "pending" : "off";
        return GameDebugDslString(outValue, status);
    }
    if (!strcmp(key, "landing")) {
        const char *status = scan.landing == SHIP_LANDING_READY ? "ready" :
                             scan.landing == SHIP_LANDING_SLOW_DOWN ? "slow" :
                             scan.landing == SHIP_LANDING_BLOCKED ? "blocked" : "off";
        return GameDebugDslString(outValue, status);
    }
    return false;
}

bool GameDebugShipResolve(GameRuntime *game, const char *name, DebugDslValue *outValue)
{
    if (!game || !name || !outValue || strncmp(name, "ship.", 5)) return false;
    const char *field = name + 5;
    if (!strncmp(field, "approach.", 9)) return ResolveApproach(game, field + 9, outValue);
    if (!strncmp(field, "nav.", 4)) return ResolveNavigation(game, field + 4, outValue);
    if (!strcmp(field, "autopilot.active")) return GameDebugDslBool(outValue, ShipAutopilotActive());
    if (!strcmp(field, "autopilot.phase")) return GameDebugDslString(outValue, ShipAutopilotPhase());
    if (!strcmp(field, "autopilot.altitude")) return GameDebugDslNumber(outValue, ShipAutopilotAltitude());
    if (!strcmp(field, "land.active")) return GameDebugDslBool(outValue, ShipLandingAssistActive());
    if (!strcmp(field, "land.phase")) return GameDebugDslString(outValue, ShipLandingAssistPhase());
    if (!strcmp(field, "driving")) return GameDebugDslBool(outValue, ShipIsDriving());
    if (!strcmp(field, "mode")) return GameDebugDslString(outValue, ShipDriveModeName());
    if (!strcmp(field, "loadout")) return GameDebugDslString(outValue, ShipLoadoutName());
    if (!strcmp(field, "mass_kg")) return GameDebugDslNumber(outValue, ShipCurrentSurfaceDrive()->massKg);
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
