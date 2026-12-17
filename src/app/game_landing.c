
#include "app/game_landing.h"

#include "app/screenshot.h"
#include "app/game_world_transition.h"
#include "core/game_notice.h"
#include "ecology/ecology.h"
#include "presentation/render.h"
#include "gameplay/player_actor.h"
#include "gameplay/player_state.h"
#include "gameplay/player_motion.h"
#include "gameplay/ship.h"
#include "world/flight_motion.h"
#include "space/space_query.h"
#include "space/space_state.h"
#include "space/space_world_transition.h"
#include "space/space_units.h"
#include "world/chunks.h"
#include "world/terrain.h"
#include "world/world_environment.h"

#include "raylib.h"
#include "raymath.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LANDING_TRANSITION_DURATION 9.6f
#define LANDING_TRANSITION_COMMIT_TIME 3.15f
#define LANDING_TRANSITION_TOUCHDOWN_TIME 8.55f
#define LANDING_MIN_APPROACH_DISTANCE 0.012f
#define LANDING_SUMMARY_DURATION 7.0f

static float LandingEase(float value)
{
    float t = Clamp(value, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static const char *LandingHomeBiomeName(Biome biome)
{
    switch (biome) {
    case BIOME_FOREST: return "Forest";
    case BIOME_DESERT: return "Desert";
    case BIOME_SNOW: return "Snowfield";
    case BIOME_MOUNTAIN: return "Mountain";
    case BIOME_PLAINS:
    default: return "Plains";
    }
}

static void LandingTransitionCaptureSummary(LandingTransition *transition,
                                            const Player *player)
{
    int landingX = (int)floorf(player->position.x);
    int landingZ = (int)floorf(player->position.z);
    if (PlanetWorldIsActive()) {
        transition->targetGravity = PlanetWorldGravityScale();
        snprintf(transition->targetName, sizeof(transition->targetName), "%s", PlanetWorldName());
        snprintf(transition->landingPoint, sizeof(transition->landingPoint),
                 "X %+04d   Z %+04d   ALT %d", landingX, landingZ,
                 (int)floorf(player->position.y));
        const PlanetProfile *profile = PlanetWorldProfile();
        SurfaceContractSample sample;
        PlanetBiome biome = PLANET_BIOME_PLAINS;
        if (WorldSurfaceSampleAt(landingX, landingZ, &sample) &&
            sample.hasPlanetBiome) biome = sample.planetBiome;
        snprintf(transition->environment, sizeof(transition->environment),
                 "BIOME %s  |  %s  |  AGE %.1f GYR",
                 PlanetBiomeName(biome),
                 PlanetAtmosphereName(profile->atmosphereType), profile->ageGyr);
        snprintf(transition->biosphere, sizeof(transition->biosphere),
                 "BIOSPHERE %s / %s / %s", PlanetEcologyBiomassName(),
                 PlanetEcologyChemistryName(), PlanetEcologyBodyPlanName());
    } else {
        snprintf(transition->targetName, sizeof(transition->targetName), "HOMEWORLD");
        snprintf(transition->landingPoint, sizeof(transition->landingPoint),
                 "X %+04d   Z %+04d   ALT %d", landingX, landingZ,
                 (int)floorf(player->position.y));
        Biome biome = BIOME_PLAINS;
        (void)WorldSurfaceBiomeAt(landingX, landingZ, &biome);
        snprintf(transition->environment, sizeof(transition->environment),
                 "BIOME %s  |  BREATHABLE ATMOSPHERE",
                 LandingHomeBiomeName(biome));
        snprintf(transition->biosphere, sizeof(transition->biosphere),
                 "BIOSPHERE NATIVE / CARBON / DIVERSE");
    }
    if (transition->targetGravity < 0.05f) transition->targetGravity = 0.05f;
}

bool LandingTransitionBegin(LandingTransition *transition, Player *player)
{
    Vector3 center = Vector3Zero();
    float radius = 0.0f;
    float gravity = 1.0f;
    bool homeWorldTarget = HomeWorldCanEnter(player->position);
    SpaceBodyInfo body = { 0 };
    if (homeWorldTarget) {
        center = HomeWorldCenter();
        radius = (float)SpaceUnitsKilometersToGameDistance(
            SPACE_UNITS_EARTH_RADIUS_KM);
    } else if (PlanetWorldLandingTarget(player->position, &body)) {
        center = body.center;
        radius = body.physicalRadiusGame;
        gravity = body.profile.surfaceGravity;
    } else {
        return false;
    }

    Vector3 outward = Vector3Subtract(player->position, center);
    float startDistance = Vector3Length(outward);
    if (startDistance < 0.001f) outward = (Vector3){ 0.0f, 1.0f, 0.0f };
    else outward = Vector3Scale(outward, 1.0f / startDistance);
    Vector3 inward = Vector3Negate(outward);
    float targetDistance = homeWorldTarget ?
        HomeWorldOrbitDistanceGame(SPACE_EXIT_Y) : radius +
        fmaxf(radius * 12.0f, LANDING_MIN_APPROACH_DISTANCE);

    *transition = (LandingTransition){
        .active = true,
        .committed = false,
        .landed = false,
        .homeWorldTarget = homeWorldTarget,
        .elapsed = 0.0f,
        .duration = homeWorldTarget ? LANDING_TRANSITION_COMMIT_TIME :
                                      LANDING_TRANSITION_DURATION,
        .summaryRemaining = 0.0f,
        .targetGravity = fmaxf(gravity, 0.05f),
        .targetRadius = radius,
        .startDistance = startDistance,
        .targetDistance = targetDistance,
        .startYaw = player->yaw,
        .startPitch = player->pitch,
        .targetYaw = homeWorldTarget || fabsf(inward.y) > 0.9999f ? player->yaw :
                     atan2f(inward.x, inward.z),
        .targetPitch = homeWorldTarget ? -1.45f : asinf(Clamp(inward.y, -1.0f, 1.0f)),
        .atmosphereDensity = homeWorldTarget ? 0.85f : body.profile.atmosphereDensity,
        .atmosphereType = homeWorldTarget ? PLANET_ATMOSPHERE_BREATHABLE :
                                            body.profile.atmosphereType,
        .targetSystemAnchorX = homeWorldTarget ? 0 : body.systemAnchorX,
        .targetSystemAnchorZ = homeWorldTarget ? 0 : body.systemAnchorZ,
        .targetPlanetIndex = homeWorldTarget ? -1 : body.index - 1,
        .targetCenter = center,
        .targetVelocity = homeWorldTarget ? Vector3Zero() : body.velocity,
        .outward = outward
    };
    if (homeWorldTarget) {
        snprintf(transition->targetName, sizeof(transition->targetName),
                 "Earth");
    } else {
        snprintf(transition->targetName, sizeof(transition->targetName), "%s",
                 body.name);
    }
    ShipResetVisualEffects();
    PlayerPlaceAt(player, player->position, transition->targetVelocity,
                  player->yaw, player->pitch, player->onGround,
                  player->floating);
    GameNoticePost(TextFormat("Descent initiated: %s.", transition->targetName));
    return true;
}

static bool LandingTransitionRefreshTarget(LandingTransition *transition,
                                           const Player *player, float dt)
{
    Vector3 previousCenter = transition->targetCenter;
    if (transition->homeWorldTarget) {
        transition->targetCenter = HomeWorldCenter();
        if (dt > 0.0f) {
            transition->targetVelocity = Vector3Scale(
                Vector3Subtract(transition->targetCenter, previousCenter),
                1.0f / dt);
        }
        return true;
    }

    SpaceBodyInfo body;
    if (!SpacePlanetBodyAt(transition->targetSystemAnchorX,
                           transition->targetSystemAnchorZ,
                           transition->targetPlanetIndex,
                           player->position, &body)) {
        return false;
    }
    transition->targetCenter = body.center;
    transition->targetVelocity = body.velocity;
    return true;
}

static float LandingLerpAngle(float from, float to, float amount)
{
    float delta = fmodf(to - from + PI, 2.0f * PI);
    if (delta < 0.0f) delta += 2.0f * PI;
    delta -= PI;
    return from + delta * amount;
}

// The surface return address defines +Y in the space frame. Follow a
// meridian to it, with a deterministic course even from the opposite pole.
static Vector3 HomeApproachDirection(const LandingTransition *transition,
                                     float progress, Vector3 *derivative)
{
    Vector3 horizontal = transition->outward;
    horizontal.y = 0;
    float length = Vector3Length(horizontal);
    horizontal = length > 1e-6f ? Vector3Scale(horizontal, 1/length) :
        (Vector3){-sinf(transition->startYaw), 0, -cosf(transition->startYaw)};
    float arc = atan2f(length, transition->outward.y);
    float angle = arc*(1-progress);
    *derivative = Vector3Scale(horizontal, -arc*cosf(angle));
    derivative->y = arc*sinf(angle);
    Vector3 radial = Vector3Scale(horizontal, sinf(angle));
    radial.y = cosf(angle);
    return radial;
}

static bool LandingTransitionCommit(LandingTransition *transition, Player *player)
{
    if (transition->committed) return true;

    Vector3 radial = transition->homeWorldTarget ? (Vector3){0,1,0} : transition->outward;
    PlayerPlaceAt(player,
        Vector3Add(transition->targetCenter,
                   Vector3Scale(radial, transition->targetDistance)),
        Vector3Zero(), player->yaw, player->pitch, false, player->floating);
    Vector3 landingPosition = Vector3Zero();
    bool enteredAtmosphere = GameWorldTransitionBeginDescent(
        player, transition->homeWorldTarget, &landingPosition);
    if (!enteredAtmosphere || !WorldIsSurfaceActive()) {
        transition->active = false;
        transition->summaryRemaining = 0.0f;
        ShipResetVisualEffects();
        GameNoticePost("Descent aborted: landing target moved out of range.");
        return false;
    }

    ShipChangeFlightFrame();
    transition->committed = true;
    transition->atmosphereStart = player->position;
    transition->landingPosition = landingPosition;
    if (transition->homeWorldTarget) {
        // The rest of the trip uses normal swept flight and fuel costs.
        transition->active = false;
        ShipResetVisualEffects();
    }
    return true;
}

static void LandingTransitionFinishLanding(LandingTransition *transition, Player *player)
{
    if (transition->landed) return;

    PlayerPlaceAt(player, transition->landingPosition, Vector3Zero(),
                  player->yaw, -0.12f, false, false);
    ActorBody ship = PlayerActorBody(player);
    ShipEmitTouchdownDust(&ship);
    bool exited = ShipExit(&ship);
    PlayerApplyActorBody(player, &ship);
    if (!exited) {
        PlayerSetFloating(player, true);
        transition->active = false;
        transition->summaryRemaining = 0.0f;
        ShipResetVisualEffects();
        return;
    }

    if (WorldFlightActive()) {
        // ShipExit already placed the passenger along a clear tangent path.
        transition->landed = true;
        LandingTransitionCaptureSummary(transition,player);
        return;
    }
    Vector3 besideShip = transition->landingPosition;
    besideShip.x += cosf(player->yaw) * 2.25f;
    besideShip.z -= sinf(player->yaw) * 2.25f;
    int landingMinY = (int)floorf(besideShip.y) -
                      PLAYER_LANDING_SEARCH_DEPTH;
    if (landingMinY < WorldSurfaceMinY()) {
        landingMinY = WorldSurfaceMinY();
    }
    Vector3 finalPosition = player->position;
    if (PlayerFindLandingSpot(
            besideShip, landingMinY, WorldSurfaceMaxYExclusive() - 1,
            &besideShip)) {
        finalPosition = besideShip;
    }
    PlayerPlaceAt(player, finalPosition, Vector3Zero(), player->yaw,
                  player->pitch, false, false);
    transition->landed = true;
    LandingTransitionCaptureSummary(transition, player);
}

bool LandingTransitionUpdate(LandingTransition *transition, Player *player,
                             float dt, bool skipPressed)
{
    if (!transition->active) {
        if (transition->summaryRemaining > 0.0f) {
            transition->summaryRemaining = fmaxf(0.0f,
                                                   transition->summaryRemaining - dt);
        }
        return false;
    }

    if (!transition->committed &&
        !LandingTransitionRefreshTarget(transition, player, dt)) {
        transition->active = false;
        transition->summaryRemaining = 0.0f;
        ShipResetVisualEffects();
        GameNoticePost("Descent aborted: landing target is unavailable.");
        return false;
    }

    if (skipPressed) transition->elapsed = transition->duration;
    else transition->elapsed += dt;

    if (!transition->committed) {
        float linearDescent = Clamp(transition->elapsed /
                                    LANDING_TRANSITION_COMMIT_TIME, 0.0f, 1.0f);
        float descent = LandingEase(linearDescent);
        float distance = Lerp(transition->startDistance,
                              transition->targetDistance, descent);
        float look = LandingEase(transition->elapsed / 0.85f);
        float yaw = LandingLerpAngle(transition->startYaw,
                                     transition->targetYaw, look);
        float pitch = Lerp(transition->startPitch,
                           transition->targetPitch, look);
        float easeRate = 6.0f * linearDescent * (1.0f - linearDescent) /
                         LANDING_TRANSITION_COMMIT_TIME;
        float radialSpeed = (transition->targetDistance - transition->startDistance) *
                            easeRate;
        Vector3 radial = transition->outward, tangent = Vector3Zero();
        if (transition->homeWorldTarget) {
            radial = HomeApproachDirection(transition, descent, &tangent);
            // Far from the departure site, follow the disc first and ease
            // back to the pilot's heading as the orbit becomes vertical.
            float incline = atan2f(hypotf(radial.x, radial.z), radial.y);
            float track = LandingEase(incline/.4f);
            float course = atan2f(-radial.x, -radial.z);
            yaw = LandingLerpAngle(transition->startYaw, course, track*look);
            pitch = Lerp(pitch, incline-PI*.5f, track*look);
        }
        Vector3 velocity = Vector3Add(transition->targetVelocity,
            Vector3Add(Vector3Scale(radial, radialSpeed), Vector3Scale(tangent, distance*easeRate)));
        PlayerPlaceAt(player,
            Vector3Add(transition->targetCenter, Vector3Scale(radial, distance)),
            velocity, yaw, pitch, false, player->floating);

        if (transition->elapsed >= LANDING_TRANSITION_COMMIT_TIME) {
            if (!LandingTransitionCommit(transition, player) || !transition->active) {
                return skipPressed;
            }
        } else {
            ActorBody ship = PlayerActorBody(player);
            ShipUpdateLandingEffects(&ship, dt, 0.0f);
        }
    }

    if (transition->committed && !transition->landed) {
        float linearAtmosphere = Clamp(
            (transition->elapsed - LANDING_TRANSITION_COMMIT_TIME) /
            (LANDING_TRANSITION_TOUCHDOWN_TIME - LANDING_TRANSITION_COMMIT_TIME),
            0.0f, 1.0f);
        float descent = LandingEase(linearAtmosphere);
        float pitch = Lerp(-0.62f, -0.12f, LandingEase(linearAtmosphere));
        float easeRate = 6.0f * linearAtmosphere * (1.0f - linearAtmosphere) /
                         (LANDING_TRANSITION_TOUCHDOWN_TIME -
                          LANDING_TRANSITION_COMMIT_TIME);
        Vector3 velocity = Vector3Scale(
            Vector3Subtract(transition->landingPosition,
                            transition->atmosphereStart),
            easeRate);
        PlayerPlaceAt(player,
            Vector3Lerp(transition->atmosphereStart,
                        transition->landingPosition, descent),
            velocity, player->yaw, pitch, false, player->floating);
        ActorBody ship = PlayerActorBody(player);
        ShipUpdateLandingEffects(&ship, dt, linearAtmosphere);
        if (transition->elapsed >= LANDING_TRANSITION_TOUCHDOWN_TIME) {
            LandingTransitionFinishLanding(transition, player);
            if (!transition->active) return skipPressed;
        }
    }

    if (transition->elapsed >= transition->duration) {
        if (!transition->committed &&
            (!LandingTransitionCommit(transition, player) || !transition->active)) {
            return skipPressed;
        }
        if (!transition->landed) LandingTransitionFinishLanding(transition, player);
        if (transition->landed) {
            transition->active = false;
            transition->summaryRemaining = LANDING_SUMMARY_DURATION;
            GameNoticePost(TextFormat("Touchdown complete: %s.", transition->targetName));
        }
    }
    return skipPressed;
}

bool DrawTerrainArrival(void)
{
    ChunkRenderCoverageStats c = ChunksGetRenderCoverageStats();
    if (c.farPublished || (!c.farPending && !c.farMissing) || !HomeWorldSurfaceIsActive())
        return false;
    // Only the first complete terrain cover is required. The next cut can
    // still have thousands of pending jobs when this indicator disappears.
    int w = GetScreenWidth(), h = GetScreenHeight();
    int width = w < 640 ? w / 2 : 320;
    int x = (w - width) / 2, y = h / 2;
    const char *label = c.farMissing ? "RETRYING TERRAIN" : "LOADING TERRAIN";
    DrawRectangleGradientV(0, 0, w, h, (Color){ 12, 25, 40, 255 },
                           (Color){ 30, 63, 83, 255 });
    UiDrawText(label, (w - UiMeasureText(label, 18)) / 2, y - 24, 18, RAYWHITE);
    DrawRectangle(x, y + 8, width, 3, Fade(WHITE, 0.22f));
    if (c.farResident > c.farPending) {
        int ready = (int)(width * (c.farResident - c.farPending) / c.farResident);
        DrawRectangle(x, y + 8, ready, 3, SKYBLUE);
    }
    return true;
}

void DrawLandingTransitionOverlay(const LandingTransition *transition)
{
    if (!transition->active && transition->summaryRemaining <= 0.0f) return;

    int sw = GetScreenWidth();
    int sh = GetScreenHeight();
    if (transition->active) {
        float t = transition->elapsed;
        float progress = Clamp(t / transition->duration, 0.0f, 1.0f);
        if (transition->homeWorldTarget) {
            int width = 320;
            int x = (sw - width) / 2;
            UiDrawText("ALIGNING WITH HOME ORBIT", x, sh - 142, 18, RAYWHITE);
            DrawRectangle(x, sh - 114, width, 3, Fade(WHITE, 0.28f));
            DrawRectangle(x, sh - 114, (int)(width * progress), 3, SKYBLUE);
            UiDrawText("E / ESC  finish approach", x, sh - 100, 14, RAYWHITE);
            return;
        }
        float switchCover = LandingEase(1.0f - Clamp(fabsf(t - LANDING_TRANSITION_COMMIT_TIME) /
                                                       0.82f, 0.0f, 1.0f));
        float blackout = 0.08f + switchCover * 0.24f;
        DrawRectangle(0, 0, sw, sh, Fade(BLACK, Clamp(blackout, 0.0f, 0.92f)));

        const char *stage = "ORBITAL APPROACH";
        float stageStart = 0.0f;
        float stageEnd = 1.0f;
        if (t >= 1.0f && t < 2.8f) {
            stage = transition->atmosphereType == PLANET_ATMOSPHERE_NONE ?
                    "DEORBIT BURN" : "ENTRY INTERFACE";
            stageStart = 1.0f;
            stageEnd = 2.8f;
        } else if (t >= 2.8f && t < 4.65f) {
            stage = transition->atmosphereType == PLANET_ATMOSPHERE_NONE ?
                    "HIGH ALTITUDE DESCENT" : "UPPER ATMOSPHERE";
            stageStart = 2.8f;
            stageEnd = 4.65f;
        } else if (t >= 4.65f && t < 6.75f) {
            stage = transition->atmosphereType == PLANET_ATMOSPHERE_NONE ?
                    "POWERED DESCENT" : "ATMOSPHERIC FLIGHT";
            stageStart = 4.65f;
            stageEnd = 6.75f;
        } else if (t >= 6.75f && t < LANDING_TRANSITION_TOUCHDOWN_TIME) {
            stage = transition->atmosphereType == PLANET_ATMOSPHERE_NONE ?
                    "FINAL APPROACH" : "CLOUD DECK APPROACH";
            stageStart = 6.75f;
            stageEnd = LANDING_TRANSITION_TOUCHDOWN_TIME;
        } else if (t >= LANDING_TRANSITION_TOUCHDOWN_TIME) {
            stage = "SURFACE SCAN";
            stageStart = LANDING_TRANSITION_TOUCHDOWN_TIME;
            stageEnd = transition->duration;
        }
        float stageProgress = LandingEase((t - stageStart) / fmaxf(stageEnd - stageStart, 0.01f));

        if (transition->atmosphereType != PLANET_ATMOSPHERE_NONE &&
            t >= 1.0f && t < 4.55f) {
            float heat = sinf(Clamp((t - 1.0f) / 3.55f, 0.0f, 1.0f) * PI);
            heat *= 0.45f + Clamp(transition->atmosphereDensity, 0.0f, 1.0f) * 0.55f;
            Color heatColor = (Color){ 255, 96, 38, (unsigned char)(55.0f + heat * 100.0f) };
            DrawRectangle(0, 0, sw, 34, heatColor);
            DrawRectangle(0, sh - 34, sw, 34, heatColor);
            DrawRectangle(0, 0, 34, sh, heatColor);
            DrawRectangle(sw - 34, 0, 34, sh, heatColor);
            DrawCircleGradient((Vector2){ (float)(sw / 2), (float)(sh / 2) },
                               110.0f + heat * 90.0f,
                               (Color){ 255, 222, 176, (unsigned char)(35.0f + heat * 55.0f) },
                               (Color){ 255, 110, 32, 0 });
        }
        if (t >= 2.45f && t < 4.05f) {
            float cloudAlpha = 0.14f + switchCover * 0.72f;
            int band = (int)(t * 90.0f) % (sw + 260) - 130;
            Color cloudTop = transition->atmosphereType == PLANET_ATMOSPHERE_NONE ?
                             (Color){ 128, 112, 96, 255 } :
                             (Color){ 232, 244, 255, 255 };
            Color cloudBottom = transition->atmosphereType == PLANET_ATMOSPHERE_NONE ?
                                (Color){ 58, 50, 46, 255 } :
                                (Color){ 105, 142, 175, 255 };
            DrawRectangleGradientV(0, 0, sw, sh,
                                   Fade(cloudTop, cloudAlpha * 0.72f),
                                   Fade(cloudBottom, cloudAlpha * 0.48f));
            DrawRectangle(band, sh / 2 + 22, 220, 54,
                          Fade(cloudTop, cloudAlpha * 0.9f));
            DrawRectangle(band - 280, sh / 2 + 84, 330, 36,
                          Fade(cloudBottom, cloudAlpha * 0.65f));
        }
        bool hasCloudDeck = transition->atmosphereType == PLANET_ATMOSPHERE_BREATHABLE ||
                            transition->atmosphereType == PLANET_ATMOSPHERE_DENSE;
        if (t >= 5.85f && t < 8.0f) {
            float cloudPass = sinf(Clamp((t - 5.85f) / 2.15f, 0.0f, 1.0f) * PI);
            Color deckColor = hasCloudDeck ? (Color){ 226, 240, 248, 255 } :
                                             (Color){ 150, 132, 112, 255 };
            float deckAlpha = cloudPass * (hasCloudDeck ? 0.44f : 0.22f);
            DrawRectangleGradientV(0, sh / 3, sw, sh / 2,
                                   Fade(deckColor, deckAlpha * 0.35f),
                                   Fade(deckColor, deckAlpha));
            int drift = (int)(t * 150.0f) % (sw + 360) - 180;
            DrawRectangle(drift, sh / 2 - 48, 300, 96,
                          Fade(deckColor, deckAlpha * 0.72f));
            DrawRectangle(drift - 410, sh / 2 + 38, 420, 62,
                          Fade(deckColor, deckAlpha * 0.56f));
        }
        if (t >= 7.85f) {
            int cx = sw / 2;
            int cy = sh / 2;
            float radius = 34.0f + stageProgress * 160.0f;
            DrawCircleLines(cx, cy, radius, Fade((Color){ 145, 232, 255, 255 }, 0.85f));
            DrawCircleLines(cx, cy, radius * 0.72f, Fade((Color){ 145, 232, 255, 255 }, 0.42f));
            DrawLine(cx - 220, cy, cx + 220, cy, Fade((Color){ 145, 232, 255, 255 }, 0.35f));
            DrawLine(cx, cy - 150, cx, cy + 150, Fade((Color){ 145, 232, 255, 255 }, 0.35f));
            DrawRectangle(cx - 220, cy + 168, (int)(440.0f * stageProgress), 3,
                          (Color){ 145, 232, 255, 220 });
        }

        int panelWidth = fminf(520.0f, (float)sw - 36.0f);
        int panelX = sw / 2 - panelWidth / 2;
        int panelY = sh - 142;
        DrawRectangleRounded((Rectangle){ (float)panelX, (float)panelY,
                                         (float)panelWidth, 94.0f },
                             0.06f, 6, Fade(BLACK, 0.68f));
        DrawRectangleRoundedLinesEx((Rectangle){ (float)panelX, (float)panelY,
                                                 (float)panelWidth, 94.0f },
                                    0.06f, 6, 1.0f, Fade(WHITE, 0.30f));
        UiDrawText(TextFormat("%s  //  %s", stage, transition->targetName), panelX + 16,
                 panelY + 12, 20, RAYWHITE);
        if (transition->landed) {
            UiDrawText(TextFormat("%s   %03.0f%%", transition->landingPoint,
                                progress * 100.0f),
                     panelX + 16, panelY + 42, 16, Fade(RAYWHITE, 0.82f));
        } else if (transition->committed) {
            float atmosphereProgress = Clamp(
                (t - LANDING_TRANSITION_COMMIT_TIME) /
                (LANDING_TRANSITION_TOUCHDOWN_TIME - LANDING_TRANSITION_COMMIT_TIME),
                0.0f, 1.0f);
            float altitude = Lerp(transition->atmosphereStart.y,
                                  transition->landingPosition.y,
                                  LandingEase(atmosphereProgress)) -
                             transition->landingPosition.y;
            UiDrawText(TextFormat("ATMOSPHERIC ALT %.0f blk   %03.0f%%",
                                fmaxf(altitude, 0.0f), progress * 100.0f),
                     panelX + 16, panelY + 42, 16, Fade(RAYWHITE, 0.82f));
        } else {
            float descent = LandingEase(t / LANDING_TRANSITION_COMMIT_TIME);
            float distance = Lerp(transition->startDistance,
                                  transition->targetDistance, descent);
            UiDrawText(TextFormat("SURFACE RANGE %.1f blk   %03.0f%%",
                                fmaxf(distance - transition->targetRadius, 0.0f),
                                progress * 100.0f),
                     panelX + 16, panelY + 42, 16, Fade(RAYWHITE, 0.82f));
        }
        float gravity = transition->targetGravity *
                        (t < LANDING_TRANSITION_COMMIT_TIME ? 0.0f :
                         LandingEase((t - LANDING_TRANSITION_COMMIT_TIME) /
                                     (LANDING_TRANSITION_TOUCHDOWN_TIME -
                                      LANDING_TRANSITION_COMMIT_TIME)));
        UiDrawText(TextFormat("GRAVITY %.2fg   |   %s", gravity,
                            transition->landed ? "SCAN LOCKED" : "DESCENT CONTROL"),
                 panelX + 16, panelY + 66, 16, Fade((Color){ 174, 224, 255, 255 }, 0.92f));
        UiDrawText("E / ESC  skip descent", sw - 190, sh - 26, 14, Fade(WHITE, 0.58f));
    }

    if (!transition->active && transition->summaryRemaining > 0.0f) {
        float fade = Clamp(transition->summaryRemaining < 1.0f ? transition->summaryRemaining : 1.0f,
                           0.0f, 1.0f);
        int panelWidth = fminf(560.0f, (float)sw - 36.0f);
        int panelX = sw / 2 - panelWidth / 2;
        int panelY = sh / 2 - 106;
        DrawRectangleRounded((Rectangle){ (float)panelX, (float)panelY,
                                         (float)panelWidth, 212.0f },
                             0.06f, 6, Fade((Color){ 8, 16, 28, 255 }, 0.90f * fade));
        DrawRectangleRoundedLinesEx((Rectangle){ (float)panelX, (float)panelY,
                                                 (float)panelWidth, 212.0f },
                                    0.06f, 6, 1.5f, Fade((Color){ 150, 224, 255, 255 }, 0.65f * fade));
        UiDrawText(TextFormat("TOUCHDOWN  //  %s", transition->targetName), panelX + 22,
                 panelY + 18, 22, Fade(RAYWHITE, fade));
        UiDrawText("LANDING POINT", panelX + 22, panelY + 58, 14, Fade((Color){ 142, 216, 244, 255 }, fade));
        UiDrawText(transition->landingPoint, panelX + 22, panelY + 78, 17, Fade(RAYWHITE, fade));
        UiDrawText("ENVIRONMENT", panelX + 22, panelY + 112, 14, Fade((Color){ 142, 216, 244, 255 }, fade));
        UiDrawText(transition->environment, panelX + 22, panelY + 132, 16, Fade(RAYWHITE, fade));
        UiDrawText(transition->biosphere, panelX + 22, panelY + 158, 16, Fade(RAYWHITE, fade));
        UiDrawText(TextFormat("SURFACE GRAVITY %.2fg", transition->targetGravity), panelX + 22,
                 panelY + 183, 14, Fade((Color){ 188, 228, 255, 255 }, fade));
    }
}
